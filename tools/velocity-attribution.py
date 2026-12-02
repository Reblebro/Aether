"""Linux browser process-session CPU/PSS attribution. Not a JS/paint profiler."""
import os,pathlib,collections
P=pathlib.Path
HZ=os.sysconf("SC_CLK_TCK")
def stat(path):
    fields=path.read_text().rsplit(")",1)[1].split()
    return int(fields[3]),int(fields[19]),int(fields[11])+int(fields[12])
def role(pid,root,cmd):
    if pid==root:return "browser"
    if "WebKitWebProcess" in cmd:return "web"
    if "WebKitGPUProcess" in cmd:return "gpu"
    if "WebKitNetworkProcess" in cmd:return "network"
    if "bwrap" in cmd:return "sandbox"
    return "other"
def snapshot(root,memory=False):
    found={}
    for p in P("/proc").iterdir():
        if not p.name.isdigit():continue
        try:
            pid=int(p.name);sid,start,ticks=stat(p/"stat")
            if sid!=root:continue
            cmd=(p/"cmdline").read_bytes().replace(b"\0",b" ").decode(errors="replace")
            _,_,main=stat(p/"task"/p.name/"stat")
            pss=dirty=None
            if memory:
                try:
                    vals={line.split(":")[0]:int(line.split()[1]) for line in (p/"smaps_rollup").read_text().splitlines() if line.startswith(("Pss:","Private_Dirty:"))}
                    pss=vals["Pss"];dirty=vals["Private_Dirty"]
                except (OSError,ValueError,KeyError):pass
            found[(pid,start)]={"role":role(pid,root,cmd),"ticks":ticks,"main_ticks":main,"pss_kib":pss,"dirty_kib":dirty}
        except (OSError,IndexError,ValueError):continue
    return found
class Attribution:
    def __init__(self,root):
        self.root=root;self.previous=snapshot(root);self.ticks=collections.Counter();self.main=collections.Counter();self.lost=0;self.samples=[]
    def sample(self,memory=False):
        now=snapshot(self.root,memory)
        self.lost+=len(set(self.previous)-set(now))
        for k,v in now.items():
            old=self.previous.get(k)
            self.ticks[v["role"]]+=max(0,v["ticks"]-(old["ticks"] if old else 0))
            self.main[v["role"]]+=max(0,v["main_ticks"]-(old["main_ticks"] if old else 0))
        self.previous=now
        if memory:
            groups={}
            for v in now.values():
                g=groups.setdefault(v["role"],{"pss_kib":0,"dirty_kib":0,"missing":0,"processes":0})
                g["processes"]+=1
                if v["pss_kib"] is None:g["missing"]+=1
                else:g["pss_kib"]+=v["pss_kib"];g["dirty_kib"]+=v["dirty_kib"]
            self.samples.append(groups)
    def receipt(self):
        return {"cpu_seconds_by_role":{k:v/HZ for k,v in self.ticks.items()},"main_thread_cpu_seconds_by_role":{k:v/HZ for k,v in self.main.items()},"exited_observed_processes":self.lost,"memory_samples":self.samples,"limits":"Session accounting; detached processes and final ticks of exited processes may be missing. Main thread CPU is not call-stack attribution."}
