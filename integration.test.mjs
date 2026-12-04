// SPDX-License-Identifier: 0BSD
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import {spawnSync} from 'node:child_process';
import {read,write} from './nqsv.mjs';
import {buildIndex,seek,readBlock,parallelRead} from './index.mjs';
const dir=fs.mkdtempSync(path.join(os.tmpdir(),'nqsv-'));
try{
 const file=path.join(dir,'data.nqsv'),p={inherit:true,quotes:true,nulls:true,types:{id:'int'}};
 const c=['id','name','country'],rows=[[1,'José','Kenya'],[2,'José','Kenya'],[3,'王',null],[4,'王',null],[5,'','Kenya']];
 const data=[...write(c,rows,p)].join('\r\n');fs.writeFileSync(file,data);
 const idx=buildIndex(file,p,2);assert.equal(idx.blocks.length,3);
 for(let i=0;i<rows.length;i++)assert.deepEqual(seek(file,idx,i,p),rows[i]);
 assert.deepEqual(await parallelRead(file,idx,p,2),rows);
 assert.throws(()=>seek(file,idx,0,{...p,quotes:false}),/profile/);
 const tampered=structuredClone(idx);tampered.blocks[1].previous[0]=99;assert.throws(()=>seek(file,tampered,2,p),/integrity/);
 const bytes=fs.readFileSync(file);bytes[idx.blocks[1].offset]=0x39;fs.writeFileSync(file,bytes);
 assert.throws(()=>seek(file,idx,2,p),/Stale/);assert.throws(()=>readBlock(file,idx,1,p,{recover:true}),/Corrupted/);
 assert.deepEqual(readBlock(file,idx,2,p,{recover:true}),[rows[4]]);
 const csv=path.join(dir,'data.csv'),out=path.join(dir,'converted.nqsv'),back=path.join(dir,'back.csv'),cfg=path.join(dir,'profile.json');
 fs.writeFileSync(csv,'id,name\n1,"New York"\n2,""');fs.writeFileSync(cfg,JSON.stringify({quotes:true}));
 const run=(...args)=>{const r=spawnSync(process.execPath,['cli.mjs',...args],{encoding:'utf8'});assert.equal(r.status,0,r.stderr);return r.stdout;};
 run('from-csv',csv,out,'--profile',cfg);run('to-csv',out,back,'--profile',cfg);assert.deepEqual([...read(fs.readFileSync(out,'utf8'),{quotes:true})],[['id','name'],['1','New York'],['2','']]);
 assert.equal(fs.readFileSync(back,'utf8'),'id,name\n1,New York\n2,""');
 run('index',out,'--profile',cfg,'--every','1');assert.equal(run('seek',out,'1','--profile',cfg).trim(),'["2",""]');
 const bad=spawnSync(process.execPath,['cli.mjs','from-csv',csv,out],{encoding:'utf8'});assert.notEqual(bad.status,0);assert.match(fs.readFileSync(out,'utf8'),/New York/);
 console.log('Checkpoint, parallel, corruption, UTF-8 and CLI integration assertions passed');
}finally{fs.rmSync(dir,{recursive:true,force:true});}
