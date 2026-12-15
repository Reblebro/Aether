#ifndef AETHER_FLEET_DISPATCH_H
#define AETHER_FLEET_DISPATCH_H
#include <stddef.h>
#include <string.h>
#include "fleet_status.h"

#define FLEET_LIMIT 12
#define FLEET_MAX_BYTES_LABEL "48 KiB"
#define FLEET_MAX_BYTES (48u * 1024u)
static inline int fleet_fresh_chat(const char *url){return url&&!strcmp(url,"https://chatgpt.com/");}
/* Only existing conversations on the real origin. Canonicalize project and
 * direct links by conversation UUID to avoid dispatching twice to one chat. */
static inline int fleet_chat_id(const char *url,char out[37]){
 static const char prefix[]="https://chatgpt.com/";
 if(!url||strncmp(url,prefix,sizeof prefix-1))return 0;
 const char *p=url+sizeof prefix-1;
 if(!strncmp(p,"g/",2)){
  p+=2;const char *slash=strchr(p,'/');if(!slash||slash==p||strncmp(slash,"/c/",3))return 0;
  for(const char *c=p;c<slash;++c)if(!((*c>='a'&&*c<='z')||(*c>='0'&&*c<='9')||*c=='-'))return 0;
  p=slash+3;
 }else if(!strncmp(p,"c/",2))p+=2;
 else return 0;
 for(size_t i=0;i<36;++i){
  unsigned char c=(unsigned char)p[i];
  if(i==8||i==13||i==18||i==23){if(c!='-')return 0;}
  else if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return 0;
 }
 if(p[36]&&p[36]!='?'&&p[36]!='#')return 0;
 memcpy(out,p,36);out[36]=0;return 1;
}

/* Scripts run once for a user-authorized target, top document only.
 * Payloads are base64, and the click phase rechecks the exact document,
 * original editor, and exact inserted text. No site API or tokens are used. */
#define FLEET_SCRIPT_START "(()=>{const dec=s=>new TextDecoder().decode(Uint8Array.from(atob(s),c=>c.charCodeAt(0)));const url=dec('%s'),body=dec('%s');if(location.origin!=='https://chatgpt.com'||location.href!==url||Date.now()>%lld)return 'page changed or expired';"
/* Numeric structure only, for an explicit Check selected that can't find
 * an editor. No input values, text, URLs, markup, or account data. */
