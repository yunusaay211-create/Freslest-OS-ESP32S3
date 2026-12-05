const week=604800;
async function identity(request,env){
    const id=request.headers.get("oai-authenticated-user-id");
    const email=request.headers.get("oai-authenticated-user-email")?.trim().toLowerCase();
    if(!id||!email)return null;
    return {id:"f3-"+await digest(encoder.encode(id)),owner:!!env.FRESLEST_OWNER_EMAIL &&
        email===env.FRESLEST_OWNER_EMAIL.trim().toLowerCase()};
}
async function actor(request,env){
    const user=await identity(request,env);
    if(!user)fail(401,"Sign in with ChatGPT to publish or manage applications.");
    if(request.headers.get("Origin")!==new URL(request.url).origin || request.headers.get("X-Fres3Party-Request")!=="1")
        fail(403,"Use the publisher portal to make this change.");
    return user;
}
async function account(bucket,id){
    const key="accounts/"+id,object=await bucket.get(key);
    return {key,object,data:object?await object.json():{unlimited:false,last:0}};
}
function saveAccount(bucket,a){
    return bucket.put(a.key,JSON.stringify(a.data),{onlyIf:condition(a.object)});
}
async function profile(bucket,user){
    if(!user)return {signed_in:false};
    for(let i=0;i<8;i++){
        const a=await account(bucket,user.id);
        if(!a.object && !await saveAccount(bucket,a))continue;
        const role=user.owner?"owner":a.data.unlimited?"privileged":"regular";
        return {signed_in:true,publisher_id:user.id,role,next_publication:role==="regular" && a.data.last?a.data.last+week:0};
    }
    fail(409,"Publisher account changed. Retry.");
}
async function grant(request,env){
    const user=await actor(request,env);
    if(!user.owner)fail(403,"Only the project owner can change publisher privileges.");
    if(Number(request.headers.get("Content-Length"))>1024)fail(413,"Invalid publisher request.");
    const body=await request.json().catch(()=>null);
    check(body && /^f3-[a-f0-9]{64}$/.test(body.id) && typeof body.unlimited==="boolean","Enter a valid publisher ID.");
    check(body.id!==user.id,"The owner already has unlimited publication.");
    for(let i=0;i<8;i++){
        const a=await account(env.BUCKET,body.id);
        if(!a.object)fail(404,"Publisher not found. Ask them to sign in and open the publishing page.");
        a.data.unlimited=body.unlimited;
        if(await saveAccount(env.BUCKET,a))return json({id:body.id,unlimited:body.unlimited});
    }
    fail(409,"Publisher changed. Retry.");
}
// A recovering writer changes the app ETag before releasing an expired lease.
// Every publisher reads the app ETag before checking its lease.
async function settle(bucket,user,lease,expired=false){
    for(let i=0;i<16;i++){
        const a=await account(bucket,user.id);
        if(a.data.lease?.prefix!==lease.prefix)return;
        const {object,record}=await state(bucket,lease.id);
        if(record?.versions[lease.version]===lease.prefix){
            a.data.last=record.info.updated;
        }else if(expired){
            if(record)record.fenceRevision=crypto.randomUUID();
            const fenced=record?await putState(bucket,lease.id,object,record):
                await bucket.put("apps/"+lease.id,JSON.stringify({fence:crypto.randomUUID()}),{onlyIf:condition(object)});
            if(!fenced)continue;
            await bucket.delete(["zip","card","asset","icon","screen-0","screen-1","screen-2","screen-3"].map(role=>lease.prefix+role));
        }
        delete a.data.lease;
        if(await saveAccount(bucket,a))return;
    }
    fail(409,"Publication is settling. Retry shortly.");
}
async function reserve(bucket,user,lease){
    for(let i=0;i<16;i++){
        const a=await account(bucket,user.id);
        if(a.data.lease){
            if(a.data.lease.until>clock())fail(409,"Another publication is in progress.");
            await settle(bucket,user,a.data.lease,true);continue;
        }
        if(!user.owner&&!a.data.unlimited && a.data.last && clock()<a.data.last+week)
            fail(429,"Your next publication is available "+new Date((a.data.last+week)*1000).toISOString()+".");
        a.data.lease={...lease,until:clock()+120};
        if(await saveAccount(bucket,a))return;
    }
    fail(409,"Account changed concurrently. Retry.");
}
