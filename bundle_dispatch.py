"""Prototype fixed launcher, not installed by production installer.
Hold shared bundle lock through browser lifetime; no in-slot updater mutation.
"""
import argparse,fcntl,json,os,pathlib,stat,sys
import managed_bundle as b,managed_activation as a
P=pathlib.Path
def shared_lock(root):
    a.safe_root(root)
    fd=os.open(root/"bundle.lock",os.O_CREAT|os.O_RDWR|os.O_NOFOLLOW|os.O_NONBLOCK,0o600)
    try:
        s=os.fstat(fd)
        if not stat.S_ISREG(s.st_mode) or s.st_uid!=os.getuid() or s.st_mode&0o077:raise ValueError("unsafe bundle lock")
        fcntl.flock(fd,fcntl.LOCK_SH|fcntl.LOCK_NB)
        # Python starts descriptors non-inheritable. Keep the lock through exec.
        os.set_inheritable(fd,True)
        return fd
    except BaseException:os.close(fd);raise
def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument("--root",required=True);ap.add_argument("args",nargs=argparse.REMAINDER);ns=ap.parse_args()
    if os.getuid()==0:ap.error("regular user required")
    root=P(ns.root).resolve();fd=shared_lock(root)
    try:
        slot=b.active(root);args=ns.args
        if args and args[0]=="--":args=args[1:]
        if args==["--media-diagnostics"]:
            diagnostic=slot/"photon_diagnostics.py"
            if not diagnostic.is_file():raise ValueError("active bundle lacks Photon diagnostics")
            os.execv(sys.executable,[sys.executable,"-B","-E","-s",str(diagnostic)])
        if args==["--bundle-status"]:
            print(json.dumps(b.pointer(root),sort_keys=True));return
        if args and args[0] in ("--calibrate-text","--calibration-status","--calibrated-launch"):
            if not all((slot/n).is_file() for n in b.CALIBRATION):raise ValueError("active bundle lacks calibration tools")
            mode={"--calibrate-text":"calibrate","--calibration-status":"status","--calibrated-launch":"launch"}[args[0]]
            os.execv(sys.executable,[sys.executable,"-B","-E","-s",str(slot/"calibrate.py"),"--binary",str(slot/"aether"),"--receipt",str(root/"calibration.json"),"--report",str(root/"calibration-results.json"),mode,*args[1:]])
        if any(x in ("--apply-staged","--recover-update","--update-channel","--update-status") for x in args):raise ValueError("flat-layout updater cannot operate on immutable bundle")
        os.execv(str(slot/"aether"),[str(slot/"aether"),*args])
    finally:os.close(fd)
if __name__=="__main__":main()
