"""
plot.py - make graphs from the benchmark CSV files.

Usage:
    python plot.py <results folder> <CPU speed in GHz>

Examples:
    python plot.py results/mac 4.4
    python plot.py results/windows 4.7

Cycles per iteration = (nanoseconds per iteration) x (GHz).
This is an estimate, because the CPU speed can change a little while running.
"""
import csv
import sys
import matplotlib
matplotlib.use("Agg")  # save to files, no window needed
import matplotlib.pyplot as plt

folder = sys.argv[1]
ghz = float(sys.argv[2])


def read_csv(path):
    with open(path) as f:
        rows = list(csv.DictReader(f))
    for r in rows:
        r["n"] = int(r["n"])
        r["T"] = int(r["T"])
        r["seconds"] = float(r["seconds"])
        r["cycles"] = float(r["ns_per_iter"]) * ghz
    return rows


# ---------- Graph 1: the six loop orders (like the lecture slide) ----------
perm = read_csv(f"{folder}/perm.csv")
plt.figure(figsize=(8, 5))
for name in ["jki", "kji", "ijk", "jik", "kij", "ikj"]:
    rows = [r for r in perm if r["kernel"] == name]
    plt.plot([r["n"] for r in rows], [r["cycles"] for r in rows], marker="o", label=name)
plt.xlabel("Matrix size n")
plt.ylabel("Cycles per inner loop iteration")
plt.title("Loop order vs. performance")
plt.legend()
plt.grid(alpha=0.3)
plt.savefig(f"{folder}/perm.png", dpi=150, bbox_inches="tight")

# ---------- Graph 2: tile size sweep ----------
tile = read_csv(f"{folder}/tile.csv")
sizes = sorted({r["n"] for r in tile})
fig, axes = plt.subplots(1, len(sizes), figsize=(5 * len(sizes), 4.5), sharey=True)
for ax, n in zip(axes, sizes):
    rows = [r for r in tile if r["kernel"] == "tiled" and r["n"] == n]
    ax.plot([r["T"] for r in rows], [r["cycles"] for r in rows],
            marker="o", color="black", label="tiled")
    # untiled versions as flat lines for comparison
    styles = {"kji": ("tab:red", "-."), "ijk": ("tab:orange", ":"), "kij": ("tab:green", "--")}
    for name, (color, style) in styles.items():
        r = [r for r in tile if r["kernel"] == name and r["n"] == n][0]
        ax.axhline(r["cycles"], color=color, linestyle=style, label=f"untiled {name}")
    ax.set_xscale("log", base=2)
    ax.set_xticks([8, 16, 32, 64, 128, 256], ["8", "16", "32", "64", "128", "256"])
    ax.set_xlabel("Tile size T")
    ax.set_title(f"n = {n}")
    ax.grid(alpha=0.3)
axes[0].set_ylabel("Cycles per inner loop iteration")
axes[0].legend(fontsize=8)
fig.suptitle("Tiled matrix multiply vs. tile size")
plt.savefig(f"{folder}/tile.png", dpi=150, bbox_inches="tight")

# ---------- Print a small table ----------
print(f"Cycles per iteration (at {ghz} GHz)\n")
print("n     " + "".join(f"{k:>8}" for k in ["ijk", "jik", "kij", "ikj", "jki", "kji"]))
for n in sorted({r["n"] for r in perm}):
    line = f"{n:<6}"
    for k in ["ijk", "jik", "kij", "ikj", "jki", "kji"]:
        line += f"{[r for r in perm if r['n'] == n and r['kernel'] == k][0]['cycles']:8.2f}"
    print(line)
print()
for r in tile:
    label = f"tiled T={r['T']}" if r["kernel"] == "tiled" else f"untiled {r['kernel']}"
    print(f"n={r['n']:<5} {label:<14} {r['seconds']:8.3f} s  {r['cycles']:6.2f} cycles/iter")
print(f"\nSaved {folder}/perm.png and {folder}/tile.png")
