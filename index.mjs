// SPDX-License-Identifier: 0BSD
import fs from 'node:fs';
import {createHash} from 'node:crypto';
import {Worker} from 'node:worker_threads';
import {profile,columns,checkSchema,tokens,decodeRow,records} from './nqsv.mjs';
const hash=b=>createHash('sha256').update(b).digest('hex');
const stringify=v=>JSON.stringify(v,(_,x)=>Object.is(x,-0)?{$negativeZero:true}:x);
const restore=v=>v===null?null:v.map(x=>x&&typeof x==='object'&&x.$negativeZero===true?-0:x);
const decoder=()=>new TextDecoder('utf-8',{fatal:true,ignoreBOM:true});
const identity=path=>{const s=fs.statSync(path,{bigint:true});return {size:Number(s.size),mtime:String(s.mtimeNs),ctime:String(s.ctimeNs),ino:String(s.ino),dev:String(s.dev)};};
const signature=p=>JSON.stringify({...p,types:Object.fromEntries(Object.entries(p.types).sort(([a],[b])=>a<b?-1:a>b?1:0))});
function readBytes(fd,offset,length){
 const b=Buffer.alloc(length);let n=0;
 while(n<length){const k=fs.readSync(fd,b,n,length-n,offset+n);if(!k)throw Error('Unexpected end of file');n+=k;}return b;
}
function *rawRecords(fd,p){
 const sep=Buffer.from(p.records==='\r\n'?'\n':p.records);
 let pending=Buffer.alloc(0),offset=0;const chunk=Buffer.alloc(65536);
 for(;;){const n=fs.readSync(fd,chunk,0,chunk.length,null);if(!n)break;
 pending=Buffer.concat([pending,chunk.subarray(0,n)]);let start=0,end;
 while((end=pending.indexOf(sep,start))!==-1){const b=pending.subarray(start,end+sep.length);yield {offset,bytes:b};offset+=b.length;start=end+sep.length;}
 pending=pending.subarray(start);}
 if(pending.length)yield {offset,bytes:pending};
}
function rawText(bytes,p){
 const list=[...records(decoder().decode(bytes),p)];
 if(list.length!==1)throw Error('Invalid record');return list[0];
}
function seal(index){return {...index,digest:hash(stringify(index))};}
function verify(index,p,path,recover){
 const {digest,...body}=index;
 if(index.version!==1||digest!==hash(stringify(body)))throw Error('Checkpoint index integrity failure');
 if(index.profile!==signature(p))throw Error('Index profile mismatch');
 const now=identity(path);if(now.size!==index.file.size||(!recover&&JSON.stringify(now)!==JSON.stringify(index.file)))throw Error('Stale index');
}
export function buildIndex(path,input={},every=4096){
 if(!Number.isSafeInteger(every)||every<1)throw Error('Invalid checkpoint interval');
 const p=profile(input),file=identity(path),fd=fs.openSync(path,'r');
 let c=p.columns,headerLength=0,headerHash=hash(''),prev=null,row=0,block=null,hasher=null;
 const blocks=[];
 function finish(end){if(block){block.end=end;block.checksum=hasher.digest('hex');blocks.push(block);}}
 try{
 if(!p.header)checkSchema(c,p);
 for(const rec of rawRecords(fd,p)){
  const raw=rawText(rec.bytes,p);
  if(!c||(!headerLength&&p.header)){c=columns(tokens(raw,p).map(v=>v[0]));checkSchema(c,p);headerLength=rec.bytes.length;headerHash=hash(rec.bytes);continue;}
  if(row%every===0){finish(rec.offset);block={row,offset:rec.offset,previous:prev===null?null:JSON.parse(stringify(prev)),count:0};hasher=createHash('sha256');}
  hasher.update(rec.bytes);prev=decodeRow(raw,c,p,prev);row++;block.count++;
 }
 if(!c||(p.header&&!headerLength))throw Error('Missing header');finish(file.size);
 if(JSON.stringify(identity(path))!==JSON.stringify(file))throw Error('File changed during indexing');
 return seal({version:1,profile:signature(p),file,columns:c,headerLength,headerHash,every,rows:row,blocks});
 }finally{fs.closeSync(fd);}
}
export function readBlock(path,index,n,input={},options={}){
 const p=profile(input);verify(index,p,path,options.recover===true);
 const b=index.blocks[n];if(!b)throw Error('Unknown checkpoint');
 const fd=fs.openSync(path,'r');
 try{
 if(hash(readBytes(fd,0,index.headerLength))!==index.headerHash)throw Error('Header checksum mismatch');
 const bytes=readBytes(fd,b.offset,b.end-b.offset);
 if(hash(bytes)!==b.checksum)throw Error('Corrupted block '+n);
 let prev=restore(b.previous);const out=[];
 for(const raw of records(decoder().decode(bytes),p)){prev=decodeRow(raw,index.columns,p,prev);out.push([...prev]);}
 if(out.length!==b.count)throw Error('Block row count mismatch');return out;
 }finally{fs.closeSync(fd);}
}
export function seek(path,index,row,input={},options={}){
 if(!Number.isSafeInteger(row)||row<0||row>=index.rows)throw Error('Row out of range');
 const n=Math.floor(row/index.every);return readBlock(path,index,n,input,options)[row-index.blocks[n].row];
}
export async function parallelRead(path,index,input={},workers=2,options={}){
 if(!Number.isSafeInteger(workers)||workers<1)throw Error('Invalid worker count');
 verify(index,profile(input),path,options.recover===true);
 const groups=Array.from({length:Math.min(workers,index.blocks.length)},()=>[]);
 for(let i=0;i<index.blocks.length;i++)groups[i%groups.length].push(i);
 const results=await Promise.all(groups.map(ids=>new Promise((resolve,reject)=>{
 const w=new Worker(new URL('./worker.mjs',import.meta.url),{workerData:{path,index,input,ids,options}});
 w.once('message',resolve);w.once('error',reject);w.once('exit',code=>{if(code!==0)reject(Error('Worker exited '+code));});
 })));
 return results.flat().sort((a,b)=>a[0]-b[0]).flatMap(x=>x[1]);
}