#define FLEET_SHAPE_SCRIPT FLEET_SCRIPT_START \
"const field='textarea,[contenteditable]:not([contenteditable=false]),[role=textbox]';" \
"const ids=document.querySelectorAll('#prompt-textarea,[data-testid=prompt-textarea]');" \
"const nodes=Array.from(document.querySelectorAll(field)).slice(0,200);" \
"const vis=e=>e.getClientRects().length>0&&getComputedStyle(e).visibility==='visible';" \
"let shadows=0,frames=0;for(const e of Array.from(document.querySelectorAll('*')).slice(0,2500)){" \
"if(e.shadowRoot)shadows+=e.shadowRoot.querySelectorAll(field).length;" \
"if(e.tagName==='IFRAME'){try{frames+=e.contentDocument?.querySelectorAll(field).length||0}catch{}}}" \
"const labelled=nodes.filter(e=>['aria-label','aria-placeholder','placeholder','data-placeholder'].some(a=>/ask chatgpt/i.test(e.getAttribute(a)||''))).length;" \
"return ['shape',document.readyState==='complete'?1:0,document.hidden?1:0,Math.min(innerWidth,10000),Math.min(innerHeight,10000)," \
"Math.min(ids.length,200),nodes.length,nodes.filter(vis).length,labelled,Math.min(shadows,200),Math.min(frames,200)," \
"Math.min(document.querySelectorAll('form,[data-type=unified-composer],[data-testid=composer],[data-testid=composer-container]').length,200)," \
"Math.min(document.querySelectorAll('button#composer-plus-btn,button[data-testid=composer-plus-btn],button#composer-submit-button,button[data-testid=send-button]').length,200)].join(' ');})()"
#define FLEET_COMPOSER \
FLEET_TIMEOUT_BANNER \
"if(observedDeliveryTimeout(document.querySelector('main')))return 'delivery timeout already shown';" \
"const visible=e=>e.getClientRects().length>0&&getComputedStyle(e).visibility==='visible';" \
 "const known='form,[data-type=unified-composer],[data-testid=composer],[data-testid=composer-container]';" \
 "const chrome='button#composer-plus-btn,button[data-testid=composer-plus-btn],button#composer-submit-button,button[data-testid=send-button]';" \
 "const fields='textarea,[contenteditable]:not([contenteditable=false])';" \
 "const promptLabel=t=>/^(ask chatgpt|message chatgpt|send a message|type a message|message)([.…  ]*)$/i.test((t||'').trim());" \
 "const visibleFields=p=>Array.from(p.querySelectorAll(fields)).filter(e=>visible(e)&&(e.tagName==='TEXTAREA'||e.isContentEditable));" \
 "const context=e=>{const fixed=e.closest(known);if(fixed)return fixed;let p=e.parentElement;" \
 "for(let i=0;p&&i<7&&p!==document.body&&p!==document.documentElement;i++,p=p.parentElement){" \
 "if(visibleFields(p).length===1&&p.querySelector('button#composer-plus-btn,button[data-testid=composer-plus-btn],button#composer-submit-button'))return p;}return null};" \
 "const names=['placeholder','aria-placeholder','aria-label','data-placeholder'];" \
 "const isAsk=t=>/^ask chatgpt(?:$|[^a-z0-9])/i.test((t||'').trim());" \
 "const labelled=e=>names.some(a=>isAsk(e.getAttribute(a)));" \
 "const promptNamed=e=>names.some(a=>promptLabel(e.getAttribute(a)))||" \
 "Array.from(e.querySelectorAll('[data-placeholder]')).some(x=>promptLabel(x.getAttribute('data-placeholder')));" \
 "const isWritable=e=>e.tagName==='TEXTAREA'?!e.readOnly&&!e.disabled:e.isContentEditable;" \
 "const askFields=Array.from(document.querySelectorAll(fields+',[role=textbox]')).filter(e=>visible(e)&&labelled(e));" \
 "const askEditors=Array.from(new Set(askFields.flatMap(e=>isWritable(e)?[e]:visibleFields(e).filter(isWritable))));" \
 "const local=e=>{let scope=null,p=e.parentElement;for(let i=0;p&&i<5&&!p.matches('body,html,main,header,nav,aside,[role=main]');i++,p=p.parentElement){" \
 "if(visibleFields(p).some(other=>other!==e))break;scope=p;}return scope;};" \
 "let es=Array.from(document.querySelectorAll('#prompt-textarea,[data-testid=prompt-textarea]')).filter(visible);" \
 "if(!es.length)es=visibleFields(document).filter(e=>{const root=context(e);return root&&((promptNamed(e)&&(root.querySelector(chrome)||root.matches('[data-type=unified-composer],[data-testid=composer],[data-testid=composer-container]')))||" \
 "(root.matches('[data-type=unified-composer],[data-testid=composer],[data-testid=composer-container]')&&visibleFields(root).length===1&&!!root.querySelector(chrome)))});" \
 "if(!es.length&&askFields.length>1)return 'more than one editor';" \
 "if(!es.length&&askFields.length===1){if(!askEditors.length)return 'editor is not editable';es=askEditors;}" \
 "if(es.length!==1)return es.length?'more than one editor':'editor not found';const ed=es[0];" \
 "const box=ed.tagName==='TEXTAREA'&&!ed.readOnly&&!ed.disabled;if(!isWritable(ed))return 'editor is not editable';" \
 "const direct=ed.matches('#prompt-textarea,[data-testid=prompt-textarea]');" \
 "const form=context(ed)||(!direct&&askFields.length===1&&askEditors.length===1&&askEditors[0]===ed&&visibleFields(document).length===1?local(ed):null);" \
 "if(!form||(!direct&&visibleFields(form).length!==1))return 'composer container not found';" \
  "if(Array.from(document.querySelectorAll('dialog[open],[role=dialog][aria-modal=true]')).some(d=>visible(d)&&!d.contains(ed)))return 'close the ChatGPT overlay';" \
