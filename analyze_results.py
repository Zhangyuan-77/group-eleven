#!/usr/bin/env python3
"""
analyze_results.py - parse fio logs, summarize scheduler data, and draw charts
Usage: python3 analyze_results.py
"""
import os
import re
import csv
import glob

try:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
except ImportError:
    plt = None


def parse_fio_log(path):
    """Extract bandwidth and IOPS from a fio log"""
    text = open(path, encoding="utf-8", errors="ignore").read()
    bw = iops = None
    m = re.search(r"bw=\s*([\d.]+)\s*([KMG]?i?B/s)", text)
    if m:
        val, unit = float(m.group(1)), m.group(2)
        mult = {
            "B/s": 1 / 1024, "KB/s": 1, "MB/s": 1024, "GB/s": 1048576,
            "KiB/s": 1, "MiB/s": 1024, "GiB/s": 1048576,
        }.get(unit, 1)
        bw = val * mult  # normalize to KB/s
    m = re.search(r"iops=\s*([\d.]+)", text)
    if m:
        iops = float(m.group(1))
    return bw, iops


def main():
    rows = []
    for log in sorted(glob.glob("results/*.log")):
        name = os.path.basename(log)[:-4]          # e.g. mq-deadline_randread
        bw, iops = parse_fio_log(log)
        if bw is None and iops is None:
            continue
        rows.append((name, bw, iops))

    if not rows:
        print("No valid results/*.log found. Please run fio_test.sh first.")
        return

    with open("summary.csv", "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["case", "bandwidth_KBps", "iops"])
        for r in rows:
            w.writerow([r[0], round(r[1], 1) if r[1] else "", round(r[2], 1) if r[2] else ""])
    print("Generated summary.csv")
    print(f"{'case':<28}{'BW(KB/s)':>12}{'IOPS':>12}")
    for name, bw, iops in rows:
        print(f"{name:<28}{(round(bw,1) if bw else '-'):>12}{(round(iops,1) if iops else '-'):>12}")

    if not plt:
        print("matplotlib not installed, skipping chart")
        return

    names = [r[0] for r in rows]
    bws = [r[1] or 0 for r in rows]
    plt.figure(figsize=(12, 6))
    plt.bar(names, bws, color="#3B82F6")
    plt.ylabel("Bandwidth (KB/s)")
    plt.title("I/O Scheduler Comparison (higher is better)")
    plt.xticks(rotation=30, ha="right")
    plt.tight_layout()
    plt.savefig("scheduler_compare.png", dpi=150)
    print("Generated scheduler_compare.png")


if __name__ == "__main__":
    main()
