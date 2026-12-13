import {spawn} from "node:child_process";
import {writeFileSync,readFileSync,existsSync,mkdirSync} from "node:fs";
import {join} from "node:path";
import {createInterface} from "node:readline/promises";
import {publicAddress} from "./server.mjs";

export async function publicSetup(root){
    const directory=join(root,"store-data");
    const settings=join(directory,"public-address.txt");
    const previous=existsSync(settings)?readFileSync(settings,"utf8").trim():"";
    if(!process.stdin.isTTY)throw Error("An interactive terminal is required for public mode.");
    const rl=createInterface({input:process.stdin,output:process.stdout});
    try{
        console.log("Alan adın bu sunucuya yönlenmeli. İnternet modu mağazayı ve hesap kaydını herkese açar.");
        const raw=(await rl.question("Mağaza alan adı"+(previous?" ["+previous+"]":"")+" > ")).trim()||previous;
        const origin=publicAddress(raw.startsWith("https://")?raw:"https://"+raw.toLowerCase());
        const host=new URL(origin);
        if(host.port||!host.hostname.includes(".")||/^[0-9.]+$/.test(host.hostname))
            throw Error("Geçerli bir alan adı gir.");
        if((await rl.question(origin+" adresini yayınlamak için EVET yaz > ")).trim()!=="EVET")
            throw Error("İnternet modu iptal edildi.");
        mkdirSync(directory,{recursive:true,mode:0o700});
        writeFileSync(settings,origin+"\n");
        return origin;
    }finally{rl.close();}
}

export function proxyFile(origin,port) {
    const domain=new URL(publicAddress(origin)).hostname;
    if(!Number.isInteger(port)||port<1||port>65535)throw Error("Invalid local port.");
    return "{\n    admin off\n}\n"+domain+" {\n    reverse_proxy 127.0.0.1:"+port+
        " {\n        header_up X-Real-IP {remote_host}\n    }\n}\n";
}
export function launchProxy(root,origin,port,onStop){
    const file=join(root,"store-data","Caddyfile");
    writeFileSync(file,proxyFile(origin,port));
    const command=process.platform==="win32"?join(root,"runtime","caddy.exe"):"caddy";
    const proxy=spawn(command,["run","--config",file,"--adapter","caddyfile"],
        {cwd:root,stdio:"inherit",windowsHide:true});
    proxy.on("error",()=>console.error("Caddy başlatılamadı."));
    proxy.on("close",code=>{
        if(code)console.error("HTTPS kapandı. Alan adını ve bağlantıyı kontrol et.");
        onStop();
    });
    return proxy;
}