"const raw=()=>box?ed.value:ed.textContent;const read=()=>(box?ed.value:ed.innerText).replace(/\\r\\n/g,'\\n').replace(/\\u00a0/g,' ');" \
"const same=()=>box?read()===body:read().replace(/\\n+$/g,'')===body.replace(/\\n+$/g,'')||raw()===body;" \
"if(Array.from(document.querySelectorAll('button[data-testid=stop-button],button[aria-label=\"Stop generating\" i],button[aria-label=\"Stop response\" i],button[aria-label=\"Stop streaming\" i]')).some(b=>visible(b)&&!b.closest('[data-message-author-role],[hidden],[aria-hidden=true]')))return 'chat busy';" \
"if(form.querySelector('[data-testid*=attachment-preview],[data-testid*=file-preview]')||Array.from(form.querySelectorAll('input[type=file]')).some(i=>i.files?.length))return 'attachment present';"
#define FLEET_EMPTY "if(read().trim()||raw().trim())return 'existing draft';"
#define FLEET_INSPECT_SCRIPT FLEET_SCRIPT_START FLEET_COMPOSER FLEET_EMPTY "return 'ready to stage';})()"
#define FLEET_INSERT_SCRIPT \
"ed.focus({preventScroll:true});if(document.activeElement!==ed)return 'editor not focused';" \
"if(box){ed.setSelectionRange(0,ed.value.length);document.execCommand('insertText',false,body);}" \
"else{const range=document.createRange();range.selectNodeContents(ed);const sel=window.getSelection();sel.removeAllRanges();sel.addRange(range);" \
"const lines=body.split(String.fromCharCode(10));for(let i=0;i<lines.length;i++){if(i)document.execCommand('insertLineBreak');if(lines[i])document.execCommand('insertText',false,lines[i]);}}" \
"if(!same())return 'insert not confirmed';globalThis.__aetherFleetEditor=ed;globalThis.__aetherFleetContainer=form;return 'staged';})()"
#define FLEET_STAGE_SCRIPT FLEET_SCRIPT_START FLEET_COMPOSER FLEET_EMPTY FLEET_INSERT_SCRIPT
#define FLEET_REPLACE_SCRIPT FLEET_SCRIPT_START FLEET_COMPOSER FLEET_INSERT_SCRIPT
#define FLEET_CLICK_SCRIPT FLEET_SCRIPT_START FLEET_COMPOSER \
"const old=globalThis.__aetherFleetEditor,oldForm=globalThis.__aetherFleetContainer;" \
"const clear=()=>{delete globalThis.__aetherFleetEditor;delete globalThis.__aetherFleetContainer};" \
"if(old!==ed||!oldForm?.isConnected||!oldForm.contains(ed)||!same()){clear();return 'draft changed';}" \
"const controls='button[data-testid=send-button],button[aria-label=\"Send prompt\" i],button[aria-label=\"Send message\" i],button[aria-label=\"Send\" i]';" \
"let candidates=[];let scope=null;for(let b=oldForm,i=0;b&&i<5&&!b.matches('html,body,main,header,aside,nav,[role=main]');b=b.parentElement,i++){" \
"if(visibleFields(b).some(other=>other!==ed))break;" \
"const found=Array.from(b.querySelectorAll(controls)).filter(visible);" \
"if(found.length){candidates=found;scope=b;break;}}" \
"if(candidates.length>1){clear();return 'multiple send controls; draft left';}" \
"if(!candidates.length||candidates[0].disabled||candidates[0].getAttribute('aria-disabled')==='true'){" \
"const matched=Array.from(document.querySelectorAll(controls)).slice(0,200);" \
"const inView=e=>{const r=e.getBoundingClientRect();return r.width>0&&r.height>0&&r.bottom>0&&r.right>0&&r.top<innerHeight&&r.left<innerWidth;};" \
"return ['waiting',Math.min(innerWidth,10000),Math.min(innerHeight,10000),matched.length,matched.filter(visible).length,matched.filter(inView).length,candidates.length," \
"candidates.filter(e=>e.disabled||e.getAttribute('aria-disabled')==='true').length,document.querySelector('#composer-submit-button')?1:0].join(' ');}" \
"if(scope.querySelector('[data-testid*=attachment-preview],[data-testid*=file-preview]')||Array.from(scope.querySelectorAll('input[type=file]')).some(i=>i.files?.length)){clear();return 'attachment present';}" \
FLEET_PROMPT_ID \
"const prior=users(document),previous=promptId(prior[prior.length-1]);" \
"clear();candidates[0].click();return previous?'send clicked '+previous:'send clicked';})()"
#endif
