import {Device} from "./device.js";
const $=id=>document.getElementById(id);
const sections=["catalog","device","publish"], volumes=["Internal Storage","SD Card","USB Storage"];
const filters={catalog:["All applications",0],games:["Games",4],tools:["System tools",1],education:["Education",2],media:["Media and utilities",3],new:["New releases",0],popular:["Popular applications",0],updates:["Application updates",0]};
const state={page:0,query:"",route:"catalog",device:null,installed:[],selected:null,transfer:null,serial:0};
const bytes=n=>n<1024?n+" B":n<1048576?(n/1024).toFixed(1)+" KiB":(n/1048576).toFixed(1)+" MiB";
const node=(tag,text,cls)=>{let n=document.createElement(tag);if(text!==undefined)n.textContent=text;if(cls)n.className=cls;return n;};
const button=(label,fn)=>{let b=node("button",label);b.type="button";b.onclick=guard(fn);return b;};
const message=s=>{$("feedback").textContent=s;};
const guard=fn=>async event=>{try{await fn(event);}catch(e){message(e.message||String(e));}};
async function api(path,options){
    if(options?.method && options.method!=="GET")options={...options,headers:{...options.headers,"X-Fres3Party-Request":"1"}};
    const r=await fetch(path,options);
    if(!r.ok){const text=await r.text();let reason;try{reason=JSON.parse(text).error;}catch{}
        throw Error(reason||("Request failed ("+r.status+")."));}
    return r.json();
}
const board=new Device(()=>{state.device=null;state.installed=[];devicePanel();message("USB connection closed. Reconnect to refresh the device.");});
const installedVersion=id=>Math.max(0,...state.installed.filter(x=>x.id===id&&x.owner===0).map(x=>x.version));
function icon(info){
    if(!info.icon)return node("span",info.name.charAt(0),"appicon");
    const img=node("img",undefined,"appicon");img.alt="";img.src="/api/apps/"+info.id+"/"+info.version+"/media/icon";return img;
}
function tile(info){
    const el=node("article",undefined,"card");el.append(icon(info),node("h3",info.name),node("span",info.developer+" · v"+info.version,"muted"),
         node("p",info.description),button("App details",()=>details(info.id)));return el;
}
async function catalog(){
    const seq=++state.serial;
    const [title,cat]=filters[state.route]||filters.catalog;
    $("catalog-title").textContent=title;
    let result;
    if(state.route==="updates"){
        const ids=[...new Set(state.installed.map(i=>i.id))];
        const latest=await Promise.all(ids.map(id=>api("/api/apps/"+id).catch(()=>null)));
        const entries=latest.filter(i=>i && i.version>installedVersion(i.id) && i.name.toLowerCase().includes(state.query.toLowerCase()));
        result={items:entries.slice(8*state.page,8*state.page+8),pages:Math.ceil(entries.length/8),total:entries.length};
    }else result=await api("/api/apps?"+new URLSearchParams({page:state.page,category:cat,q:state.query,sort:state.route}));
    if(seq!==state.serial)return;
    $("cards").replaceChildren(...result.items.map(tile));
    if(!result.items.length)$("cards").append(node("p",state.route==="updates"?(state.device?"Your installed apps are up to date.":"Connect your device to check for updates."):state.query?"No applications match this search.":"No applications have been published here yet."));
    $("total").textContent=result.total+" "+(result.total===1?"application":"applications");
    $("page").textContent=result.pages?"Page "+(state.page+1)+" of "+result.pages:"";
    $("prev").disabled=state.page===0;$("next").disabled=state.page+1>=result.pages;
}
async function route(){
    state.route=(location.hash||"#catalog").slice(1);
    if(!(state.route in filters) && !sections.includes(state.route))state.route="catalog";
    state.page=0;state.query="";$("search").value="";message("");
    const visible=state.route in filters?"catalog":state.route;
    for(const section of sections)$(section).hidden=section!==visible;
    for(const a of document.querySelectorAll("nav a")){if(a.hash==="#"+state.route)a.setAttribute("aria-current","page");else a.removeAttribute("aria-current");}
    if(visible==="catalog")await catalog();else {state.serial++;if(visible==="device"){devicePanel();await storeProfile();}if(visible==="publish")await publisherProfile();}
}
function devicePanel(){
    const d=state.device;$("connect").textContent=d?"Disconnect":"Connect device";
    $("device-state").textContent=d?d.model+" · Freslest OS "+d.os+" · F3DP "+d.protocol:"On your device select Fres3Party → USB → Enable USB transfer. Connect the native USB/OTG port, then choose Connect device.";
    $("store-link").disabled=!d || !storeInfo || !!state.transfer;
    $("refresh-device").disabled=!d || !!state.transfer;$("metrics").replaceChildren();$("installed").replaceChildren();
    if(!d)return;
    function metric(title,value){const el=node("div",undefined,"metric");el.append(node("strong",title),node("p",value));$("metrics").append(el);}
    metric("Physical flash",bytes(d.flash));metric("PSRAM",bytes(d.psram));
    d.volumes.forEach(([ready,total,free],i)=>metric(volumes[i],ready?bytes(free)+" free of "+bytes(total):i===2?"Unavailable in native USB device mode":"Unavailable"));
    metric("Installed applications",String(state.installed.length));
    for(const item of state.installed){const el=node("div",undefined,"record");
        el.append(node("span",item.name+" · v"+item.version+" · "+volumes[item.storage]),button("Remove",async()=>{
            if(state.transfer || !confirm("Remove "+item.name+" from "+volumes[item.storage]+"?"))return;
            await board.command("REMOVE "+[item.storage,item.id,item.version,item.owner].join(" "));await refresh();}));$("installed").append(el);}
}
async function queryDevice(line){
    for(let i=0;;i++){try{return await board.command(line);}catch(e){
        if(!e.message.includes("Device is busy") || i===12)throw e;await new Promise(r=>setTimeout(r,250));}}
}
async function refresh(){
    state.device=await board.command("HELLO");
    const list=[];
    for(let i=0;;i++){const row=await queryDevice("LIST "+i);if(!row)break;list.push(row);}
    state.installed=list;devicePanel();
}
async function connect(){
    if(state.transfer)throw Error("Finish or cancel the active transfer first.");
    if(state.device){await board.close();state.device=null;state.installed=[];devicePanel();return;}
    if(board.port)await board.close();
    // requestPort is called in the click handler before any network operation.
    state.device=await board.open();await refresh();message("Device connected.");
    if(state.route==="updates")await catalog();
    else if(state.route==="device")await storeProfile();
}
let storeInfo=null;
async function storeProfile(){
    const info=await api("/api/store");
    if(info.fingerprint!==await fingerprint())throw Error("Store key mismatch. Reload and try again.");
    storeInfo=info;
    $("store-address").textContent=info.origin==="USB"?"Local store · USB transfers only":info.origin;
    $("store-key").textContent=info.fingerprint;
    $("store-link").disabled=!state.device||!!state.transfer;
    $("store-progress").textContent=state.device?.key===info.fingerprint?
        "The store key matches. Link again only if the server address changed.":
        "On the card, open Fres3Party → USB and stay on that screen. Requires OS 1.5.4 or later.";
}
$("store-link").onclick=guard(async()=>{
    if(!state.device||state.transfer)return;
    $("store-link").disabled=true;
    try{
        await storeProfile();
        $("store-link").disabled=true;
        const proposal=await queryDevice("STORE "+storeInfo.origin+" "+storeInfo.key);
        if(!proposal?.pending)throw Error("The card did not accept the request.");
        $("store-progress").textContent="Compare the address and key with the card. Press the physical OK button within 60 seconds to save and restart. Then reconnect.";
    }catch(e){
        $("store-progress").textContent=e.message;
    }finally{$("store-link").disabled=!state.device||!!state.transfer;}
});
async function fingerprint(){
    const response=await fetch("/v1/publisher.pub");if(!response.ok)throw Error("Publisher key unavailable.");
    const der=Uint8Array.from(atob((await response.text()).trim()),c=>c.charCodeAt(0));
    const hash=new Uint8Array(await crypto.subtle.digest("SHA-256",der));
    return Array.from(hash.slice(0,8),x=>x.toString(16).padStart(2,"0")).join("");
}
async function details(id){
    const info=await api("/api/apps/"+id);state.selected=info;
    const body=$("detail-body"),actions=$("actions");body.replaceChildren();actions.replaceChildren();$("targets").replaceChildren();
    $("detail-title").textContent=info.name;
    body.append(icon(info),node("p",info.description),node("p",info.developer+" · Version "+info.version+" · "+info.downloads+" downloads"),
        node("p",(info.package_type==="fpm"?"FPM · "+info.language+" · "+info.permissions+" · ":"ZIP ")+bytes(info.zip_bytes)+" · Installed "+bytes(info.installed_bytes)+" · Requires ESP32-S3, Freslest OS "+info.min_os+"+"),
        node("p","Updated "+new Date(info.updated*1000).toLocaleDateString()));
    if(info.release_notes)body.append(node("p",info.release_notes));
    const shots=node("div",undefined,"shots");for(let i=0;i<info.screenshots;i++){const img=node("img");img.alt=info.name+" screenshot "+(i+1);img.src="/api/apps/"+info.id+"/"+info.version+"/media/screen-"+i;shots.append(img);}body.append(shots);
    const vm=info.package_type==="fpm";
    const link=node("a",vm?"Download .fpm":"Download ZIP","button");
    link.href=vm?"/v1/packages/"+info.id+"/"+info.version+"/asset":"/api/apps/"+info.id+"/"+info.version+"/zip";
    if(vm){link.download=info.id+".fpm";link.title="SHA-256 "+info.asset_sha256;}
    actions.append(link);
    const setup=button(installedVersion(id)&&installedVersion(id)<info.version?"Update on device":"Install on device",async()=>{
        try{if(!state.device)await connect();await chooseTarget(info);}
        catch(e){$("targets").textContent=e.message;}
    });setup.className="accent";setup.disabled=!!state.transfer;actions.append(setup);
    if(!$("details").open)$("details").showModal();
}
async function chooseTarget(info){
    if(!state.device)throw Error("Connect a device first.");
    if(!state.device.key || state.device.key!==await fingerprint())throw Error("Open Device manager and select Link store on Freslest OS 1.5.4 or later.");
    state.device=await board.command("HELLO");
    const p=await queryDevice("PLAN "+[info.size,info.asset_size,info.target_mask,info.min_os].join(" "));
    const box=$("targets");box.replaceChildren(node("h3","Select installation location"));
    state.device.volumes.forEach(([mounted,,free],i)=>{
        if(!mounted&&i===2)return;
        const label=node("label",undefined,"target"),radio=node("input");
        radio.type="radio";radio.name="volume";radio.value=i;radio.checked=i===p.preferred;radio.disabled=!(p.enabled&(1<<i));
        label.append(radio,document.createTextNode(volumes[i]+" · "+(mounted?bytes(free)+" free":"Unavailable")+
            (!(p.enabled&(1<<i))&&mounted?" · needs "+bytes(p.required[i])+" and a compatible target":"")));box.append(label);
    });
    if(p.preferred<0){box.append(node("p","No compatible storage has enough space."));return;}
    if(p.preferred===1)box.append(node("p","SD Card selected automatically."));
    const go=button("Install",()=>install(info,Number(box.querySelector("input:checked").value)));go.className="accent";box.append(go);
}
async function install(info,target){
    if(state.transfer)return;
    $("details").close();$("transfer").hidden=false;$("cancel").hidden=false;$("progress").value=0;$("speed").textContent="";
    $("transfer-status").textContent="Transferring "+info.name+" to "+volumes[target]+".";
    const controller=new AbortController();state.transfer=controller;$("connect").disabled=true;
    let success=false;
    try{
        await board.install(info,target,(n,total,bps)=>{
            $("progress").value=100*n/total;$("speed").textContent=bytes(n)+" of "+bytes(total)+" · "+bytes(bps)+"/s";
        },controller.signal);
        success=true;$("transfer-status").textContent=info.name+" installed on "+volumes[target]+".";
    }catch(e){$("transfer-status").textContent=controller.signal.aborted?"Transfer cancelled.":e.message;}
    finally{state.transfer=null;$("cancel").hidden=true;$("connect").disabled=false;if(state.device && !board.lost)await refresh();}
    if(success && state.route==="updates")await catalog();
}
async function publisherProfile(){
    const p=await api("/api/account");
    $("publisher-login").hidden=p.signed_in;
    $("publisher-tools").hidden=$("publisher-profile").hidden=!p.signed_in;
    $("publisher-admin").hidden=p.role!=="owner";
    if(!p.signed_in){$("account-status").textContent="Sign in to publish an application or update an existing release.";return;}
    $("account-name").textContent="@"+p.username;
    $("publisher-id").value=p.publisher_id;
    const next=p.next_publication*1000;
    $("account-status").textContent=p.role==="owner"?"Project owner · Unlimited app publications":
        p.role==="privileged"?"Publisher · Unlimited app publications":
        "Publisher · One new app or version every seven days. "+(next>Date.now()?"Next publication: "+new Date(next).toLocaleString():"You can publish now.");
}
const signin=$("signin");
let register=false;
function loginMode(create){
    register=create;
    $("signin-title").textContent=create?"Create a Fres3Party account":"Sign in to Fres3Party";
    $("login-submit").textContent=create?"Create account":"Sign in";
    $("login-switch").textContent=create?"Sign in instead":"Create account";
    $("password-tip").hidden=!create;
    $("login-status").hidden=true;
    const password=signin.elements.password;
    password.value="";password.minLength=create?12:1;
    password.autocomplete=create?"new-password":"current-password";
}
$("login-switch").onclick=()=>loginMode(!register);
signin.onsubmit=async e=>{
    e.preventDefault();
    $("login-submit").disabled=$("login-switch").disabled=true;
    try{
        const body=JSON.stringify({username:signin.elements.username.value,password:signin.elements.password.value});
        await api(register?"/api/register":"/api/login",{method:"POST",headers:{"Content-Type":"application/json"},body});
        signin.reset();loginMode(false);message("");await publisherProfile();
    }catch(error){
        $("login-status").hidden=false;
        $("login-status").textContent=error.message;
    }finally{$("login-submit").disabled=$("login-switch").disabled=false;}
};
$("signout").onclick=guard(async()=>{
    await api("/api/logout",{method:"POST",headers:{"Content-Type":"application/json"},body:"{}"});
    form.reset();metadata.disabled=true;previewSeq++;$("publish-btn").disabled=true;
    $("receipt").replaceChildren();$("publisher-id").value="";$("account-name").textContent="";
    $("withdraw").reset();$("privilege-form").reset();message("");loginMode(false);await publisherProfile();
});
$("privilege-form").onsubmit=guard(async e=>{
    e.preventDefault();
    const id=e.target.elements.publisher.value.trim(),unlimited=e.submitter.value==="yes";
    await api("/api/publisher-privileges",{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify({id,unlimited})});
    message(unlimited?"Unlimited publishing granted.":"Weekly publication limit restored.");
});
const form=$("publish-form"),metadata=$("metadata");let previewSeq=0;
form.ondragover=e=>e.preventDefault();
form.ondrop=e=>{
    e.preventDefault();
    if(e.dataTransfer.files.length!==1){message("Drop one package.",true);return;}
    form.elements.package.files=e.dataTransfer.files;
    form.elements.package.dispatchEvent(new Event("change"));
};
form.elements.package.onchange=guard(async()=>{
    const seq=++previewSeq;metadata.disabled=true;$("publish-btn").disabled=true;$("receipt").replaceChildren();
    const file=form.elements.package.files[0];if(!file)return;
    if(file.size>32*1024*1024)throw Error("The maximum ZIP size is 32 MiB.");
    const data=new FormData();data.set("package",file);
    const info=await api("/api/preview",{method:"POST",body:data});if(seq!==previewSeq)return;
    for(const k of ["name","developer","version","description","min_os","release_notes","category"])form.elements[k].value=info[k];
    const vm=info.package_type==="fpm";
    for(const key of ["name","developer","description","version","category","min_os","icon","screens"]){
        const field=form.elements[key];
        if(field)field.disabled=vm;
    }
    metadata.disabled=false;$("publish-btn").disabled=false;
    message(vm?"FPM1 verified · "+info.language+" · "+info.permissions+" · Edit metadata in fpm.json and rebuild.":"Package validated.");
});
form.onsubmit=guard(async e=>{
    e.preventDefault();$("publish-btn").disabled=true;
    try{
        const data=new FormData(form),owner=data.get("owner");data.delete("owner");
        const r=await api("/api/publish",{method:"POST",headers:owner?{Authorization:"Bearer "+owner}:{},body:data});
        const receipt=$("receipt");receipt.replaceChildren(node("p",r.id+" version "+r.version+" published."));
        form.reset();metadata.disabled=true;message("");await publisherProfile();
    }finally{$("publish-btn").disabled=metadata.disabled;}
});
$("withdraw").onsubmit=guard(async e=>{
    e.preventDefault();const data=new FormData(e.target);if(!confirm("Withdraw "+data.get("id")+" from the catalog?"))return;
    await api("/api/apps/"+encodeURIComponent(data.get("id")),{method:"DELETE",headers:{Authorization:"Bearer "+data.get("token")}});
    e.target.reset();message("Application withdrawn.");
});
$("search-form").onsubmit=guard(async e=>{e.preventDefault();state.query=$("search").value;state.page=0;await catalog();});
$("prev").onclick=guard(async()=>{if(state.page)state.page--;await catalog();});
$("next").onclick=guard(async()=>{state.page++;await catalog();});$("connect").onclick=guard(connect);$("close").onclick=()=>$("details").close();
$("refresh-device").onclick=guard(refresh);$("cancel").onclick=()=>state.transfer?.abort();
window.addEventListener("hashchange",guard(route));guard(route)();
