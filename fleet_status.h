#ifndef AETHER_FLEET_STATUS_H
#define AETHER_FLEET_STATUS_H
#define FLEET_LIMIT_BANNER \
"const observedLimit=root=>{" \
"const notices=root.querySelectorAll('button,[role=button],[role=alert]');" \
"const limit=/^A temporary limit is preventing this chat from loading\\. Try again later\\.(?:\\s*Try again)?$/i;" \
"const normalized=e=>(e.textContent||'').trim().replace(/\\s+/g,' ');" \
"for(let i=notices.length-1;i>=0&&i>=notices.length-36;i--){const n=notices[i];" \
"if(n.closest('[data-message-author-role],[hidden],[aria-hidden=true]'))continue;" \
"if(n.matches('[role=alert]')&&limit.test(normalized(n)))return true;" \
"if(!/^Try again$/i.test(normalized(n)))continue;" \
"for(let p=n.parentElement,depth=0;p&&p!==root&&depth<4;depth++,p=p.parentElement){" \
"if(p.childElementCount>8||p.querySelector('[data-message-author-role]'))break;" \
"if(limit.test(normalized(p)))return true;}}" \
"return false;};"
/* Exact first-party delivery banner, including the inline layout without
 * role=alert. Chat text, drafts and hidden notices can't block dispatch. */
#define FLEET_TIMEOUT_BANNER \
"const observedDeliveryTimeout=root=>{" \
"if(!root)return false;" \
"const marker=/^Message delivery timed out\\. Please try again\\.(?:\\s*(?:Retry|Try again))?$/i;" \
"const normalized=e=>(e.textContent||'').trim().replace(/\\s+/g,' ');" \
"const excluded='[data-message-author-role],form,[contenteditable],[hidden],[aria-hidden=true]';" \
"const notice=e=>!e.closest(excluded)&&!e.querySelector('[data-message-author-role],textarea,[contenteditable]')&&" \
"marker.test(normalized(e))&&e.getClientRects().length>0&&getComputedStyle(e).visibility==='visible';" \
"const candidate='[role=alert],[role=status],[data-testid*=error],button,[role=button],p,span';" \
"const reverse=(start,next)=>{let n=start;while(n&&!n.matches(excluded)&&n.lastElementChild)n=n.lastElementChild;return n||next;};" \
"let n=reverse(root.lastElementChild,null),checked=0;" \
"for(let visited=0;n&&n!==root&&visited<1200&&checked<160;visited++){" \
"if(!n.matches(excluded)&&n.matches(candidate)){" \
"checked++;if(notice(n))return true;" \
"if(n.matches('button,[role=button]')&&/^(Retry|Try again)$/i.test(normalized(n))){" \
"for(let p=n.parentElement,depth=0;p&&p!==root&&depth<3;depth++,p=p.parentElement){" \
"if(p.childElementCount>5||p.querySelector('[data-message-author-role],textarea,[contenteditable]'))break;" \
"if(notice(p))return true;}}}" \
"n=reverse(n.previousElementSibling,n.parentElement);}" \
"return false;};"
/* Read the latest reply's completion controls; never return message text. */
#define FLEET_STATUS_SCRIPT "(()=>{const dec=s=>new TextDecoder().decode(Uint8Array.from(atob(s),c=>c.charCodeAt(0)));" \
"if(location.origin!=='https://chatgpt.com'||location.href!==dec('%s')||document.readyState!=='complete')return 'unknown';" \
"const root=document.querySelector('main');if(!root)return 'unknown';" \
FLEET_LIMIT_BANNER \
"if(observedLimit(root))return 'limited';" \
FLEET_TIMEOUT_BANNER \
"if(observedDeliveryTimeout(root))return 'delivery-timeout';" \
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
