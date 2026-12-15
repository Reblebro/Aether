'use strict';
const assert=require('node:assert/strict');
const fs=require('node:fs');
const vm=require('node:vm');
function scriptMacro(path, name, pieces = {}) {
  const lines=fs.readFileSync(path,'utf8').split('\n');
  const first=lines.findIndex(x=>x.startsWith('#define '+name+' '));
  if(first===-1)throw Error(name);
  let parts=[];
  for(let i=first;i<lines.length;i++){
    const line=(i===first ? lines[i].slice(('#define '+name+' ').length) : lines[i]).trim();
    const continued=line.endsWith('\\');
    const token=(continued?line.slice(0,-1):line).trim();
    if(token)parts.push(Object.hasOwn(pieces,token)?pieces[token]:JSON.parse(token));
    if(!continued)break;
  }
  return parts.join('');
}
const banner=scriptMacro('fleet_status.h','FLEET_LIMIT_BANNER');

const url='https://chatgpt.com/c/01234567-89ab-4cde-8f01-234567890abc';
const source=scriptMacro('fleet_reload.h','FLEET_RELOAD_SCRIPT',{FLEET_LIMIT_BANNER:banner})
   .replace('%s',Buffer.from(url).toString('base64')).replace('%lld','100000');
function test(options={}){
 let reloads=0;
 const location={origin:options.origin||'https://chatgpt.com',href:options.url||url,reload(){reloads++;}};
 const notice={textContent:'A temporary limit is preventing this chat from loading. Try again later.',
   closest:()=>null,matches:()=>true};
 const composer={querySelector(sel){return sel.includes('attachment')?(options.attachment?{}:null):(options.noControls?null:{});},
    querySelectorAll(){return options.file?[{files:[1]}]:[];}};
 const editor={value:options.text??'',tagName:'TEXTAREA',closest:()=>options.noComposer?null:composer,
   matches:()=>!!options.disabled,querySelector:()=>options.image?{}:null};
 const root={querySelectorAll(sel){
   if(sel.startsWith('button'))return options.limited?[notice]:[];
   return options.noEditor?[]:options.twoEditors?[editor,editor]:[editor];
 },querySelector:()=>options.busy?{}:null};
 const document={querySelector:sel=>sel==='main'?(options.noMain?null:root):(options.alert?{}:null),
   readyState:options.loading?'loading':'complete'};
 const window={};window.top=options.frame?{}:window;
 const result=vm.runInNewContext(source,{window,document,location,Date:{now:()=>options.expired?100001:100000},TextDecoder,atob});
 return [result,reloads];
}
assert.deepEqual(test(),['requested',1]);
assert.deepEqual(test({limited:true,busy:true}),['limited',0]);
assert.deepEqual(test({busy:true}),['working',0]);
for(const opts of [{text:'keep this draft'},{image:true},{attachment:true},{file:true}])
 assert.deepEqual(test(opts),['draft',0]);
for(const opts of [{origin:'https://example.com'},{url:url+'/unrelated'},{expired:true},{frame:true},{alert:true},{loading:true},{noMain:true},{noEditor:true},{twoEditors:true},{noControls:true},{noComposer:true},{disabled:true}])
 assert.deepEqual(test(opts),['unavailable',0]);
console.log('PASS exactly one chosen reload; busy, limited, drafts, and uncertain states remain untouched');
