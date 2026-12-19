#!/usr/bin/env python3
"""Turn benchmarks/data/*/results_*.txt into data/summary.csv and images/*.png.

Throughput everywhere is the document size in bytes divided by the median
time; higher is better.  Write throughput uses each library's own output size.
Needs matplotlib.
"""
import csv
import re
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

ROOT = Path(__file__).resolve().parent
DATA = ROOT / "data"
IMAGES = ROOT / "images"

# file suffix -> compiler label; serde is built by rustc
COMPILERS = {"gcc": "gcc 16.2", "clang": "clang 21.1", "serde": "rustc"}
# validated categorical slots 1-3 (light surface), one per compiler
COLORS = {"gcc 16.2": "#257de0", "clang 21.1": "#f47230", "rustc": "#00b894"}
TEXT, TEXT2, GRID = "#191919", "#666666", "#e5e5e5"

LIB_NAMES = {
    "daw": "daw_json_link from_json",
    "daws": "daw_json_link from_json_simd",
    "dawi": "daw_json_link json_array_range",
    "dawsi": "daw_json_link json_simd_array_range",
    "glz": "glaze",
    "sj": "simdjson on-demand",
    "nl": "nlohmann/json",
    "serde": "serde_json",
}
# find_tweet: daw/daws/glz/serde parse every status into a vector and search it; dawi/dawsi/sj stop at the match
FIND_NAMES = {**LIB_NAMES, "daw": "daw_json_link from_json + search", "daws": "daw_json_link from_json_simd + search",
              "glz": "glaze + search", "nl": "nlohmann/json DOM + search", "serde": "serde_json + search"}
WRITE_NAMES = {"daw": "daw_json_link to_json", "sj": "simdjson builder"}
DOC_SIZES = {}  # doc -> input bytes, from MB/s * us
DOCS = ["twitter", "citm", "canada"]  # the nativejson combined score
EXTRA_DOCS = ["cities", "apache"]  # same harness, charted on their own
FILES = {"twitter": "twitter.json", "citm": "citm_catalog.json", "canada": "canada.json",
         "cities": "cities.json", "apache": "apache_builds.json", "find_tweet": "find_tweet.json",
         "amazon": "amazon_cellphones.ndjson"}
AMAZON_THREADS = {}  # compiler -> thread count of its threaded rows, from "# amazon ... N threads"
THREAD_RE = re.compile(r"^# amazon\S* .*, (\d+) threads")


def amazon_names(threads):
    t = f"{threads} threads" if threads else "threads"
    return {"daw": "daw_json_link json_lines_range", "daws": "daw_json_link from_json_simd per line",
            "dawt": f"daw_json_link json_lines_range, {t}",
            "dawst": f"daw_json_link from_json_simd per line, {t}",
            "glz": "glaze per line", "nl": "nlohmann/json DOM per line",
            "sj": "simdjson iterate_many", "sjt": "simdjson iterate_many, threaded (2 threads)",
            "sjmt": f"simdjson slice_at, {t}", "serde": "serde_json StreamDeserializer"}

LINE = re.compile(
    r"^(\w+)\s+(\w+)\s+(parse|write|find)\s+([\d.]+) us min\s+([\d.]+) us med\s+(\d+) MB/s(?: \((\d+) B\))?")
ALINE = re.compile(r"^amazon_lines (\w+)\s+([\d.]+) ns/line min\s+([\d.]+) ns/line med")
ALINES_HEAD = re.compile(r"^# (\d+) B, (\d+) lines")
# amazon_lines: per-line breakdown, one thread (harness/amazon_lines)
ALINES_NAMES = {
    "split": "find the line ends only (string_view::find)",
    "daws": "daw from_json_simd per line, finding line ends",
    "daws_pre": "daw from_json_simd per line, line ends given",
    "daw_pre": "daw from_json per line, line ends given",
    "daw_lines": "daw json_lines_range",
    "sj": "simdjson iterate_many",
    "sj_pre": "simdjson iterate() per line, line ends given",
}
KLINE = re.compile(r"^kostya (\w+)\s+([\d.]+) ms min\s+([\d.]+) ms med\s+(\d+) MB/s")


