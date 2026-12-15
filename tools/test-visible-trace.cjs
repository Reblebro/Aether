const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');

function payload(path) {
  const code = fs.readFileSync(path, 'utf8');
  const start = code.indexOf(' const char *script=', code.indexOf('static gboolean perf_page_sample'));
  const end = code.indexOf(' perf_eval_pending=TRUE;', start);
  assert(start > 0 && end > start);
  return [...code.slice(start, end).matchAll(/"(?:[^"\\]|\\.)*"/g)].map(x => JSON.parse(x[0])).join('');
}
function page(hidden) {
  const frame = new Map(), timers = new Map(), listeners = new Set();
  let now = 0, id = 0, observers = 0;
  const c = vm.createContext({
    document: {hidden,
      addEventListener(name, cb) { assert.equal(name, 'visibilitychange'); listeners.add(cb); },
      removeEventListener(name, cb) { assert.equal(name, 'visibilitychange'); listeners.delete(cb); }},
    requestAnimationFrame(cb) { frame.set(++id, cb); return id; },
    cancelAnimationFrame(n) { frame.delete(n); },
    setTimeout(cb) { timers.set(++id, cb); return id; }, clearTimeout(n) { timers.delete(n); },
    performance: {now() { return now; }, getEntriesByType() { return [{loadEventEnd: 321}]; }},
    PerformanceObserver: class { observe() { observers++; } disconnect() { observers--; } },
  });
  return {
    eval(code) { return vm.runInContext(code, c); },
    hide(value) { c.document.hidden = value; for (const cb of [...listeners]) cb(); },
    step(ms) { now += ms; for (const [n,cb] of [...frame]) { frame.delete(n); cb(now); } },
    work() { return [frame.size, timers.size, observers, listeners.size]; },
  };
}
const [base, fixed] = process.argv.slice(2).map(payload);
const a = page(true), b = page(true);
a.eval(base); b.eval(fixed);
assert.deepEqual(a.work(), [1, 1, 1, 0]);
assert.deepEqual(b.work(), [0, 0, 0, 0]);
console.log('Hidden start: queued frame, timer, observer: 3 → 0');
b.hide(false); b.eval(fixed); b.step(30); b.hide(true);
assert.deepEqual(b.work(), [0, 0, 0, 0]);
assert.equal(b.eval(fixed), '');
b.hide(false);
assert.equal(b.eval(fixed), ''); // Abandoned samples never become report rows.
for (let i = 0; i < 500; i++) b.step(16);
assert.deepEqual(b.work(), [0, 0, 0, 0]);
assert.deepEqual(b.eval(fixed).split(' ').map(Number), [0, 0, 0, 0, 321, 8000, 500, 16, 16, 0, 0, 0]);
console.log('PASS visibility loss cancels all scheduled work; clean foreground sample format unchanged');
