#!/usr/bin/env python3
import argparse,hashlib,json,pathlib,re,shutil,subprocess,sys
P=pathlib.Path;ROOT=P(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT))
import managed_bundle as b
def package(source,binary,out,commit,tag):
    if not re.fullmatch(r"[0-9a-f]{40}",commit):raise ValueError("exact source commit required")
    out.mkdir(mode=0o700)
    for name,mode in b.PHOTON.items():
        dst=out/name
        if name=="aether":shutil.copyfile(binary,dst)
        elif name=="launcher":dst.write_text('#!/bin/sh\nexec "$HOME/.local/bin/aether-photon" "$@"\n')
        else:shutil.copyfile((source/"tools"/name) if name in b.CALIBRATION or name=="photon_diagnostics.py" else source/name,dst)
        dst.chmod(mode)
    data={"schema":2,"commit":commit,"tag":tag,"files":{n:{"size":(out/n).stat().st_size,"sha256":b.sha(out/n)} for n in b.PHOTON}}
    raw=(json.dumps(data,sort_keys=True,indent=2)+"\n").encode()
    (out/"manifest.json").write_bytes(raw);(out/"manifest.json").chmod(0o600)
    digest=hashlib.sha256(raw).hexdigest();b.verify(out,digest);return digest
def main():
    ap=argparse.ArgumentParser();ap.add_argument("--binary",required=True);ap.add_argument("--out",required=True);ap.add_argument("--commit",required=True);args=ap.parse_args()
    current=subprocess.check_output(["git","-C",str(ROOT),"rev-parse","HEAD"],text=True).strip()
    if current!=args.commit:ap.error("checkout commit mismatch")
    print(package(ROOT,P(args.binary),P(args.out),current,"v"+(ROOT/"VERSION").read_text().strip()+"-preview.1"))
if __name__=="__main__":main()