def load():
    rows = []
    for f in sorted((DATA / "nativejson").glob("results_*.txt")):
        comp = COMPILERS[f.stem.split("_", 1)[1]]
        for line in f.read_text().splitlines():
            t = THREAD_RE.match(line)
            if t and int(t.group(1)) > 1:
                AMAZON_THREADS[comp] = int(t.group(1))
            m = LINE.match(line)
            if not m:
                continue
            doc, lib, op, mn, md, _mbs, out_bytes = m.groups()
            # simdjson is always built by gcc (static reflection); count it once
            if lib.startswith("sj") and comp != "gcc 16.2":
                continue
            # from_json_simd shares daw's writer: one write row
            if lib == "daws" and op == "write":
                continue
            md = float(md)
            if op in ("parse", "find"):
                size = round(float(_mbs) * md) if doc not in DOC_SIZES else DOC_SIZES[doc]
                DOC_SIZES.setdefault(doc, size)
            rows.append(dict(bench="nativejson" if doc in DOCS else doc, doc=doc, lib=lib, compiler=comp, op=op,
                             min_us=float(mn), median_us=md,
                             bytes=int(out_bytes) if out_bytes else None))
    for f in sorted((DATA / "kostya").glob("results_*.txt")):
        comp = COMPILERS[f.stem.split("_", 1)[1]]
        for line in f.read_text().splitlines():
            m = KLINE.match(line)
            if not m:
                continue
            lib, mn, md, mbs = m.groups()
            rows.append(dict(bench="kostya", doc="kostya", lib=lib, compiler=comp, op="parse",
                             min_us=round(float(mn) * 1e3, 1), median_us=round(float(md) * 1e3, 1),
                             bytes=round(float(mbs) * float(md) * 1e3)))
    for f in sorted((DATA / "amazon_lines").glob("results_*.txt")):
        comp = COMPILERS[f.stem.split("_", 1)[1]]
        size = lines = 0
        for line in f.read_text().splitlines():
            h = ALINES_HEAD.match(line)
            if h:
                size, lines = int(h.group(1)), int(h.group(2))
            m = ALINE.match(line)
            if not m:
                continue
            mode, mn, md = m.groups()
            # stored as the time for the whole document, like every other row; charted per line
            rows.append(dict(bench="amazon_lines", doc="amazon_lines", lib=mode, compiler=comp, op="parse",
                             min_us=float(mn) * lines / 1e3, median_us=float(md) * lines / 1e3, bytes=size,
                             ns_line=float(md)))
    # exact input sizes from the json files when they are around
    for doc, name in FILES.items():
        p = ROOT.parent / "test_data" / name
        if p.exists():
            DOC_SIZES[doc] = p.stat().st_size
            if doc == "amazon":
                # amazon_large: the file, then its lines without the header until >= 10 MiB
                body = p.stat().st_size - (p.read_bytes().index(b"\n") + 1)
                size = p.stat().st_size
                while size < 10 * 1024 * 1024:
                    size += body
                DOC_SIZES["amazon_large"] = size
    for r in rows:
        if r["bench"] not in ("kostya", "amazon_lines") and r["op"] in ("parse", "find"):
            r["bytes"] = DOC_SIZES[r["doc"]]
        r["gb_s"] = r["bytes"] / r["median_us"] / 1e3
    return rows


