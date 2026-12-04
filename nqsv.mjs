// SPDX-License-Identifier: 0BSD
function profile(input={}) {
 const p={separator:" ",records:"LF",header:true,columns:null,inherit:false,bool01:false,quotes:false,nulls:false,types:{},...input};
 for(const k of Object.keys(input)) if(!["separator","records","header","columns","inherit","bool01","quotes","nulls","types"].includes(k)) throw Error("Unknown option "+k);
 for(const k of ["header","inherit","bool01","quotes","nulls"]) if(typeof p[k]!=="boolean") throw Error("Invalid flag "+k);
 if(p.separator==="space")p.separator=" ";if(p.separator==="tab")p.separator="\t";
 if(typeof p.separator!=="string"||[...p.separator].length!==1||/[\r\n"]/.test(p.separator))throw Error("Invalid separator");
 if(p.records==="LF")p.records="\n";if(p.records==="CRLF")p.records="\r\n";
 if(typeof p.records!=="string"||!p.records||(p.records!=="\r\n"&&[...p.records].length!==1)||p.records===p.separator||p.records==='"'||p.records==="\r")throw Error("Invalid record separator");
 if(p.columns!==null)p.columns=columns(p.columns);
 if(!p.header&&!p.columns)throw Error("Headerless data needs columns");
 if(!p.types||typeof p.types!=="object"||Array.isArray(p.types)||Object.values(p.types).some(t=>!["string","int","bool","float"].includes(t)))throw Error("Invalid types");
 return p;
}

function columns(a){if(!Array.isArray(a)||!a.length||a.some(x=>typeof x!=="string"||!x.length)||new Set(a).size!==a.length)throw Error("Invalid columns");return [...a];}

function checkSchema(c,p){for(const k of Object.keys(p.types))if(!c.includes(k))throw Error("Unknown typed column "+k);if(p.columns&&(c.length!==p.columns.length||c.some((v,i)=>v!==p.columns[i])))throw Error("Schema mismatch");}

function *records(chunks,p){
 let buf="";const sep=p.records==="\r\n"?"\n":p.records;
 for(const chunk of typeof chunks==="string"?[chunks]:chunks){if(typeof chunk!=="string")throw Error("Expected text");buf+=chunk;let pos=0,at;while((at=buf.indexOf(sep,pos))!==-1){let raw=buf.slice(pos,at);if(p.records==="\r\n"&&!raw.endsWith("\r"))throw Error("Expected CRLF");if(sep==="\n"&&raw.endsWith("\r"))raw=raw.slice(0,-1);yield raw;pos=at+sep.length;}buf=buf.slice(pos);}
 if(buf)yield buf;
}

function tokens(raw,p){
 if(!raw||/[\r\n]/.test(raw))throw Error("Blank or invalid record");const sep=p.separator,space=sep===" ",a=[];let i=0;
 if(space)while(raw.startsWith(sep,i))i+=sep.length;
 while(i<raw.length){let v="",q=false;
 if(p.quotes&&raw[i]==='"'){q=true;i++;let closed=false;while(i<raw.length){if(raw[i]==='"'){if(raw[i+1]==='"'){v+='"';i+=2;}else{i++;closed=true;break;}}else v+=raw[i++];}if(!closed||(i<raw.length&&!raw.startsWith(sep,i)))throw Error("Malformed quote");}
 else{const end=raw.indexOf(sep,i);v=raw.slice(i,end<0?raw.length:end);i=end<0?raw.length:end;if(p.quotes&&v.includes('"'))throw Error("Unexpected quote");if(!v)throw Error("Empty field must be quoted");}
 a.push([v,q]);if(i<raw.length){i+=sep.length;if(space)while(raw.startsWith(sep,i))i+=sep.length;else if(i===raw.length)throw Error("Empty trailing field");}}
 if(!a.length)throw Error("Blank record");return a;
}

function columnType(p,k){return Object.hasOwn(p.types,k)?p.types[k]:"string";}

function decodeCell([v,q],type,p){if(q)return v;if(p.nulls&&v==="null")return null;if(type==="string")return v;if(type==="bool"){if(v===(p.bool01?"1":"true"))return true;if(v===(p.bool01?"0":"false"))return false;}if(type==="int"&&/^[+-]?\d+$/.test(v)&&Number.isSafeInteger(Number(v)))return Number(v);if(type==="float"&&/^[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:e[+-]?\d+)?$/i.test(v)&&Number.isFinite(Number(v)))return Number(v);throw Error("Invalid "+type+" value: "+v);}

function decodeRow(raw,c,p,prev){const a=tokens(raw,p);if(a.length>c.length||(a.length<c.length&&(!p.inherit||!prev)))throw Error("Incorrect field count");const row=a.map((v,i)=>decodeCell(v,columnType(p,c[i]),p));if(row.length<c.length)row.push(...prev.slice(row.length));return row;}

function *read(chunks,input={}){const p=profile(input);let c=p.columns,prev=null,started=false;if(!p.header){checkSchema(c,p);yield [...c];started=true;}for(const raw of records(chunks,p)){if(!started){c=columns(tokens(raw,p).map(x=>x[0]));checkSchema(c,p);yield [...c];started=true;continue;}prev=decodeRow(raw,c,p,prev);yield [...prev];}if(!started)throw Error("Missing header");}

function encodeCell(v,type,p,header=false){
 let s,force=false;if(header)s=v;else if(v===null){if(!p.nulls)throw Error("Null disabled");return "null";}else if(typeof v==="string"){s=v;force=type!=="string"||(p.nulls&&v==="null");}else if(type==="bool"&&typeof v==="boolean")s=p.bool01?(v?"1":"0"):String(v);else if(typeof v==="number"&&((type==="int"&&Number.isSafeInteger(v))||(type==="float"&&Number.isFinite(v))))s=Object.is(v,-0)?"-0":String(v);else throw Error("Value does not match column type");
 if(/[\r\n]/.test(s)||s.includes(p.records))throw Error("Embedded record boundary");
 if(!s||s.includes(p.separator)||force||(p.quotes&&s.includes('"'))){if(!p.quotes||(!header&&typeof v!=="string"))throw Error("Value requires unsupported quoting");return '"'+s.replaceAll('"','""')+'"';}return s;
}

function *write(c,rows,input={},checkpointEvery=0){const p=profile(input);c=columns(c);checkSchema(c,p);if(!Number.isSafeInteger(checkpointEvery)||checkpointEvery<0)throw Error("Invalid checkpoint interval");if(p.header)yield c.map(v=>encodeCell(v,"string",p,true)).join(p.separator);let prev=null,n=0;for(const row of rows){if(!Array.isArray(row)||row.length!==c.length)throw Error("Incorrect field count");const cells=row.map((v,i)=>encodeCell(v,columnType(p,c[i]),p));let end=c.length;if(p.inherit&&prev&&(!checkpointEvery||n%checkpointEvery!==0))while(end>1&&Object.is(row[end-1],prev[end-1]))end--;yield cells.slice(0,end).join(p.separator);prev=[...row];n++;}}

function *parseDelimited(chunks,sep=","){if(sep!==","&&sep!=="\t")throw Error("Expected CSV or TSV");let row=[],v="",state=0,skipLF=false,dirty=false;for(const chunk of typeof chunks==="string"?[chunks]:chunks)for(const ch of chunk){if(skipLF){skipLF=false;if(ch==="\n")continue;}if(state===1){if(ch==='"')state=2;else v+=ch;dirty=true;continue;}if(state===2&&ch==='"'){v+='"';state=1;continue;}if(ch===sep){row.push(v);v="";state=0;dirty=true;continue;}if(ch==="\n"||ch==="\r"){row.push(v);yield row;row=[];v="";state=0;dirty=false;skipLF=ch==="\r";continue;}if(state===2)throw Error("Malformed quote");if(ch==='"'){if(v)throw Error("Unexpected quote");state=1;}else v+=ch;dirty=true;}if(state===1)throw Error("Unclosed quote");if(dirty||row.length){row.push(v);yield row;}}

function *writeDelimited(rows,sep=","){if(sep!==","&&sep!=="\t")throw Error("Expected CSV or TSV");for(const row of rows)yield row.map(v=>{if(typeof v!=="string")throw Error("Expected string");return !v||v.includes(sep)||/["\r\n]/.test(v)?'"'+v.replaceAll('"','""')+'"':v;}).join(sep);}

function *fromDelimited(chunks,sep,input={}){const p=profile(input),it=parseDelimited(chunks,sep),c=p.header?it.next().value:p.columns;if(!c)throw Error("Missing header");function *rows(){for(const row of it){if(row.length!==c.length)throw Error("Incorrect field count");yield row.map((v,i)=>decodeCell([v,false],columnType(p,c[i]),{...p,bool01:false,nulls:false}));}}yield* write(c,rows(),p);}

function *toDelimited(chunks,sep,input={}){const p=profile(input),it=read(chunks,p),c=it.next().value;function *rows(){if(p.header)yield c;for(const row of it)yield row.map((v,i)=>{if(v===null)throw Error("CSV/TSV cannot represent null losslessly");const t=columnType(p,c[i]);if(typeof v==="string"&&t!=="string")throw Error("CSV/TSV cannot preserve quoted typed strings");return Object.is(v,-0)?"-0":String(v);});}yield* writeDelimited(rows(),sep);}
export {profile, columns, checkSchema, records, tokens, decodeCell, decodeRow, read, write, parseDelimited, writeDelimited, fromDelimited, toDelimited};
