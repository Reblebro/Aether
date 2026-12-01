#!/usr/bin/env python3
"""Local-only inventory. Capability is not active WebKit decode evidence."""
import argparse,json,os,pathlib,platform,re,subprocess
P=pathlib.Path
FACTORIES=("vah264dec","vah264lpdec","vavp9dec","vaav1dec","vaapih264dec","vaapivp9dec","avdec_h264","avdec_vp9","avdec_av1","dav1ddec","vp9dec","av1dec","glimagesink","ximagesink","waylandsink")
def command(args,timeout=8):
    try:
        proc=subprocess.run(args,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,text=True,timeout=timeout,check=False)
        return proc.stdout if proc.returncode==0 else None
    except (OSError,subprocess.SubprocessError):return None
def safe_lines(text,prefixes):
    if not text:return []
    return [x.strip()[:240] for x in text.splitlines() if x.strip().startswith(prefixes) and not any(c in x for c in ("\\","/home/","/dev/","/tmp/"))][:32]
def va_profiles(text):
    if not text:return []
    return sorted(set((a,b) for a,b in re.findall(r"\b(VAProfile[A-Za-z0-9_]+)\s*:\s*(VAEntrypoint[A-Za-z0-9_]+)",text)))[:128]
def drm_inventory(sysroot=P("/sys/class/drm")):
    out=[]
    for card in sorted(sysroot.glob("card[0-9]*")):
        if not re.fullmatch(r"card\d+",card.name):continue
        try:
            dev=card/"device"
            vendor=(dev/"vendor").read_text().strip();device=(dev/"device").read_text().strip()
            if not all(re.fullmatch(r"0x[0-9a-fA-F]{4}",s) for s in (vendor,device)):continue
            driver=(dev/"driver").resolve().name if (dev/"driver").exists() else None
            if driver and not re.fullmatch(r"[A-Za-z0-9_-]{1,32}",driver):driver=None
            out.append({"vendor":vendor,"device":device,"driver":driver})
        except OSError:continue
    return out
def inventory():
    gl=command(["glxinfo","-B"])
    va=command(["vainfo"])
    return {"schema":1,"platform":platform.system(),"machine":platform.machine(),"kernel":platform.release(),
        "logical_cpus":os.cpu_count(),"affinity_cpus":len(os.sched_getaffinity(0)) if hasattr(os,"sched_getaffinity") else None,
        "display_backend":("wayland" if os.environ.get("WAYLAND_DISPLAY") else "x11" if os.environ.get("DISPLAY") else "none"),
        "drm":drm_inventory(),"glx_context_evidence":safe_lines(gl,("OpenGL vendor string:","OpenGL renderer string:","OpenGL version string:","direct rendering:")),
        "webkit_package":(command(["dpkg-query","-W","-f="+chr(36)+"{Version}","libwebkit2gtk-4.1-0"]) or "").strip()[:80] or None,
        "gstreamer":safe_lines(command(["gst-inspect-1.0","--version"]),("gst-inspect-1.0 version","GStreamer ")),
        "vaapi_profiles":va_profiles(va),"vaapi_probe":"available" if va is not None else "unavailable",
        "factory_available":{x:command(["gst-inspect-1.0",x]) is not None for x in FACTORIES},
        "active_webkit_decoder":None,"actual_gpu_work":None,"energy":None,"audio_output":None,
        "scope":"Local inventory, not active decoder, GPU work, or energy evidence. No URL, account, profile, display address, raw driver log or machine identifier."}
def main():
    argparse.ArgumentParser(description=__doc__).parse_args()
    if os.getuid()==0:raise SystemExit("Run as ordinary user")
    print(json.dumps(inventory(),indent=2))
if __name__=="__main__":main()
