const appId=/^[a-z0-9][a-z0-9-]{0,23}$/;
const hex=bytes=>Array.from(new Uint8Array(bytes),n=>n.toString(16).padStart(2,"0")).join("");
const digest=async data=>hex(await crypto.subtle.digest("SHA-256",data));
function joined(...arrays){
    const bytes=new Uint8Array(arrays.reduce((n,a)=>n+a.length,0));
    let at=0;for(const a of arrays){bytes.set(a,at);at+=a.length;}return bytes;
}
async function signed(env,obj){
    const key=await crypto.subtle.importKey("pkcs8",Uint8Array.from(atob(env.F3_SIGNING_KEY),c=>c.charCodeAt(0)),{name:"ECDSA",namedCurve:"P-256"},false,["sign"]);
    const body=encoder.encode(JSON.stringify(obj));
    const raw=new Uint8Array(await crypto.subtle.sign({name:"ECDSA",hash:"SHA-256"},key,body));
    function integer(bytes){
        let start=0;while(start<31&&!bytes[start])start++;
        bytes=bytes.subarray(start);
        if(bytes[0]&128)bytes=joined([0],bytes);
        return joined([2,bytes.length],bytes);
    }
    const values=joined(integer(raw.subarray(0,32)),integer(raw.subarray(32)));
    return joined(encoder.encode(btoa(String.fromCharCode(...joined([48,values.length],values)))+"\n"),body);
}
function manifestJSON(raw){
    const str=decoder.decode(raw), obj=JSON.parse(str);
    check(obj && typeof obj==="object"&&!Array.isArray(obj),"Invalid manifest.");
    const stack=[];
    for(const match of str.matchAll(/"(?:\\[\s\S]|[^"\\])*"|[{}\[\]]/g)){
        const token=match[0];
        if(token==="{" || token==="[")stack.push(new Set());
        else if(token==="}" || token==="]")stack.pop();
        else if(/^\s*:/.test(str.slice(match.index+token.length))){
            const k=JSON.parse(token),keys=stack.at(-1);
            check(!keys.has(k),"Duplicate manifest field.");keys.add(k);
        }
    }
    return obj;
}
function validatePNG(data){
    check(data.length>=45 && data.length<=2*MiB && data.subarray(0,8).every((n,i)=>n===[137,80,78,71,13,10,26,10][i]),"Use PNG images up to 2 MiB.");
    const v=viewOf(data);
    let at=8,hasPixels=false;
    while(at+12<=data.length){
        const n=v.getUint32(at),end=at+12+n;
        check(end<=data.length && checksum(data.subarray(at+4,end-4))===v.getUint32(end-4),"Invalid PNG chunk.");
        const type=String.fromCharCode(...data.subarray(at+4,at+8));
        if(at===8){
            const w=v.getUint32(at+8),h=v.getUint32(at+12);
            check(type==="IHDR"&&n===13&&w&&h&&w*h<=2000000,"Use a PNG under two megapixels.");
        }else check(type!=="IHDR","Invalid PNG header.");
        if(type==="IDAT"&&n)hasPixels=true;
        if(type==="IEND"){check(!n&&end===data.length&&hasPixels,"Invalid PNG end.");return;}
        at=end;
    }
    fail(400,"Incomplete PNG.");
}
function field(val,limit,label,empty=false){
    check(typeof val==="string" && val.length<=limit && (empty||val.length) && !/[^ -~]/.test(val),"Invalid "+label+".");
    return val;
}
// FPM1 has no paths or archives. Its executable bytes become a signed card asset.
async function prepareFPM(file,form,env){
    check(file.size>=245 && file.size<=4096,"FPM1 must be 245 to 4096 bytes.");
    const b=new Uint8Array(await file.arrayBuffer()),v=viewOf(b),u32=at=>v.getUint32(at,true);
    check(b.length===file.size && [70,80,77,49,2,9,1].every((x,i)=>b[i]===x) &&
        [1,3].includes(b[7]) && b[8]<4 && b[9]>=1 && b[9]<=4 &&
        [1,5,4,0,0].every((x,i)=>b[203+i]===x),"Unsupported FPM target, ABI or permissions.");
    const n=v.getUint16(10,true),end=208+5*n,limit=b.length-32,starts=new Set(),jumps=[];
    check(n>0 && n<=512 && end<=limit && !b[end-5] &&
          await digest(b.subarray(0,limit))===hex(b.slice(limit)),"FPM integrity check failed.");
    let depth=0,pool=end;
    for(let i=0;i<n;i++){
        if(!depth)starts.add(i);
        const op=b[208+5*i],a=u32(209+5*i);
        check(op<=23 && (!a||[1,2,3,15,16,17].includes(op)) &&
            (![2,3].includes(op)||a<32) && (op!==20||b[7]===3),"Invalid VM operation.");
        if(op===15||op===16)jumps.push(a);
        if([1,2,20,23].includes(op))depth++;
        if([3,16,18,21].includes(op))depth--;
        if(op===22)depth-=5;
        if(op>=4&&op<=14){check(depth>=2,"Invalid expression.");depth--;}
        check(depth>=0&&depth<=16&&(![0,15,16].includes(op)||!depth),"Invalid VM stack.");
        if(op===17){
            const stop=b.indexOf(0,pool);
            check(end+a===pool&&stop>=pool&&stop<limit&&stop-pool<=45,"Invalid string table.");
            let text;try{text=decoder.decode(b.subarray(pool,stop));}catch{fail(400,"Invalid UTF-8.");}
            check(!/[\x00-\x1f\x7f]/.test(text),"Invalid text.");
            pool=stop+1;
        }
    }
    check(pool===limit&&jumps.every(i=>starts.has(i)),"Bad VM target or trailing bytes.");
    function read(start,stop){
        const cutoff=b.indexOf(0,start);
        check(cutoff>start && cutoff<stop && b.subarray(cutoff,stop).every(x=>!x) &&
              b.subarray(start,cutoff).every(x=>x>=32&&x<=126),"Invalid FPM field.");
        const value=String.fromCharCode(...b.subarray(start,cutoff));
        check(value.trim().length>0,"Empty FPM field.");return value;
    }
    const id=read(16,41),version=u32(12),name=read(41,76),developer=read(76,106),
          description=read(106,203),category=b[9],min_os="1.5.4",target_mask=7;
    check(appId.test(id)&&version>=1&&version<=999999,"Invalid FPM id or version.");
    for(const [k,x] of Object.entries({version,name,developer,description,category,min_os})){
        check(!form.has(k)||form.get(k)===String(x),"Change the FPM project and rebuild to edit "+k+".");
    }
    check(!form.get("icon")?.name&&!form.get("screens")?.name,"Use an unmodified FPM package.");
    const release_notes=field(form.get("release_notes")||"",512,"release notes",true);
    const language=["C","C++","C#","Python"][b[8]],permissions=b[7]===3?"Screen + buttons":"Screen only";
    const asset_sha256=await digest(b),asset_size=b.length;
    const card=await signed(env,{format:"frestore-card-1",target:"esp32s3",abi:1,id,name,version,category,
        min_os,target_mask,lines:["FPM1 / Freslest VM","Requires FPM-enabled OS 1.5.4",language,permissions],asset_size,asset_sha256});
    return {info:{id,name,developer,description,version,category,size:card.length,sha256:await digest(card),
        package_type:"fpm",language,permissions,asset_sha256,dependencies:[],asset_size,target_mask,min_os,
        zip_bytes:b.length,installed_bytes:b.length+card.length,release_notes,icon:false,screenshots:0,target:"esp32s3"},
        parts:new Map([["card",card],["asset",b]])};
}