def hbar(ax, entries, title, unit="GB/s", fmt="{:.2f}", notes=None, better="higher", log=False):
    """entries: [(lib label, {compiler: value})], drawn top to bottom.
    notes: optional {(lib label, compiler): text} appended after the value.
    log: logarithmic value axis, for values spanning orders of magnitude."""
    comps = [c for c in COMPILERS.values() if any(c in v for _, v in entries)]
    bar_h, gap = 0.8 / max(1, max(len(v) for _, v in entries)), 0.2
    y, ticks, labels = 0.0, [], []
    vmax = max(x for _, v in entries for x in v.values())
    vmin = min(x for _, v in entries for x in v.values())
    # On a log axis the bars start at the left edge, and the labels sit a fixed ratio past the bar
    left = vmin / 2 if log else 0
    for lib, vals in entries:
        present = [c for c in comps if c in vals]
        top = y
        for c in present:
            v = vals[c]
            ax.barh(y + bar_h / 2, v - left, left=left, height=bar_h - 0.04, color=COLORS[c], edgecolor="white",
                    linewidth=0)
            label = fmt.format(v)
            if notes and (lib, c) in notes:
                label += "   " + notes[(lib, c)]
            ax.text(v * 1.08 if log else v + vmax * 0.01, y + bar_h / 2, label, va="center", ha="left", fontsize=8, color=TEXT)
            y += bar_h
        ticks.append((top + y) / 2)
        labels.append(lib)
        y += gap
    ax.set_yticks(ticks, labels, fontsize=9, color=TEXT)
    ax.invert_yaxis()
    if log:
        ax.set_xscale("log")
        ax.set_xlim(left, vmax * 4)
    else:
        ax.set_xlim(0, vmax * (1.75 if notes else 1.15))
    ax.set_xlabel(f"{unit} ({better} is better)", fontsize=9, color=TEXT2)
    ax.set_title(title, fontsize=11, color=TEXT, loc="left")
    ax.grid(axis="x", color=GRID, linewidth=0.8)
    ax.set_axisbelow(True)
    for s in ("top", "right", "left"):
        ax.spines[s].set_visible(False)
    ax.spines["bottom"].set_color(GRID)
    ax.tick_params(axis="x", colors=TEXT2, labelsize=8)
    ax.tick_params(axis="y", length=0)
    return comps


def legend(fig, comps):
    from matplotlib.patches import Patch
    fig.legend(handles=[Patch(color=COLORS[c], label=c) for c in comps], loc="upper right", bbox_to_anchor=(0.97, 1.0),
               ncol=len(comps), frameon=False, fontsize=9)


def grouped(rows, pred, value, write=False, names=None, ascending=False):
    """-> [(label, {compiler: value})], libraries ordered by best value, descending."""
    names = names or ({**LIB_NAMES, **WRITE_NAMES} if write else LIB_NAMES)
    by = {}
    for r in rows:
        if pred(r):
            by.setdefault(r["lib"], {})[r["compiler"]] = value(r)
    order = sorted(by, key=lambda k: -max(by[k].values()) if not ascending else min(by[k].values()))
    return [(names[k], by[k]) for k in order]


def save(fig, name):
    IMAGES.mkdir(exist_ok=True)
    fig.savefig(IMAGES / name, dpi=144, facecolor="white", bbox_inches="tight")
    plt.close(fig)


def combined(rows, op):
    # nativejson-benchmark style: total bytes of the three documents / total median time
    # -> entries, notes: total and per-document median times as text beside each bar
    tot, per_doc = {}, {}
    for r in rows:
        if r["bench"] == "nativejson" and r["op"] == op:
            t = tot.setdefault((r["lib"], r["compiler"]), [0.0, 0])
            t[0] += r["median_us"]
            t[1] += r["bytes"]
            per_doc.setdefault((r["lib"], r["compiler"]), {})[r["doc"]] = r["median_us"]
    done = {k for k in tot if len(per_doc[k]) == len(DOCS)}
    flat = [dict(lib=l, compiler=c, gb_s=b / us / 1e3) for (l, c), (us, b) in tot.items() if (l, c) in done]
    names = {**LIB_NAMES, **WRITE_NAMES} if op == "write" else LIB_NAMES
    notes = {}
    for l, c in done:
        d = per_doc[(l, c)]
        parts = ", ".join(f"{doc} {d[doc] / 1e3:.2f}" for doc in DOCS)
        notes[(names[l], c)] = f"{tot[(l, c)][0] / 1e3:.2f} ms  ({parts})"
    return grouped(flat, lambda r: True, lambda r: r["gb_s"], op == "write"), notes


