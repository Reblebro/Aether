#!/usr/bin/env python3
"""Run frozen historical binaries under a pinned benchmark, then audit all pairs."""
import argparse
import hashlib
import json
import pathlib
import runpy
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tests'))
from swarm_w3_text_analysis import analyze, number, weighted_cpu

HARNESS_BLOB = '1df1185fbe53b8c94bfab32e0339663c24012010'
FIXTURE = 'a8d21adc99a4bf19d30b994cbb6746d13a229fbd6d212c6a10762554f9804186'
BINARIES = {
    'Aether baseline': 'f0dbd546f9852669b3a0b3b5c70b66f39b2295af4955c49f4e514f1cb47cdad9',
    'Aether': '0d319b4a3e87835a2be683b2853fa86d5f14cd4cf1115e1d75c9f831f449e55b',
}
SIZES = [30, 1500, 5000]


def verify(path, expected, git_blob=False):
    data = path.read_bytes()
    digest = (hashlib.sha1(b'blob %d\0' % len(data) + data).hexdigest()
              if git_blob else hashlib.sha256(data).hexdigest())
    if digest != expected:
        raise ValueError(f'identity mismatch: {path.name}')


def repair_profile_flag(source):
    """Correct the frozen harness's boolean/path collision; reject changed preimages."""
    old = 'def trial(server,label,binary,count,repeat,software=False,use_scope=False,profile=False):'
    new = old.replace('profile=False', 'profile_requested=False')
    condition = 'if profile and phase=="scroll" and perf is None and loc is not None and label.startswith("Aether"):'
    if source.count(old) != 1 or source.count(condition) != 1:
        raise ValueError('unexpected frozen profiling preimage')
    corrected = source.replace(old, new).replace(condition, condition.replace('if profile and', 'if profile_requested and'))
    compile(corrected, '<corrected benchmark>', 'exec')
    return corrected


def guard(attempts, event, args):
    if event == 'subprocess.Popen' and pathlib.Path(args[0]).name == 'perf':
        attempts.append('perf')
        raise RuntimeError('profiling forbidden in speed trial')


def audit(report):
    config = report['configuration']
    if report['provenance']['binary_sha256'] != BINARIES or report['provenance']['fixture_sha256'] != FIXTURE:
        raise ValueError('unexpected binary or fixture identity')
    if config['messages'] != SIZES or config['repeats'] != 5 or config['aether_software_policy'] is not True:
        raise ValueError('unexpected workload')
    expected = [(n, i, arm) for n in SIZES for i in range(1, 6)
                for arm in (['Aether', 'Aether baseline'] if i % 2 else ['Aether baseline', 'Aether'])]
    actual = [(t['messages'], t['trial'], t['browser']) for t in report['trials']]
    if actual != expected:
        raise ValueError('missing or non-alternating trial sequence')
    result = analyze(report, 'Aether baseline', 'Aether')
    failures = []
    for t in report['trials']:
        ident = [t['messages'], t['trial'], t['browser']]
        reasons = []
        if t.get('launch_flags') != ['--software-rendering', '--open']:
            reasons.append('unexpected renderer flags')
        for phase in ('idle', 'scroll'):
            samples = [s for s in t.get('samples', []) if s['phase'] == phase]
            if len(samples) < 5 or any(not number(s.get('pss_mib')) or s.get('missing_pss') != 0 for s in samples):
                reasons.append(phase + ' incomplete PSS')
            cpu = t.get(phase + '_cpu_percent_one_core_covered_cpu_seconds')
            wall = t.get(phase + '_cpu_percent_one_core_covered_wall_seconds')
            if not number(cpu) or not number(wall) or wall < (6 if phase == 'idle' else 3.5):
                reasons.append(phase + ' incomplete CPU coverage')
        if weighted_cpu(t) is None or not number(t.get('observer_cpu_seconds')):
            reasons.append('missing weighted CPU or observer cost')
        frames = t.get('done', {}).get('frames_ms', [])
        if len(frames) < 2 or not all(number(x) for x in frames):
            reasons.append('invalid frames')
        if reasons:
            failures.append({'trial': ident, 'reasons': reasons})
    result['coverage_failures'] = failures
    result['clean_gate'] = not failures and all(s['valid_pairs'] == 5 and all(m['valid_pairs'] == 5 for m in s['metrics'].values()) for s in result['sizes'].values())
    return result


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--harness', type=pathlib.Path, required=True)
    p.add_argument('--baseline', type=pathlib.Path, required=True)
    p.add_argument('--candidate', type=pathlib.Path, required=True)
    p.add_argument('--output', type=pathlib.Path, required=True)
    a = p.parse_args()
    verify(a.harness, HARNESS_BLOB, True)
    verify(a.harness.with_name('photon-competitive-fixture.html'), FIXTURE)
    verify(a.baseline, BINARIES['Aether baseline'])
    verify(a.candidate, BINARIES['Aether'])
    attempts = []
    sys.addaudithook(lambda event, args: guard(attempts, event, args))
    sys.argv = [str(a.harness), '--aether', str(a.candidate.resolve()), '--baseline', str(a.baseline.resolve()), '--aether-only', '--aether-software', '--baseline-software', '--repeats', '5', '--sizes', *map(str, SIZES), '--output', str(a.output.resolve())]
    code = 0
    source = repair_profile_flag(a.harness.read_text())
    corrected_sha = hashlib.sha256(source.encode('utf-8')).hexdigest()
    with tempfile.TemporaryDirectory(prefix='aether-w3-harness-') as tmp:
        patched = pathlib.Path(tmp) / a.harness.name
        patched.write_text(source, encoding='utf-8')
        patched.with_name('photon-competitive-fixture.html').write_bytes(a.harness.with_name('photon-competitive-fixture.html').read_bytes())
        try:
            runpy.run_path(str(patched), run_name='__main__')
        except SystemExit as exc:
            code = exc.code
    raw = json.loads(a.output.read_text())
    raw['harness_provenance'] = {'frozen_git_blob': HARNESS_BLOB, 'executed_sha256': corrected_sha,
                                 'repair': 'separate profile_requested boolean from isolated profile path'}
    a.output.write_text(json.dumps(raw, indent=2, allow_nan=False) + '\n')
    result = audit(raw)
    result['harness_provenance'] = raw['harness_provenance']
    result['profiling_attempts'] = len(attempts)
    result['clean_gate'] = result['clean_gate'] and not attempts and code == 0
    a.output.with_name('vector-audit.json').write_text(json.dumps(result, indent=2, allow_nan=False) + '\n')
    print('VECTOR_CLEAN_GATE', result['clean_gate'], flush=True)
    return 0 if result['clean_gate'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
