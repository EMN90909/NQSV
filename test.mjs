// SPDX-License-Identifier: 0BSD
import {read,write,parseDelimited,fromDelimited,toDelimited} from './nqsv.mjs';
function selfTest(){
 let count=0;const eq=(a,b)=>{if(JSON.stringify(a)!==JSON.stringify(b))throw Error(JSON.stringify({a,b}));count++;};const fails=f=>{let bad=false;try{f();}catch{bad=true;}if(!bad)throw Error("Expected rejection");count++;};
 const p={inherit:true,bool01:true,types:{id:"int",active:"bool"}},c=["id","name","active","country"],r=[[1,"James",true,"Kenya"],[2,"John",true,"Kenya"],[3,"Mary",false,"Kenya"],[4,"Jane",true,"Kenya"]],sample="id name active country\n1 James 1 Kenya\n2 John 1\n3 Mary 0\n4 Jane 1",compact=sample.replace("2 John 1","2 John");
 eq([...write(c,r,p)].join("\n"),compact);eq([...read(sample,p)],[c,...r]);eq([...read(compact,p)],[c,...r]);eq(sample.length,65);eq(compact.length,63);
 eq([...read(["a b\r","\n1 ","2\r","\n"])],[["a","b"],["1","2"]]);eq([...read("a   b\nx  y")],[["a","b"],["x","y"]]);
 eq([...read('a b\n"New York" ""\n"say ""hi""" null\n"null" ',{quotes:true,nulls:true,inherit:true})].slice(1),[["New York",""],['say "hi"',null],["null",null]]);
 eq([...read("1|2;3|4",{separator:"|",records:";",header:false,columns:["a","b"]})],[["a","b"],["1","2"],["3","4"]]);
 const qr={quotes:true,nulls:true,inherit:true,types:{a:"bool"}},qrows=[[true,""],["true",null],["true",null],[false,"null"]];eq([...read([...write(["a","b"],qrows,qr)].join("\n"),qr)],[["a","b"],...qrows]);
 for(const x of ["a b\n1","a b\n1 2 3","a b\n\n1 2","a a\n1 2"])fails(()=>[...read(x)]);
 fails(()=>[...read('a\n"x',{quotes:true})]);fails(()=>[...read("a\nmaybe",{types:{a:"bool"}})]);fails(()=>[...read("a b\n1",{inherit:true})]);fails(()=>[...write(["a"],[["x y"]])]);fails(()=>[...write(["a"],[["x\ny"]],{quotes:true})]);fails(()=>[...read("a,b\nx,",{separator:","})]);
 for(const sep of [",","\t"]){const input="id"+sep+"name"+sep+"note\n1"+sep+'"New York"'+sep+'""\n2'+sep+'"a""b"'+sep+"Kenya";const nq=[...fromDelimited(input,sep,{quotes:true})].join("\n");eq([...parseDelimited([...toDelimited(nq,sep,{quotes:true})].join("\n"),sep)],[...parseDelimited(input,sep)]);}
 eq([...fromDelimited("id,name,active,country\n1,James,true,Kenya\n2,John,true,Kenya\n3,Mary,false,Kenya\n4,Jane,true,Kenya",",",p)].join("\n"),compact);
 eq([...write(["a","b"],[["x","y"],["x","y"],["x","y"]],{inherit:true},2)],["a b","x y","x","x y"]);fails(()=>[...toDelimited("a\nnull",",",{nulls:true})]);eq([...parseDelimited(['a,b\r','\n"x','\ny",z'])],[["a","b"],["x\ny","z"]]);return count;
}
console.log(selfTest()+' core assertions passed');
