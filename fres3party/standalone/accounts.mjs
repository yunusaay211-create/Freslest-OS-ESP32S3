import {randomBytes,scrypt,timingSafeEqual} from "node:crypto";
import {promisify} from "node:util";
import {hash} from "./storage.mjs";

const derive=promisify(scrypt);
const ttl=7*86400;
const ownerName="yunusaay211";
const clock=()=>Math.floor(Date.now()/1000);
const error=(status,message)=>{throw Object.assign(new Error(message),{status});};
const params={N:32768,r:8,p:3,maxmem:64*1024*1024};
const secret=()=>randomBytes(32).toString("base64url");
function passwordPolicy(password) {
    if(typeof password!=="string" || password.length<12 || password.length>128)
        error(400,"Choose a password with 12–128 characters.");
}
function newId(){return "f3-"+hash(randomBytes(32));}

export function accounts(db){
    const find=db.prepare("SELECT * FROM users WHERE username=?");
    const owner=()=>db.prepare("SELECT id,username,owner FROM users WHERE owner=1").get();
    const insert=db.prepare("INSERT OR IGNORE INTO users(id,username,salt,verifier,owner) VALUES (?,?,?,?,?)");
    const dummySalt=randomBytes(16);
    const attempts=new Map();
    let running=0;
    async function verifier(password,salt){
        if(running>=4)error(429,"Sign-in service busy. Please retry shortly.");
        running++;
        try{return await derive(password,salt,32,params);}
        finally{running--;}
    }
    function throttle(client,signup){
        const bucket=Math.floor(clock()/900);
        const key=hash(client)+(signup?"-new":"-login");
        if(attempts.size>2048){
            for(const [k,v] of attempts)if(v.bucket!==bucket)attempts.delete(k);
            if(attempts.size>2048)error(429,"Try again later.");
        }
        const record=attempts.get(key);
        const count=record?.bucket===bucket?record.count+1:1;
        attempts.set(key,{count,bucket});
        if(count>(signup?6:30))error(429,"Too many requests. Try again in 15 minutes.");
    }
    // Local console only. Web registration can never create or recover the owner.
    async function setup(password,reset=false) {
        passwordPolicy(password);
        const salt=randomBytes(16),key=await verifier(password,salt);
        const user=owner();
        if(!user){
            if(!insert.run(newId(),ownerName,salt,key,1).changes)error(409,"Owner setup conflict.");
        }else{
            if(!reset)error(409,"Owner already exists.");
            db.exec("BEGIN IMMEDIATE");
            try{
                db.prepare("UPDATE users SET salt=?,verifier=? WHERE id=?").run(salt,key,user.id);
                db.prepare("DELETE FROM sessions WHERE id=?").run(user.id);
                db.exec("COMMIT");
            }catch(e){db.exec("ROLLBACK");throw e;}
        }
        return owner();
    }
    const cookieName=secure=>secure?"__Host-f3sid":"f3sid";
    const cookie=(secure,value)=>cookieName(secure)+"="+value+"; HttpOnly; SameSite=Strict; Path=/; Max-Age="+
        (value?ttl:0)+(secure?"; Secure":"");
    function token(headers,secure){
        const prefix=cookieName(secure)+"=";
        const value=(headers.cookie||"").split(";").map(x=>x.trim()).find(x=>x.startsWith(prefix))?.slice(prefix.length);
        return value&&/^[a-zA-Z0-9_-]{43}$/.test(value)?hash(value):null;
    }
    function identity(headers,secure) {
        const digest=token(headers,secure);
        if(!digest)return null;
        return db.prepare(`SELECT u.id,u.username,u.owner FROM sessions s JOIN users u ON u.id=s.id
                           WHERE s.digest=? AND s.expires>?`).get(digest,clock())||null;
    }
    async function change(action,body,headers,secure,address) {
        const old=token(headers,secure);
        if(action==="logout"){
            if(old)db.prepare("DELETE FROM sessions WHERE digest=?").run(old);
            return cookie(secure,"");
        }
        const signup=action==="register";
        throttle(address,signup);
        const name=typeof body?.username==="string"?body.username.trim().toLowerCase():"";
        if(!/^[a-z0-9][a-z0-9_-]{2,27}$/.test(name))error(400,"Use 3–28 letters, numbers, underscores or hyphens.");
        const password=body.password;
        if(typeof password!=="string"||!password||password.length>128)error(400,"Enter your password.");
        let user=find.get(name);
        if(signup){
            passwordPolicy(password);
            const salt=randomBytes(16);
            const key=await verifier(password,salt);
            if(name===ownerName || !insert.run(newId(),name,salt,key,0).changes)error(409,"This name is unavailable.");
            user=find.get(name);
        }else{
            const key=await verifier(password,user?.salt||dummySalt);
            if(!user||!timingSafeEqual(key,user.verifier))error(401,"Incorrect username or password.");
        }
        if(old)db.prepare("DELETE FROM sessions WHERE digest=?").run(old);
        const raw=secret();
        db.prepare("DELETE FROM sessions WHERE expires<=?").run(clock());
        db.prepare("INSERT INTO sessions VALUES(?,?,?)").run(hash(raw),user.id,clock()+ttl);
        return cookie(secure,raw);
    }
    return {owner,setup,identity,change};
}