def main():
    rows = load()
    with open(DATA / "summary.csv", "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=["bench", "doc", "op", "lib", "compiler", "median_us", "min_us", "bytes", "gb_s"], extrasaction="ignore", lineterminator="\n")
        w.writeheader()
        for r in rows:
            w.writerow({**r, "lib": (ALINES_NAMES if r["bench"] == "amazon_lines" else amazon_names(max(AMAZON_THREADS.values(), default=0)) if r["doc"].startswith("amazon") else {"write": {**LIB_NAMES, **WRITE_NAMES}, "find": FIND_NAMES}.get(r["op"], LIB_NAMES))[r["lib"]], "gb_s": f"{r['gb_s']:.3f}"})

    for op, word in (("parse", "parse"), ("write", "serialize")):
        e, notes = combined(rows, op)
        fig, ax = plt.subplots(figsize=(11, 0.45 * sum(len(v) for _, v in e) + 1.2))
        legend(fig, hbar(ax, e, f"nativejson: twitter + citm + canada, {word}  (GB/s, total ms, per-document ms)",
                         notes=notes))
        save(fig, f"nativejson_{op}.png")

    for doc in DOCS + EXTRA_DOCS:
        fig, axes = plt.subplots(1, 2, figsize=(13, 4.6))
        comps = set()
        for ax, op in zip(axes, ("parse", "write")):
            e = grouped(rows, lambda r: r["doc"] == doc and r["op"] == op, lambda r: r["gb_s"], op == "write")
            comps |= set(hbar(ax, e, f"{doc}: {'parse' if op == 'parse' else 'serialize'}"))
        legend(fig, [c for c in COMPILERS.values() if c in comps])
        fig.tight_layout(rect=(0, 0, 1, 0.94))
        save(fig, f"{doc}.png")

    threads = max(AMAZON_THREADS.values(), default=0)
    fig, axes = plt.subplots(1, 2, figsize=(14, 5.6))
    comps = set()
    for ax, doc, title in zip(axes, ("amazon", "amazon_large"),
                              ("amazon_cellphones: 277 KB, 792 lines", "amazon_cellphones x38: 10 MiB")):
        e = grouped(rows, lambda r: r["doc"] == doc, lambda r: r["gb_s"], names=amazon_names(threads))
        if e:
            comps |= set(hbar(ax, e, title))
    legend(fig, [c for c in COMPILERS.values() if c in comps])
    fig.tight_layout(rect=(0, 0, 1, 0.94))
    save(fig, "amazon.png")

    e = grouped(rows, lambda r: r["bench"] == "amazon_lines", lambda r: r["ns_line"], names=ALINES_NAMES,
                ascending=True)
    fig, ax = plt.subplots(figsize=(9, 0.45 * sum(len(v) for _, v in e) + 1.2))
    legend(fig, hbar(ax, e, "amazon_cellphones 10 MiB, one thread: time per line (30,096 lines)", unit="ns per line",
                     fmt="{:.1f}", better="lower"))
    save(fig, "amazon_lines.png")

    # Time, not GB/s: the ranges stop at the match, so bytes over time is not a scan rate
    e = grouped(rows, lambda r: r["op"] == "find", lambda r: r["median_us"], names=FIND_NAMES, ascending=True)
    fig, ax = plt.subplots(figsize=(8, 0.45 * sum(len(v) for _, v in e) + 1.2))
    legend(fig, hbar(ax, e, "find_tweet: text of one tweet by id (631 KB), log scale", unit="µs per find",
                     fmt="{:.1f}", better="lower", log=True))
    save(fig, "find_tweet.png")

    e = grouped(rows, lambda r: r["bench"] == "kostya", lambda r: r["gb_s"])
    fig, ax = plt.subplots(figsize=(8, 0.45 * sum(len(v) for _, v in e) + 1.2))
    legend(fig, hbar(ax, e, "kostya: parse 111 MB, average x, y, z"))
    save(fig, "kostya.png")


if __name__ == "__main__":
    main()
