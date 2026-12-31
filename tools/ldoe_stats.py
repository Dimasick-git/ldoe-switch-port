"""Summarize the latest run without emitting account, path or web data."""
from collections import Counter
from pathlib import Path
import sys, re

def report(path):
    data = Path(path).read_bytes().decode("utf8", errors="replace")
    run = data.rsplit("[boot] === ldoe_nx ",1)[-1]
    print("revision", re.match(r"r\d+",run)[0] if re.match(r"r\d+",run) else "?")
    complete = False
    times = Counter()
    frame = time = 0
    io_ms = largest_gap = 0
    waits = Counter()
    durations = Counter()
    window_ms = None
    for line in run.splitlines():
        if m:=re.search(r"^\[load\] t=(\d+) ms frame=(-?\d+)",line):
            previous = time
            time,frame=map(int,m.groups())
            largest_gap = max(largest_gap, time - previous)
            if io:=re.search(r" io_ms=(\d+)", line):
                io_ms = int(io[1])
        if line.startswith("[frame]"):
            duration = re.match(r"^\[frame\] (\d+(?:\.\d+)?) ", line)
            window_ms = float(duration[1])*1000 if duration else None
        if line.startswith("[wait-source]") and window_ms is not None:
            if wait:=re.search(r" futex=(\d+(?:\.\d+)?)ms", line):
                phase = "post" if complete else "pre"
                waits[phase] += float(wait[1])
                durations[phase] += window_ms
            window_ms = None
        if "LoadCompleted>k__BackingField => 1" in line and not complete:
            complete=True
            print("loader flag after",time,"ms at or after frame",frame)
        if line.startswith(("[attack]", "[prefix]", "[cpu] allowed_mask=","[gpu-work]", "[gpu-alloc]","[loc] writes=")):
            print(line[:140])
        if m:=re.search(r"^\[perf\] present=([\d.]+) FPS.*? n=(\d+)",line):
            fps,n=m.groups()
            times["post" if complete else "pre"]+=int(n)
    print("sampled frames",dict(times),"last mark",time,"ms")
    print("read io_ms",io_ms,"largest load marker gap_ms",largest_gap)
    for phase, duration in durations.items():
        print(f"{phase} main futex {waits[phase]/1000:.2f}s in {duration/1000:.1f}s of sampled windows")
    for key in ("[audio-meter]","[cpu-system]","[perf]","[wait-source]","[load] t="):
        print(next((l[:170] for l in reversed(run.splitlines()) if l.startswith(key)),""))
if __name__=="__main__":
    for path in sys.argv[1:]:
        report(path)
