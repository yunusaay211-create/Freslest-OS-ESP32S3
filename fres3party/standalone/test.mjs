import test from "node:test";
import assert from "node:assert/strict";
import {createHash,randomUUID,verify} from "node:crypto";
import {readFileSync,mkdtempSync,rmSync,mkdirSync} from "node:fs";
import {tmpdir} from "node:os";
import {join} from "node:path";
import {createStore,publicAddress} from "./server.mjs";
import {proxyFile} from "./public.mjs";

// Build the fixture with the same ZIP format used by the browser.
const zipSource=readFileSync(new URL("../hosted/zip.js",import.meta.url),"utf8");
const zip=Function(zipSource+"\nreturn bytes=>writeZip(new Set([stored('manifest.json',bytes)]));")();
function app(id,version=1){
    const data={id,name:"Sample",developer:"Alice",description:"Fixture",version,category:1,lines:["Hello"]};
    const form=new FormData();
    const bytes=zip(new TextEncoder().encode(JSON.stringify(data)));
    form.set("package",new File([bytes],id+".zip",{type:"application/zip"}));
    return form;
}
function client(origin){
    let cookie="";
    async function request(path,body,status=200,headers={}){
        const h=new Headers({"X-Fres3Party-Request":"1",Origin:origin,...headers});
        if(cookie)h.set("Cookie",cookie);
        if(body&&!(body instanceof FormData)){h.set("Content-Type","application/json");body=JSON.stringify(body);}
        const response=await fetch(origin+path,{headers:h,method:body?"POST":"GET",body});
        if(response.status!==status)assert.fail(path+" "+response.status+" "+await response.text());
        const set=response.headers.get("set-cookie");
        if(set){
            assert.match(set,/HttpOnly; SameSite=Strict/);
            cookie=set.split(";")[0];
        }
        return response;
    }
    return {request,api:async(...a)=>(await request(...a)).json()};
}
test("independent accounts, publisher rights, signing and backup",async t=>{
    const root=mkdtempSync(join(tmpdir(),"f3-tests-"));
    const directory=join(root,"live");
    const store=createStore({directory});
    t.after(async()=>{await store.close();rmSync(root,{recursive:true,force:true});});
    await assert.rejects(store.start(0),/owner/);
    const password=randomUUID();
    await store.auth.setup(password);
    const origin=await store.start(0);
    const visitor=client(origin),alice=client(origin),admin=client(origin),bob=client(origin);
    assert.equal((await visitor.api("/api/store")).origin,"USB");
    assert.equal((await visitor.api("/api/account")).signed_in,false);
    assert.equal((await visitor.api("/api/account",undefined,200,{"oai-authenticated-user-id":"test","oai-authenticated-user-email":"test@example.com"})).signed_in,false);
    assert.equal((await fetch(origin+"/api/register",{method:"POST",body:"{}"})).status,403);
    await visitor.api("/api/publish",app("hello"),401);
    await visitor.api("/api/register",{username:"YUNUSAAY211",password},409);
    await visitor.api("/api/login",{username:"yunusaay211",password:randomUUID()},401);
    await admin.api("/api/login",{username:"yunusaay211",password});
    assert.equal((await admin.api("/api/account")).role,"owner");
    await alice.api("/api/register",{username:"alice",password,owner:true,unlimited:true});
    const info=await alice.api("/api/account");
    assert.equal(info.role,"regular");
    await bob.api("/api/register",{username:"bob",password});
    await bob.api("/api/publisher-privileges",{id:info.publisher_id,unlimited:true},403);
    assert.equal((await alice.api("/api/preview",app("hello"))).id,"hello");
    await alice.api("/api/publish",app("hello"),201);
    await alice.api("/api/publish",app("hello",2),429);
    await alice.api("/api/publish",app("other"),429);
    await bob.api("/api/publish",app("hello",2),403);
    await admin.api("/api/publisher-privileges",{id:info.publisher_id,unlimited:true});
    assert.equal((await alice.api("/api/account")).role,"privileged");
    await alice.api("/api/publish",app("hello",2),201);
    await alice.api("/api/publish",app("other"),201);
    await admin.api("/api/publisher-privileges",{id:info.publisher_id,unlimited:false});
    await alice.api("/api/publish",app("three"),429);
    await admin.api("/api/publish",app("owner-app"),201);
    await admin.api("/api/publish",app("owner-app",2),201);
    const listing=await visitor.api("/api/apps");
    assert.equal(listing.total,3);
    assert(listing.items.every(item=>item.asset_size===0));
    const key=Buffer.from(await (await visitor.request("/v1/publisher.pub")).text(),"base64");
    assert.equal(createHash("sha256").update(key).digest("hex").slice(0,16),store.fingerprint);
    for(const path of ["/v1/catalog","/v1/packages/hello/2"]){
        const buf=Buffer.from(await (await visitor.request(path)).arrayBuffer());
        const sep=buf.indexOf(10);
        const signature=Buffer.from(buf.subarray(0,sep).toString(),"base64");
        assert(verify("sha256",buf.subarray(sep+1),{key,type:"spki",format:"der"},signature));
        if(path==="/v1/catalog"){
            const {apps}=JSON.parse(buf.subarray(sep+1));
            assert.equal(apps.length,3);
            assert(apps.every(item=>!Object.hasOwn(item,"asset_size")));
        }
    }
    await alice.api("/api/logout",{});
    assert.equal((await alice.api("/api/account")).signed_in,false);
    await store.auth.setup(randomUUID(),true);
    assert.equal((await admin.api("/api/account")).signed_in,false);
    const restored=join(root,"restore");
    mkdirSync(restored);
    await store.backup(join(restored,"store.sqlite"));
    const copy=createStore({directory:restored,publicOrigin:"https://store.example.com"});
    try{
        const reopened=client(await copy.start(0));
        assert.equal((await reopened.api("/api/store")).origin,"https://store.example.com");
        assert.equal(copy.fingerprint,store.fingerprint);
        assert.equal((await reopened.api("/api/apps")).total,3);
    }finally{await copy.close();}
});
test("HTTPS address and proxy configuration",()=>{
    assert.equal(publicAddress("https://store.example.com/"),"https://store.example.com");
    for(const address of ["http://example.com","https://example.com/test","https://user@example.com","https://a_.com","https://a.com?x","https://example.com\nnext"])
        assert.throws(()=>publicAddress(address));
    assert.match(proxyFile("https://store.example.com",8787),/reverse_proxy 127\.0\.0\.1:8787/);
});
