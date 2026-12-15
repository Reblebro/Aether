'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const source = fs.readFileSync('fleet_status.h', 'utf8').split('\n').slice(3,-2)
  .map(x=>JSON.parse(x.replace(/\\$/, '').trim().replace('#define FLEET_STATUS_SCRIPT ', ''))).join('');
const url = 'https://chatgpt.com/c/01234567-89ab-4cde-8f01-234567890abc';
const key = 'aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee';
const encoded = Buffer.from(url).toString('base64');
function read(options = {}) {
  const reply = {getAttribute: () => 'assistant', closest: () => options.missingTurn ? null : {querySelector: sel => {
    assert.match(sel, /copy-turn-action-button/);
    return options.streaming || options.noCopy ? null : {};
  }}};
  const prompt = {getAttribute: attr => attr === 'data-message-author-role' ? 'user' : options.badKey ? 'private text' : key};
  const noticeText = "A temporary limit is preventing this chat from loading. Try again later.";
  const alert = {textContent:noticeText, closest: () => options.quoted ? {} : null, matches: sel => sel==='[role=alert]'};
  const retry = {textContent:"Try again",closest: () => options.quoted ? {} : null,matches: () => false,
                 parentElement:{textContent:noticeText+" Try again",childElementCount:2,querySelector:()=>null}};
  const root = {querySelector(sel) {
    if (sel.includes('conversation-turn-error')) return options.explicitError ? {} : null;
    if (sel.includes('role=alert')) return options.error ? {} : null;
    assert.match(sel, /stop-button/);
    return options.busy ? {} : null;
  }, querySelectorAll(sel) { if(sel.startsWith('button'))return options.banner?[retry]:options.limitAlert?[alert]:[]; return options.userLast ? [reply,prompt] : options.blank ? [] : [prompt,reply]; }};
  const document = {readyState: options.loading ? 'loading' : 'complete', querySelector: sel => sel==='main'&&!options.noMain ? root : null};
  const location = {origin:options.origin || 'https://chatgpt.com',href:options.url || url};
  return vm.runInNewContext(source.replace('%s', encoded), {document,location,TextDecoder,atob});
}
assert.equal(read(), 'finished '+key);
assert.equal(read({busy:true}), 'working');
assert.equal(read({explicitError:true,busy:true}), 'error');
assert.equal(read({banner:true,busy:true}), 'limited');
assert.equal(read({limitAlert:true}), 'limited');
assert.equal(read({limitAlert:true,quoted:true}), 'finished '+key);
for(const options of [{error:true,busy:true},{noMain:true},{blank:true},{userLast:true},{streaming:true},{noCopy:true},{missingTurn:true},{badKey:true},{loading:true},{url:url+'?other=1'},{origin:'https://example.com'}])
  assert.equal(read(options),'unknown',JSON.stringify(options));
console.log('PASS worker lights distinguish final reply, running, unreadable, and wrong navigation');
