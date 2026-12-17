#!/usr/bin/env python3
"""Plot autofocus sweep points or streaming frame scores.

Examples:
    python af_plot.py af_points.csv
    python af_plot.py af_points.csv --png af_curve.png
    python af_plot.py frames.csv --mode frames

The ASCII chart always works; the PNG rendering is used when matplotlib is
installed (python -m pip install matplotlib).  The parsing, peak estimation
and PNG helpers are also used by the GUI in af_gui.py.
"""

from __future__ import annotations

import argparse
import csv
import sys
from pathlib import Path


def read_rows(path: Path) -> tuple[list[dict], list[str]]:
    with open(path, "r", encoding="utf-8", newline="") as handle:
        reader = csv.DictReader(handle)
        rows = list(reader)
        return rows, list(reader.fieldnames or [])


def load_points(path: Path) -> tuple[list[dict], dict]:
    rows, fields = read_rows(path)
    if "position" not in fields or "score" not in fields:
        raise SystemExit(
            f"{path}: expected an af_points.csv file with position and score"
        )
    points = []
    for row in rows:
        points.append({
            "phase": row.get("phase", "coarse"),
            "index": int(row.get("index", "0") or 0),
            "total": int(row.get("total", "0") or 0),
            "position": int(row["position"]),
            "score": float(row["score"]),
        })
    if not points:
        raise SystemExit(f"{path}: no data rows")
    points.sort(key=lambda p: (p["position"], p["phase"]))
    return points, {"kind": "sweep"}


def load_frames(path: Path) -> tuple[list[dict], dict]:
    rows, fields = read_rows(path)
    if "score" not in fields or ("motor_pos" not in fields and "seq" not in fields):
        raise SystemExit(
            f"{path}: expected frames.csv with score and motor_pos/seq columns"
        )
    frames = []
    for row in rows:
        frames.append({
            "seq": int(row.get("seq", "0") or 0),
            "time_ms": int(row.get("time_ms", "0") or 0),
            "position": int(row.get("motor_pos", "0") or 0),
            "score": float(row["score"]),
        })
    if not frames:
        raise SystemExit(f"{path}: no data rows")
    frames.sort(key=lambda p: p["seq"])
    return frames, {"kind": "frames"}


def parabolic_peak(points: list[dict]) -> tuple[float | None, float | None]:
    """Estimate a sub-step peak from the three points around the maximum."""
    if len(points) < 3:
        return None, None
    fine = [p for p in points if p["phase"] == "fine"]
    subset = fine if len(fine) >= 3 else points
    ordered = sorted(subset, key=lambda p: p["position"])
    best = max(range(len(ordered)), key=lambda i: ordered[i]["score"])
    if best == 0 or best == len(ordered) - 1:
        return None, None
    y0 = ordered[best - 1]["score"]
    y1 = ordered[best]["score"]
    y2 = ordered[best + 1]["score"]
    denom = y0 - (2.0 * y1) + y2
    if abs(denom) < 1e-12:
        return None, None
    delta = 0.5 * (y0 - y2) / denom
    delta = max(-0.5, min(0.5, delta))
    left_step = ordered[best]["position"] - ordered[best - 1]["position"]
    right_step = ordered[best + 1]["position"] - ordered[best]["position"]
    step = (left_step + right_step) / 2.0
    return ordered[best]["position"] + (delta * step), delta


def ascii_chart(points: list[dict], width: int = 76, height: int = 20,
                x_label: str = "position") -> None:
    if not points:
        return
    xs = [p["position"] for p in points]
    ys = [p["score"] for p in points]
    min_x, max_x = min(xs), max(xs)
    min_y, max_y = min(ys), max(ys)
    if max_y <= min_y:
        max_y = min_y + 1.0

    # A linear axis hides everything below a strong peak; focus scores are
    # positive, so use a log axis when the dynamic range is large.
    use_log = min_y > 0.0 and (max_y / min_y) >= 8.0
    if use_log:
        import math
        lo = math.log10(min_y)
        hi = math.log10(max_y)

        def ypos(value: float) -> float:
            return (math.log10(value) - lo) / (hi - lo)
    else:
        def ypos(value: float) -> float:
            return (value - min_y) / (max_y - min_y)

    best = max(points, key=lambda p: p["score"])
    grid = [[" "] * width for _ in range(height)]
    for point in points:
        if max_x > min_x:
            col = round((point["position"] - min_x) * (width - 1) / (max_x - min_x))
        else:
            col = width // 2
        row = height - 1 - round(ypos(point["score"]) * (height - 1))
        marker = "f" if point["phase"] == "fine" else "c"
        if point is best:
            marker = "*"
        cell = grid[row][col]
        if cell == " ":
            grid[row][col] = marker
        elif cell == marker:
            pass
        elif cell == "*" or marker == "*":
            grid[row][col] = "*"
        else:
            grid[row][col] = "+"

    gutter = 12
    print(f"{max_y:>{gutter - 1}.1f} |" + "".join(grid[0]))
    for row in grid[1:-1]:
        print(f"{'':>{gutter - 1}} |" + "".join(row))
    print(f"{min_y:>{gutter - 1}.1f} |" + "".join(grid[-1]))
    print(" " * gutter + "+" + "-" * width)
    left = f"{min_x}"
    right = f"{max_x}"
    pad = max(0, width - len(left) - len(right))
    print(" " * gutter + left + " " * pad + right)
    scale = "log" if use_log else "linear"
    print(f"{x_label} {min_x} .. {max_x}; "
          f"score range {min_y:.1f} .. {max_y:.1f} ({scale} y-axis); "
          f"markers: c=coarse f=fine *=best")


