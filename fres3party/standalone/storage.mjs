import {DatabaseSync, backup} from "node:sqlite";
import {createHash, generateKeyPairSync, createPrivateKey, createPublicKey, randomUUID} from "node:crypto";
import {mkdirSync} from "node:fs";
import {join} from "node:path";

export const hash = value=>createHash("sha256").update(value).digest("hex");

// The catalog already commits changes with optimistic revisions. Each update
// below is one conditional SQLite statement, also across parallel requests.
export function openStore(directory) {
    mkdirSync(directory,{recursive:true,mode:0o700});
    const db=new DatabaseSync(join(directory,"store.sqlite"));
    db.exec(`
        PRAGMA busy_timeout=5000;
        PRAGMA journal_mode=WAL;
        PRAGMA synchronous=FULL;
        PRAGMA foreign_keys=ON;
        CREATE TABLE IF NOT EXISTS objects (
            path TEXT PRIMARY KEY, value BLOB NOT NULL, revision TEXT NOT NULL, meta TEXT NOT NULL
        ) WITHOUT ROWID;
        CREATE TABLE IF NOT EXISTS config (name TEXT PRIMARY KEY, value BLOB NOT NULL);
        CREATE TABLE IF NOT EXISTS users (
            id TEXT PRIMARY KEY, username TEXT UNIQUE NOT NULL, salt BLOB NOT NULL,
            verifier BLOB NOT NULL, owner INTEGER NOT NULL DEFAULT 0 CHECK (owner IN (0,1))
        );
        CREATE UNIQUE INDEX IF NOT EXISTS one_owner ON users(owner) WHERE owner=1;
        CREATE TABLE IF NOT EXISTS sessions (
            digest TEXT PRIMARY KEY, id TEXT REFERENCES users(id) ON DELETE CASCADE, expires INTEGER NOT NULL
        );
        CREATE INDEX IF NOT EXISTS session_expiry ON sessions(expires);
    `);
    const stored=db.prepare("SELECT value FROM config WHERE name='signing-key'");
    if(!stored.get()){
        const {privateKey}=generateKeyPairSync("ec",{namedCurve:"prime256v1"});
        db.prepare("INSERT OR IGNORE INTO config VALUES('signing-key',?)")
            .run(privateKey.export({type:"pkcs8",format:"der"}));
    }
    const signing=Buffer.from(stored.get().value);
    const publicKey=createPublicKey(createPrivateKey({key:signing,type:"pkcs8",format:"der"}))
        .export({type:"spki",format:"der"});
    const insert=db.prepare("INSERT OR IGNORE INTO objects VALUES(?,?,?,?)");
    const replace=db.prepare("UPDATE objects SET value=?,revision=?,meta=? WHERE path=? AND revision=?");
    const write=db.prepare("INSERT OR REPLACE INTO objects VALUES(?,?,?,?)");
    const get=db.prepare("SELECT value,revision,meta FROM objects WHERE path=?");
    const remove=db.prepare("DELETE FROM objects WHERE path=?");
    const listing=db.prepare(`SELECT path as key,length(value) as size,meta FROM objects
        WHERE path>? AND substr(path,1,length(?))=? ORDER BY path LIMIT ?`);
    const BUCKET={
        get(path) {
            const row=get.get(path);
            if(!row)return null;
            const buf=Buffer.from(row.value);
            return {etag:row.revision,size:buf.length,body:buf,customMetadata:JSON.parse(row.meta),
                json:()=>JSON.parse(buf.toString()),text:()=>buf.toString(),
                arrayBuffer:()=>buf.buffer.slice(buf.byteOffset,buf.byteOffset+buf.length)};
        },
        async put(path,value,{onlyIf,customMetadata={}}={}) {
            const buf=value instanceof Blob?Buffer.from(await value.arrayBuffer()):Buffer.from(value);
            const tag=randomUUID(),meta=JSON.stringify(customMetadata);
            const result=onlyIf?.etagMatches?replace.run(buf,tag,meta,path,onlyIf.etagMatches):
                (onlyIf?.etagDoesNotMatch==="*"?insert:write).run(path,buf,tag,meta);
            return result.changes?{etag:tag}:null;
        },
        delete(paths) {
            for(const key of Array.isArray(paths)?paths:[paths])remove.run(key);
        },
        list({prefix,cursor="",limit=500}) {
            const rows=listing.all(cursor,prefix,prefix,limit+1);
            const objects=rows.slice(0,limit).map(row=>({...row,customMetadata:JSON.parse(row.meta)}));
            return {objects,truncated:rows.length>limit,cursor:objects.at(-1)?.key};
        }
    };
    const env={BUCKET,F3_PUBLIC_KEY:publicKey.toString("base64"),F3_SIGNING_KEY:signing.toString("base64")};
    return {db,env,fingerprint:hash(publicKey).slice(0,16),backup:path=>backup(db,path),close:()=>db.close()};
}
