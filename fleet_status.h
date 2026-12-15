#ifndef AETHER_FLEET_STATUS_H
#define AETHER_FLEET_STATUS_H
/* Read the latest reply's completion controls; never return message text. */
#define FLEET_STATUS_SCRIPT "(()=>{const dec=s=>new TextDecoder().decode(Uint8Array.from(atob(s),c=>c.charCodeAt(0)));" \
"if(location.origin!=='https://chatgpt.com'||location.href!==dec('%s')||document.readyState!=='complete')return 'unknown';" \
"const root=document.querySelector('main');if(!root)return 'unknown';" \
"if(root.querySelector('[data-testid=conversation-turn-error],[data-testid=rate-limit-error],[data-testid=conversation-error],[data-testid=error-message]'))return 'error';" \
"if(root.querySelector('[role=alert],[data-testid*=rate-limit],[data-testid*=error]'))return 'unknown';" \
"const busy='button[data-testid=stop-button],button[aria-label=\"Stop generating\" i]';" \
"if(root.querySelector(busy))return 'working';" \
"const messages=root.querySelectorAll('[data-message-author-role=user],[data-message-author-role=assistant]');" \
"if(messages.length<2)return 'unknown';" \
"const reply=messages[messages.length-1],prompt=messages[messages.length-2];" \
"if(reply.getAttribute('data-message-author-role')!=='assistant'||prompt.getAttribute('data-message-author-role')!=='user')return 'unknown';" \
"const turn=reply.closest('[data-testid^=conversation-turn-]');" \
"const key=prompt.getAttribute('data-message-id');" \
"const action=turn?.querySelector('button[data-testid=copy-turn-action-button]:not([disabled]):not([aria-disabled=true])');" \
"if(!action||!key||!(/^[0-9a-f-]{36}$/i).test(key))return 'unknown';" \
"return 'finished '+key;})()"
#endif
