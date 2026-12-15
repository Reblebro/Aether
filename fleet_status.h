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
/* Match only the IDs that ChatGPT exposes on the user message. */
#define FLEET_PROMPT_ID \
"const promptId=e=>{const id=e?.getAttribute('data-message-id')||e?.closest('[data-message-id]')?.getAttribute('data-message-id');" \
"return /^[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}$/i.test(id||'')?id.toLowerCase():'';};" \
"const users=r=>r.querySelectorAll('[data-message-author-role=user]');"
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
FLEET_PROMPT_ID \
"const busy=root.querySelector('button[data-testid=stop-button],button[aria-label=\"Stop generating\" i],button[aria-label=\"Stop response\" i],button[aria-label=\"Stop streaming\" i]');" \
"const readings=users(root);const last=readings[readings.length-1];const key=promptId(last);" \
"if(busy&&busy.getClientRects().length&&!busy.closest('[data-message-author-role],[hidden],[aria-hidden=true]'))return key?'working '+key:'working';" \
"const messages=root.querySelectorAll('[data-message-author-role=user],[data-message-author-role=assistant]');" \
"if(messages.length<2)return 'unknown';" \
"const reply=messages[messages.length-1],prompt=messages[messages.length-2];" \
"if(reply.getAttribute('data-message-author-role')!=='assistant'||prompt!==last||!key)return 'unknown';" \
"const turn=reply.closest('[data-testid^=conversation-turn-],article,[data-turn=assistant]');" \
"if(!turn||turn.contains(prompt))return 'unknown';" \
"const buttons=turn.querySelectorAll('button[data-testid=copy-turn-action-button],button[aria-label=\"Copy\" i],button[aria-label=\"Copy response\" i]');" \
"const done=Array.from(buttons).some(b=>!b.disabled&&b.getAttribute('aria-disabled')!=='true'&&b.getClientRects().length&&" \
"(b.matches('[data-testid=copy-turn-action-button]')||!reply.contains(b))&&!b.closest('[hidden],[aria-hidden=true]'));" \
"return done?'finished '+key:'unknown';})()"
#endif
