"""Regenerate the two GitHub figures from run.sh output using Python 3.9+."""
from pathlib import Path
import re
from statistics import median
import sys

raw = Path(sys.argv[1])
variants = ("vector", "map")
colors = ("#08796c", "#4259b5")


def read(kind, label):
    return (raw / f"{kind}-{label}.txt").read_text()


def throughput(kind):
    runs = [read(kind, i) for i in range(1, 4)]
    return median(float(re.search(r"([\d.]+) M msgs/s", run)[1]) for run in runs)


def latency(kind):
    text = read(kind, "latency").replace(",", "")
    blocks = re.split(r"Message Type: (\w)|Overall Results", text)
    rows = {}
    for name, block in zip(blocks[1::2], blocks[2::2]):
        rows[name or "all"] = {p: int(t) for p, t in re.findall(r"(p[\d.]+|max)\s+(\d+) ns", block)}
    return rows


def label(x, y, text, size=17, fill="#172942", weight=400, anchor="start"):
    return (f'<text x="{x}" y="{y}" fill="{fill}" font-size="{size}" '
            f'font-weight="{weight}" text-anchor="{anchor}">{text}</text>')


def chart(name, title, subtitle, rows):
    height = 106 + 79 * len(rows)
    svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="920" height="{height}" '
           f'viewBox="0 0 920 {height}" font-family="DejaVu Sans, sans-serif">',
           f'<title>{title}</title><desc>{subtitle}</desc>',
           '<rect width="100%" height="100%" rx="12" fill="#f5f8fc"/>',
           label(26, 35, title, 23, weight=700),
           label(26, 64, subtitle, 15, "#49617c")]
    for i, (kind, color) in enumerate(zip(variants, colors)):
        x = 695 + 110*i
        svg += [f'<rect x="{x}" y="22" width="14" height="14" rx="3" fill="{color}"/>',
                label(x+21, 35, kind.capitalize(), 16, color, 700)]
    for i, (metric, values, scale, unit) in enumerate(rows):
        y = 83 + 79*i
        svg.append(label(26, y+33, metric, 17, weight=700))
        for j, (v, color) in enumerate(zip(values, colors)):
            top = y + 29*j
            width = 535*v/scale
            svg += [f'<rect x="205" y="{top}" width="{width:.2f}" height="21" rx="3" fill="{color}"/>',
                    label(216+width, top+16, f"{v:,} {unit}", 16, color, 700)]
    svg.append('</svg>')
    (raw.parent / f"{name}.svg").write_text("\n".join(svg) + "\n")


rates = [throughput(k) for k in variants]
times = [latency(k) for k in variants]
p99 = [t["all"]["p99"] for t in times]
chart("comparison", "Full-session performance", "Three throughput runs per book  /  Separate dispatch timing run",
      [("Throughput", rates, max(rates), "M msg/s"), ("p99 latency", p99, max(p99), "ns")])

events = {"A": "Add", "D": "Delete", "X": "Cancel", "U": "Replace", "E": "Execute", "C": "Exec. at price"}
scale = max(t[code]["p99"] for t in times for code in events)
chart("events", "Dispatch latency by event", "99th percentile in nanoseconds  /  Shared scale across all events",
      [(f"{code}   {name}", [t[code]["p99"] for t in times], scale, "ns") for code, name in events.items()])
