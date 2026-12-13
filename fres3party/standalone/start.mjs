import {readFileSync,existsSync} from "node:fs";
import {join,dirname} from "node:path";
import {fileURLToPath} from "node:url";
import {createInterface} from "node:readline/promises";
import {Writable} from "node:stream";
import {spawn} from "node:child_process";
import {createStore} from "./server.mjs";
import {publicSetup,launchProxy} from "./public.mjs";

const root=dirname(fileURLToPath(import.meta.url));
const options=new Set(process.argv.slice(2));
async function setup(store,reset){
    if(!process.stdin.isTTY)throw Error("Run the server in a local terminal to set the owner password first.");
    console.log("Fres3Party   /   yunusaay211\n12–128 karakterlik yeni bir parola gir. Yazdığın karakterler görünmez.");
    const sink=new Writable({write(chunk,encoding,done){done();}});
    const rl=createInterface({input:process.stdin,output:sink,terminal:true});
    try{
        while(true){
            process.stdout.write("Parola > ");
            const first=await rl.question("");
            process.stdout.write("\nParolayı tekrar gir > ");
            const second=await rl.question("");
            process.stdout.write("\n");
            if(first!==second||first.length<12||first.length>128){
                console.log("Parolalar aynı olmalı ve 12–128 karakter içermeli.");
                continue;
            }
            await store.auth.setup(first,reset);
            break;
        }
    }finally{rl.close();}
}
async function main(){
    process.umask(0o077);
    const config=JSON.parse(readFileSync(join(root,"server.json"),"utf8"));
    const directory=join(root,"store-data");
    const port=config.port??8787;
    if(!Number.isInteger(port)||port<1||port>65535)throw Error("Check server.json port.");
    if(options.has("--backup")&&!existsSync(join(directory,"store.sqlite")))throw Error("No database to back up.");
    const publish=options.has("--public");
    const publicOrigin=publish?await publicSetup(root):config.publicOrigin;
    const store=createStore({directory,publicOrigin});
    try{
        if(options.has("--backup")){
            const name="backup-"+Date.now()+".sqlite";
            await store.backup(join(root,name));
            console.log("Yedek kaydedildi  "+name);
            await store.close();return;
        }
        const reset=options.has("--reset-owner");
        if(reset||!store.auth.owner())await setup(store,reset);
        if(reset){console.log("Yönetici parolası değişti. Eski oturumlar kapandı.");await store.close();return;}
        await store.migrate(join(root,"seed"));
        const address=await store.start(port);
        console.log("\nFres3Party     "+address+"\nYönetici       yunusaay211");
        console.log("Mağaza anahtarı  "+store.fingerprint+"\nKart bağlantısı  "+(store.publicOrigin||"USB"));
        console.log("Sunucuyu durdurmak için Ctrl+C kullan.\n");
        if(options.has("--open") && process.platform==="win32"){
            const child=spawn("explorer.exe",[address],{detached:true,stdio:"ignore"});
            child.on("error",()=>console.log(address));child.unref();
        }
        let closing=false,proxy;
        const stop=async()=>{
            if(closing)return;
            closing=true;
            if(proxy&&proxy.exitCode===null)proxy.kill();
            await store.close();
        };
        if(publish)proxy=launchProxy(root,store.publicOrigin,port,stop);
        process.on("SIGINT",stop);process.on("SIGTERM",stop);
    }catch(e){await store.close();throw e;}
}
main().catch(e=>{console.error(e.code==="EADDRINUSE"?"Bu port kullanımda. Çalışan Fres3Party penceresini kontrol et.":e.message);process.exitCode=1;});
