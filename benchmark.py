#!/usr/bin/env python3
"""Opt-in Linux process-session PSS/CPU benchmark. No background service."""
import argparse, os, pathlib, shutil, signal, subprocess, tempfile, time, json, statistics

def sample(sid):
    found={}; pss=0; missing=0
    for p in pathlib.Path('/proc').iterdir():
        if not p.name.isdigit(): continue
        try:
            stat=(p/'stat').read_text().rsplit(')',1)[1].split()
            if int(stat[3])!=sid: continue
            found[(int(p.name),int(stat[19]))]=int(stat[11])+int(stat[12])
            try:
                pss+=next(int(line.split()[1]) for line in (p/'smaps_rollup').read_text().splitlines() if line.startswith('Pss:'))
            except (OSError,StopIteration): missing+=1
        except (OSError,ValueError,IndexError): pass
    return found,pss,missing

def measure(command, seconds, warmup, env):
    p=subprocess.Popen(command,env=env,start_new_session=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    try:
        time.sleep(warmup)
        if p.poll() is not None: raise RuntimeError(f'Browser exited with code {p.returncode}')
        previous,_,_=sample(p.pid); start=time.monotonic(); last=start; ticks=0; memory=[]; counts=[]; missing=0; complete=True
        while time.monotonic()-start<seconds:
            time.sleep(min(1,max(0,seconds-(time.monotonic()-start))))
            if p.poll() is not None: raise RuntimeError('Browser exited during measurement')
            now,pss,miss=sample(p.pid); last=time.monotonic(); missing+=miss
            if set(previous)-set(now): complete=False
            ticks+=sum(max(0,t-previous.get(k,0)) for k,t in now.items());previous=now
            if not miss and now: memory.append(pss/1024)
            counts.append(len(now))
        return {'command':command[0], 'sample_seconds':round(last-start,2), 'mean_pss_mib':round(statistics.mean(memory),2) if memory else None,'peak_pss_mib':round(max(memory),2) if memory else None,'mean_cpu_percent_one_core':round(100*ticks/os.sysconf('SC_CLK_TCK')/(last-start),3),'max_processes_in_session':max(counts,default=0),'missing_pss_samples':missing,'cpu_complete_for_observed_processes':complete}
    finally:
        try: os.killpg(p.pid,signal.SIGTERM)
        except ProcessLookupError: pass
        try: p.wait(5)
        except subprocess.TimeoutExpired:
            try: os.killpg(p.pid,signal.SIGKILL)
            except ProcessLookupError: pass
            p.wait()

def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--seconds',type=int,default=30);ap.add_argument('--warmup',type=int,default=8);ap.add_argument('--page',help='Same HTTP(S) page for each browser; omit for native blank shell only');ap.add_argument('--aether','--seth',dest='seth',default=str(pathlib.Path.home()/'.local/bin/aether'));ap.add_argument('--dormant',type=int,default=0,help='Synthetic dormant tab count (no network)');ap.add_argument('--compare',action='store_true',help='Include installed Firefox and Chromium using isolated profiles; requires --page');args=ap.parse_args()
    if not 2<=args.seconds<=3600 or not 1<=args.warmup<=300: ap.error('invalid timing')
    if not 0<=args.dormant<500: ap.error('dormant count must be 0–499')
    if args.dormant and (args.page or args.compare): ap.error('dormant workload cannot be combined with live pages')
    if args.compare and not args.page: ap.error('comparison requires a common --page URL')
    if args.page and not args.page.startswith(('http://','https://')): ap.error('page must be HTTP(S) URL')
    with tempfile.TemporaryDirectory(prefix='seth-bench-') as temp:
        env=os.environ.copy();env.update(XDG_DATA_HOME=temp+'/data',XDG_CACHE_HOME=temp+'/cache',XDG_STATE_HOME=temp+'/state',XDG_CONFIG_HOME=temp+'/config')
        result=[];cmd=[args.seth]+(['--open',args.page] if args.page else [])+(['--dormant',str(args.dormant)] if args.dormant else [])
        commands=[cmd]
        if args.compare:
            firefox=shutil.which('firefox');chrome=shutil.which('chromium') or shutil.which('chromium-browser')
            if firefox:
                os.mkdir(temp+'/firefox');commands.append([firefox,'--no-remote','--profile',temp+'/firefox',args.page])
            if chrome:commands.append([chrome,'--user-data-dir='+temp+'/chromium','--no-first-run','--no-default-browser-check',args.page])
        for cmd in commands:
            try: result.append(measure(cmd,args.seconds,args.warmup,env))
            except (OSError,RuntimeError) as e: result.append({'command':cmd[0],'error':str(e)})
        print(json.dumps({'workload':args.page or f'native blank shell + {args.dormant} dormant tabs','warmup_seconds':args.warmup,'results':result,'limits':'Linux process session only; detached subprocesses may be omitted. CPU is % of one core, not watts. Verify each page loaded visually; this tool does not measure load latency or GPU energy.'},indent=2))
if __name__=='__main__':main()
