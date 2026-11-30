const encoder = new TextEncoder();
const hex = bytes => Array.from(bytes, n => n.toString(16).padStart(2, "0")).join("");
export function crc32(bytes) {
    let crc = 0xffffffff;
    for (const n of bytes) {
        crc ^= n;
        for (let i = 0; i < 8; i++) crc = (crc >>> 1) ^ (crc & 1 ? 0xedb88320 : 0);
    }
    return ((~crc) >>> 0).toString(16).padStart(8, "0");
}
export class Device {
    constructor(onLoss) { this.onLoss = onLoss; this.queue = Promise.resolve(); }
    async open() {
        if (!window.isSecureContext || !navigator.serial) throw Error("Web Serial requires a supported browser and HTTPS. You can also install over Wi-Fi in Fres3Party on the device.");
        this.port = await navigator.serial.requestPort({filters:[{usbVendorId:0x303a}]});
        try {
            await this.port.open({baudRate:115200, bufferSize:4096});
            await this.port.setSignals({dataTerminalReady:true});
            this.reader = this.port.readable.getReader();
            this.writer = this.port.writable.getWriter();
            this.readLoop = this.listen();
            const info = await this.command("HELLO");
            if (info.protocol !== 1 || info.model !== "ESP32-S3") throw Error("The selected device does not support F3DP 1.");
            return info;
        } catch (e) { await this.close(); throw e; }
    }
    async listen() {
        const decoder = new TextDecoder();
        let buffer = "";
        try {
            while (this.reader) {
                const {value,done} = await this.reader.read();
                if (done) break;
                buffer += decoder.decode(value, {stream:true});
                let at;
                while ((at=buffer.indexOf("\n")) >= 0) {
                    const line = buffer.slice(0,at).trimEnd();
                    buffer = buffer.slice(at+1);
                    if (!line.startsWith("F3 ") || !this.pending) continue;
                    const {resolve,reject} = this.pending;
                    this.pending = null;
                    if (line.startsWith("F3 OK ")) {
                        try {resolve(JSON.parse(line.slice(6)));} catch {reject(Error("Invalid device reply."));}
                    } else reject(Error(line.slice(7) || "Device rejected the request."));
                }
                if (buffer.length > 1024) throw Error("Device frame too large.");
            }
        } catch (e) { this.pending?.reject(e); }
        finally {
            this.pending?.reject(Error("Device disconnected.")); this.pending = null;
            if (!this.closing) { this.lost=true; this.onLoss(); }
        }
    }
    command(line, timeout=6500) {
        const send = async () => {
            if (!this.writer || this.lost) throw Error("Connect a device first.");
            let timer;
            const reply = new Promise((resolve,reject) => {
                this.pending = {resolve,reject};
                timer = setTimeout(() => {this.pending=null;this.lost=true;reject(Error("Device timed out. Reconnect in USB transfer mode."));this.onLoss();}, timeout);
            });
            reply.catch(() => {});
            try {
                await this.writer.write(encoder.encode("F3 "+line+"\n"));
                return await reply;
            } catch (error) {this.pending?.reject(error);throw error;} finally {clearTimeout(timer);this.pending=null;}
        };
        const result = this.queue.then(send);
        this.queue = result.catch(() => {});
        return result;
    }
    async close() {
        this.closing=true;
        try {await this.reader?.cancel();await this.readLoop;} catch {}
        this.reader?.releaseLock();this.writer?.releaseLock();
        try {await this.port?.close();} catch {}
        this.reader=this.writer=this.port=null;this.closing=false;this.lost=false;
    }
    async inventory() {
        const items=[];
        for (let offset=0;;offset++) {
            const row=await this.command("LIST "+offset);
            if (!row) return items;
            items.push(row);
        }
    }
    async install(info,target,onProgress,signal) {
        const base="/v1/packages/"+encodeURIComponent(info.id)+"/"+info.version;
        const bytes=info.size+info.asset_size;
        const clock=performance.now();
        let offset=0;
        const part=async path=>{
            const res=await fetch(path,{signal});
            if(!res.ok || !res.body)throw Error("Package download failed.");
            const reader=res.body.getReader();
            try {
                for(;;){
                    const {value,done}=await reader.read();if(done)break;
                    for(let start=0;start<value.length;start+=192){
                        signal.throwIfAborted();
                        const block=value.subarray(start,start+192);
                        const ack=await this.command("DATA "+offset+" "+crc32(block)+" "+hex(block));
                        if(ack!==offset+block.length)throw Error("Device acknowledged a different offset.");
                        offset=ack;onProgress(offset,bytes,offset*1000/Math.max(1,performance.now()-clock));
                    }
                }
            } finally {await reader.cancel().catch(()=>{});reader.releaseLock();}
        };
        await this.command("BEGIN "+[target,info.size,info.asset_size,info.id,info.version,info.sha256].join(" "));
        try {
            await part(base);
            if(info.asset_size)await part(base+"/asset");
            signal.throwIfAborted();
            if(offset!==bytes)throw Error("Package length changed during transfer.");
            await this.command("COMMIT",15000);
        } catch(e) {await this.command("ABORT").catch(()=>{});throw e;}
    }
}
