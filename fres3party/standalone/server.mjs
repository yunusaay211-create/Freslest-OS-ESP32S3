import {createServer} from "node:http";
import {Readable} from "node:stream";
import {pipeline} from "node:stream/promises";
import {readFileSync,existsSync} from "node:fs";
import {join} from "node:path";
import {hash,openStore} from "./storage.mjs";
import {accounts} from "./accounts.mjs";
import catalog from "./catalog.mjs";

function json(body,status=200,headers={}){
    return Response.json(body,{status,headers:{"Cache-Control":"no-store","X-Content-Type-Options":"nosniff",...headers}});
}
function reject(status,message){throw Object.assign(new Error(message),{status});}

export function publicAddress(value){
    if(!value)return "";
    let u;
    try{u=new URL(value);}catch{throw Error("Enter a complete HTTPS address in server.json.");}
    if(u.protocol!=="https:" || (u.origin!==value && u.origin+"/"!==value) || u.origin.length>119 ||
       !u.hostname.split(".").every(label=>/^[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?$/.test(label)))
        throw Error("Use an HTTPS domain with no path or user information, up to 119 characters.");
    return u.origin;
}

async function smallJSON(req){
    if(!/^application\/json(?:;|$)/i.test(req.headers["content-type"]||""))reject(415,"Send JSON.");
    let size=0;
    const parts=[];
    for await(const part of req){
        size+=part.length;
        if(size>2048)reject(413,"Account request too large.");
        parts.push(part);
    }
    try{return JSON.parse(Buffer.concat(parts).toString());}
    catch{reject(400,"Invalid account request.");}
}

export function createStore({directory,publicOrigin="",quotaBytes=1073741824}){
    publicOrigin=publicAddress(publicOrigin);
    const store=openStore(directory);
    const auth=accounts(store.db);
    const common={...store.env,F3_QUOTA_BYTES:quotaBytes};
    async function route(req){
        const host=req.headers.host,port=req.socket.localPort;
        const local=host==="127.0.0.1:"+port||host==="localhost:"+port;
        const secure=!local && publicOrigin && host===new URL(publicOrigin).host &&
            req.headers["x-forwarded-proto"]==="https";
        if(!local&&!secure)reject(421,"Unconfigured store address.");
        const origin=local?"http://"+host:publicOrigin;
        const path=req.url;
        if(!/^\/(?!\/)/.test(path)||path.includes("\\"))reject(400,"Invalid URL.");
        const write=req.method!=="GET"&&req.method!=="HEAD";
        if(write && (req.headers.origin!==origin || req.headers["x-fres3party-request"]!=="1"))
            reject(403,"Open the Fres3Party publisher page first.");
        if(Number(req.headers["content-length"]||0)>44564480)reject(413,"Upload too large.");
        if(req.method==="GET"&&path==="/api/store")
            return json({origin:publicOrigin||"USB",key:common.F3_PUBLIC_KEY,fingerprint:store.fingerprint});
        const login=/^\/api\/(login|logout|register)$/.exec(path);
        if(login && req.method==="POST"){
            const input=await smallJSON(req);
            const who=secure&&req.headers["x-real-ip"]||req.socket.remoteAddress;
            const cookie=await auth.change(login[1],input,req.headers,secure,who);
            return json({ok:true},200,{"Set-Cookie":cookie});
        }
        const headers=new Headers();
        for(const name of ["content-type","content-length","origin","x-fres3party-request","authorization"]){
            if(req.headers[name])headers.set(name,req.headers[name]);
        }
        const request=new Request(origin+path,{method:req.method,headers,
            ...(write?{body:Readable.toWeb(req),duplex:"half"}:{})});
        return catalog.fetch(request,{...common,publisher:auth.identity(req.headers,secure)});
    }
    const server=createServer({requestTimeout:120000,headersTimeout:15000},async(req,res)=>{
        let reply;
        try{reply=await route(req);}
        catch(e){reply=json({error:e.status?e.message:"The store could not process this request."},e.status||500);}
        try{
            res.writeHead(reply.status,Object.fromEntries(reply.headers));
            if(reply.body)await pipeline(Readable.fromWeb(reply.body),res);
            else res.end();
        }catch{res.destroy();}
    });
    async function start(port=8787){
        if(!auth.owner())throw Error("Create the owner account from the local console first.");
        return new Promise((resolve,reject)=>{
            server.once("error",reject);
            server.listen(port,"127.0.0.1",()=>resolve("http://127.0.0.1:"+server.address().port));
        });
    }
    // Only bundled, verified seed files are accepted here. An existing app
    // (even if withdrawn) is never replaced on startup.
    async function migrate(seedFolder) {
        const manifest=join(seedFolder,"catalog.json");
        if(!existsSync(manifest))return;
        const publisher=auth.owner();
        if(!publisher)throw Error("Owner setup is incomplete.");
        const entries=JSON.parse(readFileSync(manifest,"utf8"));
        for(const item of entries){
            if(!/^[a-z0-9][a-z0-9-]{0,23}$/.test(item.id))throw Error("Invalid seed ID.");
            const key="apps/"+item.id;
            if(common.BUCKET.get(key))continue;
            const file=readFileSync(join(seedFolder,item.id+".zip"));
            if(hash(file)!==item.sha256)throw Error("Invalid seed archive: "+item.id);
            const form=new FormData();
            form.set("package",new File([file],item.id+".zip",{type:"application/zip"}));
            const request=new Request("http://localhost/api/publish",{method:"POST",body:form,
                headers:{Origin:"http://localhost","X-Fres3Party-Request":"1"}});
            const reply=await catalog.fetch(request,{...common,publisher});
            const result=await reply.json();
            if(!reply.ok || result.id!==item.id || result.version!==item.version)
                throw Error(result.error||"Could not import "+item.id);
            const row=common.BUCKET.get(key),record=row.json();
            record.downloads=item.downloads;
            record.info.updated=item.updated;
            await common.BUCKET.put(key,JSON.stringify(record),{onlyIf:{etagMatches:row.etag},
                customMetadata:{info:JSON.stringify({...record.info,downloads:item.downloads})}});
        }
    }
    return {auth,start,migrate,fingerprint:store.fingerprint,backup:store.backup,publicOrigin,
        async close(){
            if(server.listening)await new Promise(resolve=>server.close(resolve));
            store.close();
        }};
}
