#!/usr/bin/env python3
"""Real Safari vs real Chrome on a disposable Mac. Page-level only.
No Aether macOS port; never normalize against Linux CPU/RAM."""
import http.server,json,pathlib,secrets,statistics,threading,time,platform,subprocess,os
from competitive import Fixture,percentile
from selenium import webdriver
from selenium.webdriver.chrome.service import Service
from selenium.webdriver.chrome.options import Options
P=pathlib.Path
out=P("safari-native.json")
report={"environment":{"platform":platform.platform(),"machine":platform.machine(),"run":os.getenv("GITHUB_RUN_ID")},"scope":"Native macOS WebDriver; page scroll timings only. Safari isolated automation session, Chrome fresh automation profile. No cross-host CPU/RAM comparison.","trials":[]}
def save():out.write_text(json.dumps(report,indent=2)+"\n")
server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Fixture)
server.lock=threading.Lock();server.token=None;server.receipts={}
threading.Thread(target=server.serve_forever,daemon=True).start()
try:
    for count in (30,1500):
        for i in range(5):
            for name in (("Safari","Chrome") if i%2==0 else ("Chrome","Safari")):
                row={"browser":name,"messages":count,"trial":i+1,"status":"failed"}
                driver=None;token=secrets.token_hex(16)
                with server.lock:server.token=token;server.receipts={}
                try:
                    if name=="Safari":driver=webdriver.Safari()
                    else:
                        options=Options();options.add_argument("--no-first-run");options.add_argument("--no-default-browser-check")
                        driver=webdriver.Chrome(options=options)
                    driver.set_page_load_timeout(25);driver.set_window_size(1100,780)
                    row["version"]=driver.capabilities.get("browserVersion")
                    start=time.monotonic()
                    driver.get(f"http://127.0.0.1:{server.server_port}/conversation?count={count}&token={token}")
                    end=start+60
                    while time.monotonic()<end:
                        with server.lock:receipts=dict(server.receipts)
                        if "error" in receipts:raise RuntimeError(receipts["error"][1]["message"])
                        if "done" in receipts:break
                        time.sleep(.2)
                    ready=receipts["ready"][1];done=receipts["done"][1]
                    if not done["ok"] or ready["client"]!=[798,418] or ready["scroll_height"]!=count*360 or ready["visibility"]!="visible":raise RuntimeError("geometry/content mismatch")
                    row.update(status="passed",ready=ready,done=done,frame_ms={f"p{int(x*100)}":percentile(done["frames_ms"],x) for x in (.5,.95,.99)},navigation_to_ready_ms=1000*(receipts["ready"][0]-start))
                except Exception as exc:row["error"]=str(exc)[:800]
                finally:
                    if driver:
                        try:driver.quit()
                        except Exception:pass
                    report["trials"].append(row);save();print(name,count,i+1,row["status"],row.get("error",""),flush=True)
    report["summaries"]={}
    for n in (30,1500):
        report["summaries"][str(n)]={}
        for name in ("Safari","Chrome"):
            rows=[x for x in report["trials"] if x["messages"]==n and x["browser"]==name and x["status"]=="passed"]
            report["summaries"][str(n)][name]={"valid":len(rows),"dpr":sorted(set(x["ready"]["dpr"] for x in rows)),**{k:statistics.median([x["frame_ms"][k] for x in rows]) if rows else None for k in ("p50","p95","p99")}}
    save();print(json.dumps(report["summaries"],indent=2))
finally:server.shutdown();server.server_close()
raise SystemExit(int(any(x["status"]!="passed" for x in report["trials"])))
