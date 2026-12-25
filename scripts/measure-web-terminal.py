"""Summarise two idle Ctrl-] s snapshots surrounding a timed terminal workload."""

import argparse
import re
from pathlib import Path


def snapshots(log):
    result = []
    for line in log.splitlines():
        match = re.search(r"\[(webcompression|webframes|webperf)\](.*)", line)
        if not match:
            continue
        section, fields = match.groups()
        if section == "webcompression":
            result.append({})
        if result:
            result[-1].update((key, int(value)) for key, value in
                              re.findall(r"([a-z_]+)=(\d+)", fields))
    if len(result) != 2:
        raise ValueError("Supply exactly two status reports from the same boot")
    return result


def summary(log, seconds):
    start, end = snapshots(log)

    def delta(key):
        return (end[key] - start[key]) % (1 << 32)

    raw = delta("raw")
    total = delta("total")
    attempts = delta("attempts")
    if not raw or not total or not 1 <= raw / total <= 1024:
        raise ValueError("No usable output interval. Check for resets or incomplete reports")
    bins = ("small", "medium", "large", "near", "full")
    if (sum(delta(key) for key in bins) != total or not 0 < delta("wire") <= raw or
            delta("frames") + delta("fallbacks") != attempts or
            attempts + delta("small") != total or
            delta("fallback_us") > delta("compression_us")):
        raise ValueError("Inconsistent counters. Take both reports with output drained")
    yield f"Output {raw} bytes in {total} frames, {raw / total:.1f} bytes/frame"
    if seconds is not None:
        yield f"Throughput {raw / seconds / 1024:.2f} KiB/s"
    yield f"Full frames {delta('full') / total:.1%}, under 256 bytes {delta('small') / total:.1%}"
    yield f"Payload saved {1 - delta('wire') / raw:.1%}, compressor {delta('compression_us') * 1024 / raw:.1f} us/KiB"
    yield f"Attempts {attempts}, fallbacks {delta('fallbacks')}, TCP blocks {delta('would_block')}"
    yield f"Compression time {delta('compression_us')} us including {delta('fallback_us')} us on fallbacks"
    yield f"Poll gap peak since boot {start['poll_gap_max_us']} -> {end['poll_gap_max_us']} us"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--seconds", type=float, help="Elapsed workload time excluding status reports")
    args = parser.parse_args()
    if args.seconds is not None and not 0 < args.seconds < float("inf"):
        parser.error("Elapsed seconds must be finite and positive")
    try:
        print(*summary(args.log.read_text(errors="replace"), args.seconds), sep="\n")
    except (KeyError, ValueError, OSError) as exc:
        parser.error(f"Check status log and counters ({exc})")


if __name__ == "__main__":
    main()
