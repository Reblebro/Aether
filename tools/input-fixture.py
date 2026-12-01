#!/usr/bin/env python3
"""X11 OS-injected wheel/keyboard to DOM scroll plus two RAFs, not physical presentation latency."""
import argparse,http.server,json,os,pathlib,secrets,statistics,subprocess,tempfile,threading,time,urllib.parse,signal
P=pathlib.Path
HTML=(P(__file__).parent/"input-fixture.html").read_bytes()
SVG=b'<svg xmlns="http://www.w3.org/2000/svg" width="48" height="48"><rect width="48" height="48" fill="#8367a9"/></svg>'
class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def do_GET(self):
        path=urllib.parse.urlsplit(self.path).path
        body,typ=(HTML,"text/html") if path=="/conversation" else (SVG,"image/svg+xml") if path=="/tile.svg" else (None,None)
        if body is None:self.send_error(404);return
        self.send_response(200);self.send_header("Content-Type",typ);self.send_header("Content-Length",str(len(body)));self.end_headers();self.wfile.write(body)
    def do_POST(self):
        try:
            url=urllib.parse.urlsplit(self.path)
            if url.path!="/report" or urllib.parse.parse_qs(url.query)["token"][0]!=self.server.token:raise ValueError()
            n=int(self.headers["Content-Length"])
            if not 0<n<8192:raise ValueError()
            row=json.loads(self.rfile.read(n))
            if row["phase"] not in ("ready","append","input","error"):raise ValueError()
            with self.server.lock:self.server.rows.append(row)
            self.send_response(204);self.end_headers()
        except (ValueError,KeyError,TypeError):self.send_error(400)
def trial(binary,count,software):
    token=secrets.token_hex(16);server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Handler);server.lock=threading.Lock();server.rows=[];server.token=token
    threading.Thread(target=server.serve_forever,daemon=True).start()
    row={"binary":binary.name,"messages":count,"software":software,"status":"failed"}
    with tempfile.TemporaryDirectory(prefix="aether-input-") as d:
        env=dict(os.environ,NO_AT_BRIDGE="1")
        for k in ("DATA","STATE","CACHE","CONFIG"):env["XDG_"+k+"_HOME"]=str(P(d)/k.lower())
        process=subprocess.Popen([str(binary),*(["--software-rendering"] if software else []),"--open",f"http://127.0.0.1:{server.server_port}/conversation?count={count}&token={token}"],env=env,start_new_session=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        def rows():
            with server.lock:return list(server.rows)
        def wait(fn,seconds=10):
            end=time.monotonic()+seconds
            while time.monotonic()<end:
                data=rows()
                if process.poll() is not None or any(x["phase"]=="error" for x in data):raise RuntimeError("renderer failed")
                val=fn(data)
                if val:return val
                time.sleep(.025)
            raise RuntimeError("input receipt deadline")
        try:
            ready=wait(lambda a:next((x for x in a if x["phase"]=="ready"),None),40)
            appended=wait(lambda a:next((x for x in a if x["phase"]=="append"),None),10)
            if ready["client"]!=[798,418] or ready["count"]!=count or ready["images"]!=count or appended["messages"]!=count+12:raise RuntimeError("wrong rendered fixture")
            win=subprocess.check_output(["xdotool","search","--onlyvisible","--pid",str(process.pid)],text=True,timeout=8).splitlines()[-1]
            subprocess.run(["xdotool","windowactivate","--sync",win],check=True,timeout=5)
            subprocess.run(["xdotool","mousemove","--window",win,"400","350","click","1"],check=True,timeout=5)
            # Alternate enough scrolling to stay away from bounds, validate each receipt.
            actions=[("wheel",["click","5"])]*10+[("wheel",["click","4"])]*5+[("PageDown",["key","Page_Down"])]*5+[("PageUp",["key","Page_Up"])]*5
            accepted=[]
            for kind,cmd in actions:
                prior=max((x["seq"] for x in rows() if x["phase"]=="input"),default=0)
                subprocess.run(["xdotool",*cmd],check=True,timeout=5)
                hit=wait(lambda a:next((x for x in a if x["phase"]=="input" and x["seq"]>prior),None),5)
                if hit["kind"]!=kind or not hit["focused"] or hit["visible"]!="visible" or hit["before"]==hit["after"]:raise RuntimeError("unmatched input receipt")
                accepted.append(hit);time.sleep(.3)
            row.update(status="passed",ready=ready,append=appended,inputs=accepted)
            for kind in ("wheel","PageDown","PageUp"):
                values=sorted(x["delta_ms"] for x in accepted if x["kind"]==kind)
                row[kind]={"samples":len(values),"median_ms":statistics.median(values),"max_ms":max(values)}
        except (OSError,RuntimeError,ValueError,subprocess.SubprocessError,IndexError) as exc:row["error"]=str(exc)
        finally:
            row["receipts"]=rows()
            try:os.killpg(process.pid,signal.SIGTERM)
            except ProcessLookupError:pass
            try:process.wait(5)
            except subprocess.TimeoutExpired:process.kill();process.wait()
            server.shutdown();server.server_close()
    return row
def main():
    ap=argparse.ArgumentParser();ap.add_argument("--aether",required=True);ap.add_argument("--baseline",required=True);ap.add_argument("--size",type=int,choices=(30,1500,5000),required=True);ap.add_argument("--output",default="input-results.json");args=ap.parse_args()
    if os.getuid()==0 or "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS" in os.environ or not os.getenv("DISPLAY"):ap.error("ordinary user, sandbox and display required")
    report={"scope":"trusted X11 synthetic input -> scroll event + two RAFs; no physical display or wheel-to-photon measurement","trials":[]}
    for software in (False,True):
        for name,path in (("predecessor",args.baseline),("candidate",args.aether)):
            row=trial(P(path).resolve(),args.size,software);row["source"]=name;report["trials"].append(row)
            P(args.output).write_text(json.dumps(report,indent=2)+"\n")
            print(name,args.size,software,row["status"],row.get("error",""),{k:row.get(k) for k in ("wheel","PageDown","PageUp")},flush=True)
    return int(any(x["status"]!="passed" for x in report["trials"]))
if __name__=="__main__":raise SystemExit(main())
