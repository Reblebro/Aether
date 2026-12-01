"""Strict parser of actual successful source-pad pushes from the fixture tracer."""
import re, collections
PAT=re.compile(r"^INERTIA_FLOW pid=(\d+) factory=([A-Za-z0-9_:-]{1,75}) role=(video-decoder|audio-decoder|conversion) ordinal=(1|30|120|300|900|1800) format=([A-Za-z0-9_:-]{1,23}) width=(\d+) height=(\d+) caps=(DMABuf|GLMemory|SystemMemory|other|unknown) memory=(DMABuf|GLMemory|SystemMemory|mixed|other|unknown) pts=(\d+)$")
def parse(lines,width,height):
    groups=collections.defaultdict(list)
    for line in lines:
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
    return {"active_video_decoder":decoder[0]["factory"] if len({(r["pid"],r["factory"]) for r in decoder})==1 else None,"observed_stages":rows,"scope":"sampled successful linked raw buffer pushes; no physical presentation or copy-count inference"}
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
    unittest.main()
