const contentTypes={html:"text/html; charset=utf-8",js:"text/javascript; charset=utf-8",css:"text/css; charset=utf-8"};
const security={"X-Content-Type-Options":"nosniff","Referrer-Policy":"no-referrer","Cache-Control":"no-store",
    "Content-Security-Policy":"default-src 'self'; object-src 'none'; base-uri 'none'; frame-ancestors 'none'; form-action 'self'"};
function response(body,type,status=200,extra={}){
    return new Response(body,{status,headers:{...security,"Content-Type":type,...extra}});
}
const json=(obj,status)=>response(JSON.stringify(obj),"application/json",status);
const clock=()=>Math.floor(Date.now()/1000);
const condition=obj=>obj?{etagMatches:obj.etag}:{etagDoesNotMatch:"*"};
async function state(bucket,id){
    const object=await bucket.get("apps/"+id);
    const record=object?await object.json():null;
    return {object,record:record?.fence?null:record};
}
function putState(bucket,id,object,record){
    const info={...record.info,downloads:record.downloads};
    return bucket.put("apps/"+id,JSON.stringify(record),{onlyIf:condition(object),
        customMetadata:{info:record.hidden?"":JSON.stringify(info)}});
}
async function authorized(request,record,user){
    if(record?.publisher){
        if(record.publisher!==user.id)fail(403,"Only this application’s publisher can manage it.");
        return;
    }
    const value=request.headers.get("Authorization")||"";
    if(!record || !value.startsWith("Bearer ") || await digest(encoder.encode(value.slice(7)))!==record.owner)
        fail(403,"The application owner token is required.");
}
async function throttle(bucket,who){
    const key="throttle/"+who.slice(3,5),hour=Math.floor(clock()/3600);
    for(let i=0;i<8;i++){
        const obj=await bucket.get(key);
        let data=obj?await obj.json():null;
        if(data?.hour!==hour)data={hour,clients:{}};
        const count=data.clients[who]||0;
        if(count>=60 || (!count && Object.keys(data.clients).length>=512))fail(429,"Publication limit reached. Try again next hour.");
        data.clients[who]=count+1;
        if(await bucket.put(key,JSON.stringify(data),{onlyIf:condition(obj)}))return;
    }
    fail(429,"Publication service busy. Retry shortly.");
}
async function* listingObjects(bucket,prefix,metadata=false){
    let cursor;
    do{
        const page=await bucket.list({prefix,cursor,limit:500,include:metadata?["customMetadata"]:[]});
        yield* page.objects;cursor=page.truncated?page.cursor:undefined;
    }while(cursor);
}
async function listing(env,params){
    const parse=(key,max)=>{
        const raw=params.get(key)??"0",n=Number(raw);
        check(/^\d+$/.test(raw)&&n<=max,"Invalid "+key+".");return n;
    };
    const page=parse("page",100000),category=parse("category",4);
    const q=(params.get("q")||"").slice(0,64).toLowerCase(),items=[];
    for await(const obj of listingObjects(env.BUCKET,"apps/",true)){
        if(!obj.customMetadata?.info)continue;
        const info=JSON.parse(obj.customMetadata.info);
        if((!category||info.category===category)&&(info.name+" "+info.id).toLowerCase().includes(q))items.push(info);
    }
    const field={popular:"downloads",new:"updated"}[params.get("sort")];
    items.sort((a,b)=>(field?b[field]-a[field]:0)||(a.id<b.id?-1:a.id>b.id?1:0));
    return {page,pages:Math.ceil(items.length/8),total:items.length,items:items.slice(page*8,page*8+8)};
}
async function countDownload(bucket,id){
    for(let i=0;i<6;i++){
        const {object,record}=await state(bucket,id);
        if(!record||record.hidden)return;
        record.downloads++;
        if(await putState(bucket,id,object,record))return;
    }
}
async function publish(env,request,preview){
    const user=await actor(request,env);
    const bucket=env.BUCKET;
    if(!user.owner && !(await account(bucket,user.id)).data.unlimited)await throttle(bucket,user.id);
    const limit=maxZip+10*MiB+262144,length=request.headers.get("Content-Length");
    if(length!==null && Number(length)>limit)fail(413,"Upload exceeds the multipart size limit.");
    if(!request.body)fail(400,"Choose a ZIP.");
    let received=0;
    const stream=request.body.pipeThrough(new TransformStream({transform(chunk,controller){
        received+=chunk.length;if(received>limit)fail(413,"Upload exceeds the multipart size limit.");controller.enqueue(chunk);
    }}));
    let form;
    try{form=await new Response(stream,{headers:{"Content-Type":request.headers.get("Content-Type")||""}}).formData();}
    catch{fail(received>limit?413:400,"Invalid or oversized multipart upload.");}
    check([...form].length<=20,"Too many form fields.");
    const {info,parts}=await preparePackage(form,!preview,env);
    if(preview)return json(info);
    const {id,version}=info,prior=await state(bucket,id);
    async function canPublish(record){
        if(record){await authorized(request,record,user);if(record.latest>=version)fail(409,"Publish a higher version.");}
    }
    await canPublish(prior.record);
    let used=[...parts.values()].reduce((n,a)=>n+(a.size??a.length),0);
    const quota=Number(env.F3_QUOTA_BYTES??1073741824);
    if(!Number.isSafeInteger(quota)||quota<=0)fail(503,"Invalid repository capacity.");
    for await(const entry of listingObjects(bucket,"releases/"))used+=entry.size;
    if(used>quota)fail(503,"Repository quota reached.");
    const prefix="releases/"+id+"/"+crypto.randomUUID()+"/",keys=[];
    const lease={id,version,prefix};
    await reserve(bucket,user,lease);
    let ambiguous=false,committed=false;
    try{
        for(const [role,value] of parts){
            const key=prefix+role;keys.push(key);
            await bucket.put(key,value);
        }
        for(let i=0;i<8;i++){
            const current=await state(bucket,id);
            const a=await account(bucket,user.id);
            if(a.data.lease?.prefix!==prefix || a.data.lease.until<=clock())fail(409,"Publication expired. Please retry.");
            await canPublish(current.record);
            const record=current.record||{versions:{},downloads:0};
            record.publisher=user.id;delete record.owner;
            record.latest=version;record.hidden=false;record.info={...info,updated:clock()};
            record.versions[version]=prefix;
            ambiguous=true;
            if(await putState(bucket,id,current.object,record)){committed=true;break;}
            ambiguous=false;
        }
        if(!committed)fail(409,"Application changed concurrently. Retry publication.");
        await settle(bucket,user,lease);
        return json({id,version},201);
    }finally{
        if(!ambiguous){
            await settle(bucket,user,lease);
            if(keys.length)await bucket.delete(keys);
        }
    }
}
async function route(request,env){
    const url=new URL(request.url),path=url.pathname,method=request.method,bucket=env.BUCKET;
    if(method==="GET" && Object.hasOwn(webFiles,path))
        return response(webFiles[path],contentTypes[path==="/"?"html":path.split(".").pop()]);
    if(method==="GET" && path==="/api/account")return json(await profile(bucket,await identity(request,env)));
    if(method==="POST" && path==="/api/publisher-privileges")return grant(request,env);
    if(method==="GET" && path==="/v1/publisher.pub")return response(env.F3_PUBLIC_KEY,"text/plain");
    if(method==="GET" && path==="/api/limits")return json({max_zip_bytes:maxZip,max_expanded_bytes:maxExpanded,max_entries:32});
    if(method==="GET" && ["/api/apps","/v1/catalog"].includes(path)){
        const list=await listing(env,url.searchParams);
        if(path==="/api/apps")return json(list);
        const fields=["id","name","developer","description","version","size","category","sha256","dependencies","asset_size","min_os","target_mask"];
        const apps=list.items.map(info=>Object.fromEntries(fields.map(k=>[k,info[k]])));
        // ABI 1 treats an absent size as no asset and a present size as positive.
        // Keep zero in the web API, but omit it before signing the device catalog.
        for(const app of apps)if(app.asset_size===0)delete app.asset_size;
        const data=await signed(env,{format:"frestore-catalog-1",target:"esp32s3",abi:1,page:list.page,pages:list.pages,apps});
        return response(data,"application/octet-stream",200,{"Content-Length":String(data.length)});
    }
    if(method==="POST" && ["/api/preview","/api/publish"].includes(path))return publish(env,request,path==="/api/preview");
    const match=/^\/api\/apps\/([a-z0-9-]{1,24})(?:\/(\d+)\/(zip|media\/(?:icon|screen-[0-3])))?$/.exec(path);
    const pkg=/^\/v1\/packages\/([a-z0-9-]{1,24})\/(\d+)(?:\/(asset))?$/.exec(path);
    if(!match&&!pkg)fail(404,"Resource unavailable.");
    const [,id,v,part]=match||pkg;
    if(method==="DELETE" && match&&!v){
        const user=await actor(request,env);
        for(let i=0;i<8;i++){
            const {object,record}=await state(bucket,id);await authorized(request,record,user);
            record.publisher=user.id;delete record.owner;record.hidden=true;if(await putState(bucket,id,object,record))return json({removed:true});
        }
        fail(409,"Application changed concurrently. Retry withdrawal.");
    }
    if(method!=="GET")fail(405,"Unsupported method.");
    const {record}=await state(bucket,id);
    if(!record||record.hidden)fail(404,"Resource unavailable.");
    if(!v)return json({...record.info,downloads:record.downloads});
    const prefix=record.versions[v],role=part?.replace("media/","")||"card";
    if(!prefix)fail(404,"Release unavailable.");
    const file=await bucket.get(prefix+role);if(!file)fail(404,"File unavailable.");
    const headers={"Content-Length":String(file.size)};
    if(role==="zip")headers["Content-Disposition"]='attachment; filename="'+id+'-'+v+'.zip"';
    if(role==="zip"||role==="card")await countDownload(bucket,id);
    return response(file.body,role==="zip"?"application/zip":part?.startsWith("media/")?"image/png":"application/octet-stream",200,headers);
}
export default {async fetch(request,env){
    try{return await route(request,env);}
    catch(e){return json({error:e.status?e.message:"Service temporarily unavailable."},e.status||503);}
}};
