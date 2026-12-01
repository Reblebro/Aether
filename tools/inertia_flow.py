"""Strict parser of actual successful source-pad pushes from the fixture tracer."""
import re, collections
PAT=re.compile(r"^INERTIA_FLOW pid=(\d+) factory=([A-Za-z0-9_:-]{1,75}) role=(video-decoder|audio-decoder|conversion) ordinal=(1|30|120|300|900|1800) format=([A-Za-z0-9_:-]{1,23}) width=(\d+) height=(\d+) caps=(DMABuf|GLMemory|SystemMemory|other|unknown) memory=(DMABuf|GLMemory|SystemMemory|mixed|other|unknown) pts=(\d+)$")
def parse(lines,width,height):
    groups=collections.defaultdict(list);stages={}
    stage_pattern=re.compile(r"^INERTIA_STAGE pid=(\d+) id=(\d+) factory=([A-Za-z0-9_:-]{1,75}) calls=(30|300|900|1800) exclusive_thread_cpu_ns=(\d+) inclusive_wall_ns=(\d+) passthrough=(-1|0|1)$")
    for line in lines:
        stage=stage_pattern.fullmatch(line.strip())
        if stage:
            pid,ident,factory,calls,cpu,wall,passthrough=stage.groups();key=(int(pid),int(ident),factory)
            row={"pid":int(pid),"id":int(ident),"factory":factory,"calls":int(calls),"exclusive_thread_cpu_ns":int(cpu),"inclusive_wall_ns":int(wall),"passthrough":None if passthrough=="-1" else passthrough=="1"}
            if int(cpu)<=int(wall) and (key not in stages or stages[key]["calls"]<int(calls)):stages[key]=row
            continue
        m=PAT.fullmatch(line.strip())
        if not m:continue
        pid,factory,role,ordinal,fmt,w,h,caps,mem,pts=m.groups()
        if int(pts)>=2**64-1:continue
        key=(int(pid),factory,role,fmt,int(w),int(h),caps,mem)
        groups[key].append((int(ordinal),int(pts)))
    rows=[]
    for k,values in sorted(groups.items()):
        seq=sorted(set(values))
        # Multiple accepted buffers, spanning real media time. Not merely factory creation.
        if len({a for a,b in seq})<2 or max(b for a,b in seq)-min(b for a,b in seq)<500_000_000:continue
        rows.append(dict(zip(("pid","factory","role","format","width","height","caps_memory","buffer_memory"),k),samples=len(seq),pts_span_ns=max(b for a,b in seq)-min(b for a,b in seq)))
    decoder=[r for r in rows if r["role"]=="video-decoder" and (r["width"],r["height"])==(width,height)]
    return {"active_video_decoder":decoder[0]["factory"] if len({(r["pid"],r["factory"]) for r in decoder})==1 else None,"observed_stages":rows,"chain_cost_samples":list(stages.values()),"chain_cost_scope":"same-thread chain CPU excluding nested chain calls only; asynchronous decode and GPU worker time excluded, instrumentation overhead not calibrated","scope":"sampled successful linked raw buffer pushes; no physical presentation or copy-count inference"}
if __name__=="__main__":
    import unittest
    class Test(unittest.TestCase):
        def line(self,n,pts,fac="avdec_h264",fmt="I420"):
            return f"INERTIA_FLOW pid=10 factory={fac} role=video-decoder ordinal={n} format={fmt} width=1920 height=1080 caps=SystemMemory memory=SystemMemory pts={pts}"
        def test_factory_only(self):
            self.assertIsNone(parse(["created avdec_h264"],1920,1080)["active_video_decoder"])
        def test_single(self):
            self.assertIsNone(parse([self.line(1,0)],1920,1080)["active_video_decoder"])
        def test_confirmed(self):
            self.assertEqual(parse([self.line(1,0),self.line(30,1000000000)],1920,1080)["active_video_decoder"],"avdec_h264")
        def test_wrong_dimensions(self):
            self.assertIsNone(parse([self.line(1,0),self.line(30,1000000000)],800,420)["active_video_decoder"])
        def test_ambiguous(self):
            rows=[self.line(1,0),self.line(30,1000000000),self.line(1,0,"otherdec"),self.line(30,1000000000,"otherdec")]
            self.assertIsNone(parse(rows,1920,1080)["active_video_decoder"])
        def test_reject_malformed(self):
            self.assertIsNone(parse([self.line(1,0)+" https://private.example",self.line(30,1000000000)],1920,1080)["active_video_decoder"])
        def test_stage(self):
            d=parse(["INERTIA_STAGE pid=2 id=1 factory=videoscale calls=300 exclusive_thread_cpu_ns=100000 inclusive_wall_ns=400000 passthrough=1"],1920,1080)
            self.assertEqual(d["chain_cost_samples"][0]["passthrough"],True)
    unittest.main()
