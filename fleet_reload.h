#ifndef AETHER_FLEET_RELOAD_H
#define AETHER_FLEET_RELOAD_H
#include "fleet_status.h"
/* One owner-clicked reload; all checks run immediately before it. */
#define FLEET_RELOAD_SCRIPT "(()=>{const dec=s=>new TextDecoder().decode(Uint8Array.from(atob(s),c=>c.charCodeAt(0)));" \
"if(window!==window.top||location.origin!=='https://chatgpt.com'||location.href!==dec('%s')||document.readyState!=='complete'||Date.now()>%lld)return 'unavailable';" \
"const root=document.querySelector('main');if(!root)return 'unavailable';" \
FLEET_LIMIT_BANNER \
"if(observedLimit(root))return 'limited';" \
FLEET_TIMEOUT_BANNER \
"if(observedDeliveryTimeout(root))return 'unavailable';" \
"if(root.querySelector('button[data-testid=stop-button],button[aria-label^=\"Stop\" i],[aria-busy=true]'))return 'working';" \
"if(document.querySelector('[role=alert],[role=alertdialog],[role=dialog][aria-modal=true],[data-testid*=rate-limit],[data-testid*=error]'))return 'unavailable';" \
"const editors=root.querySelectorAll('#prompt-textarea,[data-testid=prompt-textarea]');if(editors.length!==1)return 'unavailable';" \
"const editor=editors[0];if(editor.matches('[aria-disabled=true],[disabled],[readonly]')||(!editor.isContentEditable&&editor.tagName!=='TEXTAREA'))return 'unavailable';" \
"const composer=editor.closest('form,[data-testid=composer],[data-testid=composer-container],[data-type=unified-composer]');" \
"if(!composer||!composer.querySelector('button#composer-submit-button,button[data-testid=send-button],button[aria-label^=\"Start voice\" i]'))return 'unavailable';" \
"if(String(typeof editor.value==='string'?editor.value:(editor.textContent||'')).replace(/[\\s\\u200b\\ufeff]/g,'').length||editor.querySelector('img,video,audio,[data-type=attachment]'))return 'draft';" \
"if(composer.querySelector('[data-testid*=attachment-preview],[data-testid*=file-preview]')||Array.from(composer.querySelectorAll('input[type=file]')).some(i=>i.files?.length))return 'draft';" \
"location.reload();return 'requested';})()"
#endif
