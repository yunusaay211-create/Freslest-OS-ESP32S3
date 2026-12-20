const MiB=1048576, maxZip=32*MiB, maxExpanded=40*MiB;
const encoder=new TextEncoder(), decoder=new TextDecoder("utf-8",{fatal:true});
function fail(status,message){throw Object.assign(new Error(message),{status});}
function check(value,message){if(!value)fail(400,message);}
const crcTable=Array.from({length:256},(_,n)=>{
    for(let i=0;i<8;i++)n=(n>>>1)^((n&1)?0xedb88320:0);
    return n>>>0;
});
function checksum(data){
    let crc=0xffffffff;
    for(const n of data)crc=crcTable[(crc^n)&255]^(crc>>>8);
    return (~crc)>>>0;
}
function pathName(path){
    check(typeof path==="string" && path.length && encoder.encode(path).length<=200 &&
        !/[\\:\x00-\x1f\x7f]/.test(path) && path.split("/").every(v=>v && v!=="." && v!==".."),"Invalid ZIP member name.");
    return path;
}
const viewOf=data=>new DataView(data.buffer,data.byteOffset,data.byteLength);
function openZip(data){
    check(data.length>=22 && data.length<=maxZip,"Upload a ZIP of up to 32 MiB.");
    const view=viewOf(data), u16=i=>view.getUint16(i,true),u32=i=>view.getUint32(i,true);
    let end=data.length-22;
    while(end>=Math.max(0,data.length-65557) && !(u32(end)===0x06054b50 && end+22+u16(end+20)===data.length))end--;
    check(end>=Math.max(0,data.length-65557),"Invalid ZIP directory.");
    let at=u32(end+16);
    const directory=at, count=u16(end+10);
    check(!u16(end+4)&&!u16(end+6)&&count===u16(end+8)&&count>0&&count<=32&&at+u32(end+12)===end,"Invalid ZIP directory or entry count.");
    const seen=new Set(), members=new Map(), spans=[];
    let total=0;
    for(let i=0;i<count;i++){
        check(at+46<=end && u32(at)===0x02014b50,"Invalid ZIP entry.");
        const flags=u16(at+8),method=u16(at+10),crc=u32(at+16),compressed=u32(at+20),size=u32(at+24);
        const nameBytes=u16(at+28),local=u32(at+42),mode=u32(at+38)>>>28;
        const next=at+46+nameBytes+u16(at+30)+u16(at+32);
        check(next<=end && local+30<=directory && u32(local)===0x04034b50,"Invalid ZIP offsets.");
        const name=decoder.decode(data.subarray(at+46,at+46+nameBytes)), dir=name.endsWith("/");
        const normalized=pathName(dir?name.slice(0,-1):name).toLowerCase();
        check(!seen.has(normalized),"Duplicate ZIP member.");seen.add(normalized);
        check(!(flags & ~0x80e) && [0,8].includes(method) && [0,4,8].includes(mode) && !u16(at+34),"Unsupported ZIP entry.");
        check(u16(local+6)===flags && u16(local+8)===method && u16(local+26)===nameBytes &&
            decoder.decode(data.subarray(local+30,local+30+nameBytes))===name,"Inconsistent ZIP headers.");
        const start=local+30+nameBytes+u16(local+28);
        check(start+compressed<=directory && (method!==0 || size===compressed) && (!dir||!size),"Invalid ZIP member length.");
        spans.push([local,start+compressed]);
        total+=size;check(total<=maxExpanded,"Expanded package exceeds 40 MiB.");
        members.set(name,{name,method,crc,size,packed:data.subarray(start,start+compressed),dir});
        at=next;
    }
    spans.sort((a,b)=>a[0]-b[0]);
    check(at===end && spans.every(([start],i)=>!i||start>=spans[i-1][1]),"Overlapping ZIP entries.");
    return members;
}
async function expand(entry){
    let data=entry.packed;
    if(entry.method===8){
        // Gzip framing lets the runtime verify the trailer and support raw ZIP deflate.
        const trailer=new Uint8Array(8), view=viewOf(trailer);
        view.setUint32(0,entry.crc,true);view.setUint32(4,entry.size,true);
        const gzip=new Blob([new Uint8Array([31,139,8,0,0,0,0,0,0,255]),data,trailer]);
        const reader=gzip.stream().pipeThrough(new DecompressionStream("gzip")).getReader();
        data=new Uint8Array(entry.size);
        let used=0;
        try {
            for(;;){
                const {value,done}=await reader.read();
                if(done)break;
                check(used+value.length<=entry.size,"ZIP expanded beyond declared size.");
                data.set(value,used);used+=value.length;
            }
            check(used===entry.size,"Invalid expanded member length.");
        } finally {await reader.cancel().catch(()=>{});}
    }
    check(checksum(data)===entry.crc,"Invalid ZIP checksum.");
    return data;
}
function stored(name,data){return {name,method:0,crc:checksum(data),size:data.length,packed:data};}
function writeZip(members){
    const files=[],directory=[];
    let offset=0,centralSize=0;
    for(const e of members.values()){
        const name=encoder.encode(e.name), local=new Uint8Array(30+name.length),index=new Uint8Array(46+name.length);
        const l=viewOf(local),c=viewOf(index);
        l.setUint32(0,0x04034b50,true);l.setUint16(4,20,true);l.setUint16(6,2048,true);l.setUint16(8,e.method,true);
        l.setUint32(14,e.crc,true);l.setUint32(18,e.packed.length,true);l.setUint32(22,e.size,true);
        l.setUint16(26,name.length,true);local.set(name,30);
        c.setUint32(0,0x02014b50,true);c.setUint16(4,20,true);index.set(local.subarray(4,28),6);
        c.setUint32(42,offset,true);index.set(name,46);
        files.push(local,e.packed);directory.push(index);offset+=local.length+e.packed.length;centralSize+=index.length;
    }
    const end=new Uint8Array(22),v=viewOf(end);
    v.setUint32(0,0x06054b50,true);v.setUint16(8,members.size,true);v.setUint16(10,members.size,true);
    v.setUint32(12,centralSize,true);v.setUint32(16,offset,true);
    return new Blob([...files,...directory,end]);
}