async function preparePackage(form,publish,env){
    const file=form.get("package");
    check(file && typeof file.arrayBuffer==="function" && file.size<=maxZip,"Choose a ZIP of up to 32 MiB.");
    if(/\.fpm$/i.test(file.name))return prepareFPM(file,form,env);
    let members, manifest, obj;
    async function read(e){
        try{return await expand(e);}catch{fail(400,"Invalid ZIP data or checksum.");}
    }
    try{
        members=openZip(new Uint8Array(await file.arrayBuffer()));
        const manifests=[...members.values()].filter(e=>!e.dir && /\.json$/i.test(e.name));
        check(manifests.length===1 && manifests[0].size<=12288,"One manifest of up to 12 KiB is required.");
        manifest=manifests[0];obj=manifestJSON(await read(manifest));
    }catch(e){fail(400,e.message);}
    const parent=manifest.name.slice(0,manifest.name.lastIndexOf("/")+1);
    let changed=false;
    if(publish){
        for(const k of ["name","developer","description","version","category","min_os","release_notes"]){
            if(!form.has(k))continue;
            let val=form.get(k);
            if(k==="category"||k==="version"){check(/^\d{1,7}$/.test(val),"Invalid numeric field.");val=Number(val);}
            if(val!==(obj[k]??({min_os:"1.5",release_notes:""})[k])){obj[k]=val;changed=true;}
        }
        for(const [input,prop,max] of [["icon","icon",1],["screens","screenshots",4]]){
            const uploads=form.getAll(input).filter(f=>f.name);
            if(!uploads.length)continue;
            check(uploads.length<=max,"Too many images.");
            const old=obj[prop]??[];
            for(const name of Array.isArray(old)?old:[old]){
                const prior=members.get(parent+pathName(name));
                check(prior && prior!==manifest,"Invalid previous image reference.");
                await read(prior);members.delete(prior.name);
            }
            const fresh=[];
            for(const image of uploads){
                check(image.size<=2*MiB,"Image exceeds 2 MiB.");
                const name="f3-"+crypto.randomUUID()+".png",data=new Uint8Array(await image.arrayBuffer());
                fresh.push(name);members.set(parent+name,stored(parent+name,data));
            }
            obj[prop]=max===1?fresh[0]:fresh;changed=true;
        }
    }
    if(changed){
        const data=encoder.encode(JSON.stringify(obj));
        check(data.length<=12288,"Manifest exceeds 12 KiB.");members.set(manifest.name,stored(manifest.name,data));
    }
    check(members.size<=32 && [...members.values()].reduce((a,e)=>a+e.size,0)<=maxExpanded,"Edited package exceeds archive limits.");
    const {id,version,category,lines}=obj;
    check(typeof id==="string"&&appId.test(id),"Invalid application ID.");
    const name=field(obj.name,34,"name"),developer=field(obj.developer,29,"developer"),description=field(obj.description,96,"description");
    check(Number.isInteger(version)&&version>=1&&version<=999999 && Number.isInteger(category)&&category>=1&&category<=4,"Invalid version or category.");
    check(Array.isArray(lines)&&lines.length>0&&lines.length<=20,"Supply 1 to 20 card lines.");
    check(lines[0]!=="FPM1 / Freslest VM","Submit the original .fpm file.");
    lines.forEach(s=>field(s,45,"card line",true));
    check((obj.entry??"card")==="card" && (obj.target??"esp32s3")==="esp32s3" && (obj.abi??1)===1 &&
        Array.isArray(obj.dependencies??[]) && !(obj.dependencies??[]).length,"Only ESP32-S3 ABI 1 cards are supported.");
    const min_os=obj.min_os??"1.5",targets=obj.targets??["internal","sd","usb"];
    check(typeof min_os==="string" && /^(?:0|[1-9]\d{0,3})(?:\.(?:0|[1-9]\d{0,3})){1,2}$/.test(min_os),"Invalid minimum OS.");
    check(Array.isArray(targets)&&targets.length>=1&&targets.length<=3 && new Set(targets).size===targets.length &&
        targets.every(t=>["internal","sd","usb"].includes(t)),"Invalid installation targets.");
    const target_mask=targets.reduce((m,t)=>m|(1<<["internal","sd","usb"].indexOf(t)),0);
    const release_notes=field(obj.release_notes??"",512,"release notes",true);
    const device={format:"frestore-card-1",target:"esp32s3",abi:1,id,name,version,category,min_os,target_mask,lines};
    const claimed=new Set([manifest.name]),parts=new Map();
    async function take(ref,role,limit){
        const key=parent+pathName(ref),e=members.get(key);
        check(e&&!e.dir&&!claimed.has(key)&&e.size>0&&e.size<=limit,"Invalid referenced package member.");
        claimed.add(key);const bytes=await read(e);parts.set(role,bytes);return bytes;
    }
    let asset_size=0;
    if(obj.asset){const data=await take(obj.asset,"asset",maxExpanded);asset_size=data.length;device.asset_size=asset_size;device.asset_sha256=await digest(data);}
    const pictures=obj.screenshots??[];
    check(Array.isArray(pictures)&&pictures.length<=4,"At most four screenshots.");
    if(obj.icon)validatePNG(await take(obj.icon,"icon",2*MiB));
    for(const [i,ref] of pictures.entries())validatePNG(await take(ref,"screen-"+i,2*MiB));
    for(const e of members.values()){
        if(claimed.has(e.name))continue;
        check(e.dir || (/\.(md|txt)$/i.test(e.name)&&e.size<=65536),"Unexpected file outside the manifest.");
        await read(e);
    }
    const card=await signed(env,device),zip=changed?writeZip(members):file;
    check(zip.size<=maxZip && card.length<=4096,"Edited ZIP or signed card exceeds the size limit.");
    parts.set("card",card);parts.set("zip",zip);
    const info={id,name,developer,description,version,size:card.length,category,sha256:await digest(card),dependencies:[],
        asset_size,target_mask,min_os,zip_bytes:zip.size,installed_bytes:card.length+asset_size,
        release_notes,icon:!!obj.icon,screenshots:pictures.length,target:"esp32s3"};
    return {info,parts};
}

