#ifndef AETHER_FLEET_DISPATCH_H
#define AETHER_FLEET_DISPATCH_H
#include <stddef.h>
#include <string.h>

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
#define FLEET_COMPOSER "const ed=document.querySelector('#prompt-textarea');const form=ed?.closest('form');if(!form||!ed.isContentEditable)return 'composer unavailable';const read=()=>ed.innerText.replace(/\\r\\n/g,'\\n').replace(/\\u00a0/g,' ');const same=()=>read().replace(/\\n+$/g,'')===body.replace(/\\n+$/g,'')||ed.textContent===body;const busy=()=>!!document.querySelector('[data-testid=stop-button]');const blocked=()=>!!form.querySelector('[data-testid*=attachment-preview],[data-testid*=file-preview]')||Array.from(form.querySelectorAll('input[type=file]')).some(i=>i.files?.length);if(busy())return 'chat busy';if(blocked())return 'attachment present';"
#define FLEET_STAGE_SCRIPT FLEET_SCRIPT_START FLEET_COMPOSER "if(read().trim()||ed.textContent.trim())return 'existing draft';ed.focus({preventScroll:true});if(document.activeElement!==ed)return 'editor not focused';const range=document.createRange();range.selectNodeContents(ed);const sel=window.getSelection();sel.removeAllRanges();sel.addRange(range);const lines=body.split(String.fromCharCode(10));for(let i=0;i<lines.length;i++){if(i)document.execCommand('insertLineBreak');if(lines[i])document.execCommand('insertText',false,lines[i]);}if(!same())return 'insert not confirmed';globalThis.__aetherFleetEditor=ed;return 'staged';})()"
#define FLEET_CLICK_SCRIPT FLEET_SCRIPT_START FLEET_COMPOSER "const old=globalThis.__aetherFleetEditor;delete globalThis.__aetherFleetEditor;if(old!==ed||!same())return 'draft changed';const bs=form.querySelectorAll('button[data-testid=send-button]');if(bs.length!==1||bs[0].disabled||bs[0].getAttribute('aria-disabled')==='true')return 'send unavailable; draft left';bs[0].click();return 'send clicked';})()"
#endif
