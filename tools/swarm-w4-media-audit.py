#!/usr/bin/env python3
"""Fail-closed playback receipt audit; no causal speed claims from unpaired runs."""
import argparse
from fractions import Fraction
import hashlib
import json
import math
from pathlib import Path
import statistics
import zipfile

QUALITIES = {'720p30': (1280, 720, 30), '1080p30': (1920, 1080, 30), '1080p60': (1920, 1080, 60)}
PAGES = {'media', 'document', 'conversation', 'application', 'search'}


def number(x):
    return type(x) in (int, float) and math.isfinite(x)


def audit(report, version, quality):
    errors = []
    summaries = []
    def check(condition, label):
        if not condition:
            errors.append(label)
    w, h, fps = QUALITIES[quality]
    check(report.get('aether') == version, 'wrong browser version')
    streams = report.get('fixtures', {}).get(quality, {}).get('streams', [])
    video = [s for s in streams if s.get('codec_type') == 'video']
    audio = [s for s in streams if s.get('codec_type') == 'audio']
    check(len(video) == 1 and video[0].get('codec_name') == 'h264' and
          (video[0].get('width'), video[0].get('height')) == (w, h) and
          video[0].get('avg_frame_rate') == str(Fraction(fps, 1)) + '/1', 'fixture video mismatch')
    check(len(audio) == 1 and audio[0].get('codec_name') == 'aac', 'fixture audio mismatch')
    trials = report.get('trials', [])
    check(len(trials) == 2 and {t.get('mixed_text_tab') for t in trials} == {True, False}, 'missing/duplicate policy modes')
    for t in trials:
        prefix = quality + (' mixed' if t.get('mixed_text_tab') else ' default')
        check(t.get('quality') == quality and t.get('status') == 'passed' and t.get('software_compositing') is False, prefix + ': bad trial')
        check(t.get('loaded_tabs') == 5 and set(t.get('ready_pages', [])) == PAGES and set(t.get('visible_pages_seen', [])) == PAGES and t.get('switch_commands') == 50, prefix + ': five-tab coverage missing')
        start, end = t.get('foreground_start', {}), t.get('foreground_end', {})
        for r in (start, end):
            check(r.get('visible') == 'visible' and r.get('paused') is False and r.get('error') is None and (r.get('width'), r.get('height')) == (w, h), prefix + ': presentation witness mismatch')
        keys = ('wall', 'time', 'frames', 'dropped')
        if all(number(r.get(k)) for r in (start, end) for k in keys):
            elapsed, progress, frames, drops = (end[k] - start[k] for k in keys)
            check(elapsed >= 58 and progress >= 58 and .95 <= progress / elapsed <= 1.05 if elapsed > 0 else False, prefix + ': playback clock mismatch')
            check(frames > 0 and progress > 0 and .95 <= frames / (progress * fps) <= 1.05 if progress > 0 else False, prefix + ': delivered frame rate mismatch')
            check(frames > 0 and 0 <= drops / frames < .01 if frames > 0 else False, prefix + ': dropped-frame budget')
            check(number(t.get('dropped_fraction')) and frames > 0 and abs(t['dropped_fraction'] - drops / frames) < 1e-9, prefix + ': inconsistent drops')
        else:
            frames = drops = progress = None
            check(False, prefix + ': missing counters')
        bg = t.get('background_progress_seconds')
        check(number(bg) and bg >= 5, prefix + ': background playback missing')
        receipts = t.get('receipts', [])
        check(any(r.get('kind') == 'playing' and r.get('page') == 'media' for r in receipts) and not any(r.get('kind') in ('error', 'play-error') or r.get('error') is not None for r in receipts), prefix + ': missing playing or media error')
        rows = [r for r in t.get('samples', []) if r.get('phase') == 'foreground_video']
        cpu = [r['cpu_one_core'] for r in rows if number(r.get('cpu_one_core')) and r['cpu_one_core'] >= 0]
        pss = [r['pss_mib'] for r in rows if r.get('missing_pss') == 0 and number(r.get('pss_mib')) and r['pss_mib'] > 0]
        check(len(rows) >= 45 and len(cpu) >= .8 * len(rows) and len(pss) >= .8 * len(rows), prefix + ': insufficient complete measurement samples')
        summaries.append(dict(mode=prefix, frames=frames, drops=drops, playback_seconds=progress,
                              cpu_median=statistics.median(cpu) if cpu else None, cpu_samples=len(cpu),
                              pss_median_mib=statistics.median(pss) if pss else None, pss_samples=len(pss), total_samples=len(rows)))
    return dict(status='passed' if not errors else 'failed', quality=quality, version=version,
                errors=errors, trials=summaries, scope='functional hosted playback receipt, not exact binary identity, actual decoder selection, hardware/power, or paired performance')


def read_archive(path, expected_digest):
    with path.open('rb') as f:
        digest = hashlib.file_digest(f, 'sha256').hexdigest()
    if digest != expected_digest.lower():
        raise ValueError('archive digest mismatch')
    with zipfile.ZipFile(path) as z:
        info = z.getinfo('weightless-media.json')
        if info.file_size > 16 * 1024 * 1024:
            raise ValueError('receipt too large')
        return json.loads(z.read(info))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('archive', type=Path)
    p.add_argument('--sha256', required=True)
    p.add_argument('--version', required=True)
    p.add_argument('--quality', required=True, choices=QUALITIES)
    a = p.parse_args()
    try:
        report = audit(read_archive(a.archive, a.sha256), a.version, a.quality)
    except (OSError, ValueError, KeyError, TypeError, zipfile.BadZipFile) as exc:
        report = dict(status='failed', errors=[str(exc)])
    print(json.dumps(report, indent=2))
    return int(report['status'] != 'passed')


if __name__ == '__main__':
    raise SystemExit(main())
