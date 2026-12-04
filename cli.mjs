#!/usr/bin/env node
// SPDX-License-Identifier: 0BSD
import fs from 'node:fs';
import {randomUUID} from 'node:crypto';
import {profile,read,fromDelimited,toDelimited} from './nqsv.mjs';
import {buildIndex,seek,parallelRead} from './index.mjs';
function *chunks(path){
 const fd=fs.openSync(path,'r'),buf=Buffer.alloc(65536),decoder=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true});
 try{let n;while((n=fs.readSync(fd,buf,0,buf.length,null)))yield decoder.decode(buf.subarray(0,n),{stream:true});yield decoder.decode();}finally{fs.closeSync(fd);}
}
function save(path,rows,separator){
 const tmp=path+'.'+randomUUID()+'.tmp';let fd;
 try{fd=fs.openSync(tmp,'wx');let first=true;for(const row of rows){const b=Buffer.from((first?'':separator)+row);let n=0;while(n<b.length)n+=fs.writeSync(fd,b,n,b.length-n);first=false;}fs.closeSync(fd);fd=undefined;fs.renameSync(tmp,path);}
 catch(e){if(fd!==undefined)fs.closeSync(fd);try{fs.unlinkSync(tmp);}catch{}throw e;}
}
const help='nqsv from-csv|from-tsv|to-csv|to-tsv INPUT OUTPUT [--profile profile.json]\nnqsv validate INPUT [--profile profile.json]\nnqsv index INPUT [--every 4096] [--profile profile.json]\nnqsv seek INPUT ZERO_BASED_ROW [--profile profile.json]\nnqsv parallel INPUT [--workers 2] [--profile profile.json]';
try{
 const [command,...args]=process.argv.slice(2),pos=[],opts={};
 for(let i=0;i<args.length;i++){if(args[i].startsWith('--')){const k=args[i];if(!['--profile','--every','--workers'].includes(k)||i+1>=args.length||Object.hasOwn(opts,k))throw Error('Invalid option '+k);opts[k]=args[++i];}else pos.push(args[i]);}
 if(!command||command==='--help'){console.log(help);}
 else{
 const [input,output]=pos;if(!input)throw Error(help);
 const raw=opts['--profile']?JSON.parse(fs.readFileSync(opts['--profile'],'utf8')):{};
 const p=profile(raw),sep=command.endsWith('tsv')?'\t':',';
 if(['from-csv','from-tsv','to-csv','to-tsv'].includes(command)){
 if(!output||pos.length!==2)throw Error(help);
 const from=command.startsWith('from');save(output,from?fromDelimited(chunks(input),sep,p):toDelimited(chunks(input),sep,p),from?p.records:'\n');
 }else if(command==='validate'){let n=-1;for(const row of read(chunks(input),p))n++;console.log(JSON.stringify({valid:true,rows:n}));}
 else if(command==='index'){const idx=buildIndex(input,p,Number(opts['--every']??4096));save(input+'.idx',[JSON.stringify(idx)],'');console.log(JSON.stringify({rows:idx.rows,blocks:idx.blocks.length}));}
 else if(command==='seek'||command==='parallel'){const idx=JSON.parse(fs.readFileSync(input+'.idx','utf8'));if(command==='seek'){if(output===undefined)throw Error(help);console.log(JSON.stringify(seek(input,idx,Number(output),p)));}else for(const row of await parallelRead(input,idx,p,Number(opts['--workers']??2)))console.log(JSON.stringify(row));}
 else throw Error(help);
 }
}catch(e){console.error('nqsv: '+e.message);process.exitCode=1;}