def format_table(points: list[dict]) -> str:
    if not points:
        return "no points"
    lines = [
        f"{'phase':<7} {'points':>6} {'min pos':>8} {'max pos':>8} "
        f"{'best pos':>9} {'best score':>12}"
    ]
    for phase in ("coarse", "fine"):
        subset = [p for p in points if p["phase"] == phase]
        if not subset:
            continue
        best = max(subset, key=lambda p: p["score"])
        lines.append(
            f"{phase:<7} {len(subset):>6} {min(p['position'] for p in subset):>8} "
            f"{max(p['position'] for p in subset):>8} "
            f"{best['position']:>9} {best['score']:>12.3f}"
        )

    best = max(points, key=lambda p: p["score"])
    lines.append("")
    lines.append(f"measured peak: position {best['position']}, "
                 f"score {best['score']:.3f}")
    peak, delta = parabolic_peak(points)
    if peak is not None:
        lines.append(f"parabolic estimate: position {peak:.1f} "
                     f"(offset {delta:+.2f} step)")
    return "\n".join(lines)


def format_frames_summary(frames: list[dict]) -> str:
    if not frames:
        return "no frames"
    scores = [f["score"] for f in frames]
    best = max(frames, key=lambda f: f["score"])
    return (f"{len(frames)} frame(s), score {min(scores):.3f} .. {max(scores):.3f}\n"
            f"best frame: seq {best['seq']}, motor position {best['position']}, "
            f"score {best['score']:.3f}")


def print_table(points: list[dict]) -> None:
    print(format_table(points))


def plot_png(points: list[dict], path: Path, title: str,
             on_error=print) -> bool:
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
    except ImportError:
        on_error("matplotlib is not installed: python -m pip install matplotlib")
        return False
    if not points:
        on_error("no points to plot")
        return False

    fig, ax = plt.subplots(figsize=(9, 4.5))
    styles = {"coarse": ("tab:blue", "o"), "fine": ("tab:orange", "s")}
    for phase in ("coarse", "fine"):
        subset = sorted((p for p in points if p["phase"] == phase),
                        key=lambda p: p["position"])
        if not subset:
            continue
        color, marker = styles[phase]
        ax.plot([p["position"] for p in subset],
                [p["score"] for p in subset],
                marker=marker, color=color, label=phase,
                linewidth=1.2, markersize=4)

    best = max(points, key=lambda p: p["score"])
    ax.plot([best["position"]], [best["score"]], marker="*", color="red",
            markersize=14, label=f"best ({best['position']})")

    peak, _ = parabolic_peak(points)
    if peak is not None:
        ax.axvline(peak, color="red", linestyle=":", linewidth=1.0,
                   label=f"parabolic peak ({peak:.1f})")

    ax.set_xlabel("motor position")
    ax.set_ylabel("focus score")
    ax.set_title(title)
    ax.grid(True, alpha=0.3)
    ax.legend()
    fig.tight_layout()
    fig.savefig(path, dpi=130)
    plt.close(fig)
    return True


def plot_frames_png(frames: list[dict], path: Path, title: str,
                    on_error=print) -> bool:
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
    except ImportError:
        on_error("matplotlib is not installed: python -m pip install matplotlib")
        return False
    if not frames:
        on_error("no frames to plot")
        return False
    fig, ax = plt.subplots(figsize=(9, 4.5))
    ax.plot([f["seq"] for f in frames], [f["score"] for f in frames],
            color="tab:blue", marker=".", linewidth=1.0)
    ax.set_xlabel("frame sequence")
    ax.set_ylabel("focus score")
    ax.set_title(title)
    ax.grid(True, alpha=0.3)
    fig.tight_layout()
    fig.savefig(path, dpi=130)
    plt.close(fig)
    return True


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Plot autofocus sweep points or frame scores.")
    parser.add_argument("input", help="af_points.csv or frames.csv")
    parser.add_argument("--mode", choices=("auto", "sweep", "frames"),
                        default="auto")
    parser.add_argument("--png", help="save a PNG chart here")
    parser.add_argument("--title", help="chart title")
    args = parser.parse_args(argv)

    path = Path(args.input)
    if not path.exists():
        print(f"error: {path} not found", file=sys.stderr)
        return 1

    mode = args.mode
    if mode == "auto":
        _, fields = read_rows(path)
        mode = "frames" if "motor_pos" in fields and "phase" not in fields else "sweep"

    if mode == "sweep":
        points, _ = load_points(path)
        print(format_table(points))
        ascii_chart(points)
        if args.png and not plot_png(points, Path(args.png),
                                     args.title or f"Autofocus sweep: {path.name}"):
            return 2
        if args.png:
            print(f"wrote {args.png}")
    else:
        frames, _ = load_frames(path)
        points = [{"phase": "coarse", "position": f["seq"],
                   "score": f["score"]} for f in frames]
        print(format_frames_summary(frames))
        ascii_chart(points, width=76, height=14, x_label="frame seq")
        if args.png and not plot_frames_png(
                frames, Path(args.png),
                args.title or f"Frame scores: {path.name}"):
            return 2
        if args.png:
            print(f"wrote {args.png}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
