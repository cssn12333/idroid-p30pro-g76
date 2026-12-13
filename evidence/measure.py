# SPDX-License-Identifier: GPL-3.0-or-later
"""Count Android presents inside the four-swipe windows. Python 3.9+ standard library."""
import csv
from pathlib import Path
from statistics import median

base = Path(__file__).resolve().parent
rows = []
for mode, prefix in [('CPU', 'cpu'), ('PanVK panel copy', 'g4'), ('PanVK direct', 'g5')]:
    total, duration, gaps = 0, 0, []
    for path in sorted(base.glob(prefix+'t*.sf')):
        raw = [line.split() for line in path.read_text(encoding='utf-8-sig').splitlines() if line.strip()]
        # A completed run has five uptime markers, the display period, then SF latency records.
        if len(raw) <= 6 or len(raw[5]) != 1 or any(len(m)!=2 for m in raw[:5]):
            assert path.stem == 'g5t3'
            print(path.stem, 'INCOMPLETE: ANR, excluded from FPS')
            continue
        start, end = (round(float(raw[j][0])*1e9) for j in (0,4))
        times = sorted({int(f[1]) for f in raw[6:] if len(f)==3 and start<=int(f[1])<end})
        assert 1 < len(times) < 127 and end>start
        intervals = [(b-a)/1e6 for a,b in zip(times, times[1:])]
        ms = (end-start)/1e6
        rows.append([mode,path.stem,len(times),ms,round(1000*len(times)/ms,2),
                     round(median(intervals),2),round(max(intervals),2)])
        print(rows[-1])
        total += len(times)
        duration += ms
        gaps.extend(intervals)
    rows.append([mode,'all completed',total,duration,round(1000*total/duration,2),
                 round(median(gaps),2),round(max(gaps),2)])
    print(rows[-1])
with (base/'results.csv').open('w', encoding='utf-8', newline='') as f:
    w=csv.writer(f)
    w.writerow(['mode','run','presents','duration_ms','fps','median_gap_ms','max_gap_ms'])
    w.writerows(rows)
