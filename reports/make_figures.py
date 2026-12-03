"""
make_figures.py - figures for the two reports (Mac and Windows side by side).

Run from the project folder:
    .venv/bin/python reports/make_figures.py
"""
import csv
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

MACHINES = [("results/mac", 4.4, "Apple M5"), ("results/windows", 4.9, "Intel Core i7-13620H")]
OUT = "reports/figures"
plt.rcParams.update({"font.size": 8, "legend.fontsize": 7})


def read(path, ghz):
    rows = list(csv.DictReader(open(path)))
    for r in rows:
        r["n"], r["T"] = int(r["n"]), int(r["T"])
        r["cycles"] = float(r["ns_per_iter"]) * ghz
    return rows


def get(rows, kernel, n, T=0):
    return [r for r in rows if r["kernel"] == kernel and r["n"] == n and r["T"] == T][0]["cycles"]


# ---------- Report 1, Fig: cycles per iteration vs n, one panel per machine ----------
fig, axes = plt.subplots(2, 1, figsize=(3.5, 4.6), sharex=True)
styles = {"jki": ("tab:red", "o"), "kji": ("tab:red", "x"), "ijk": ("tab:orange", "o"),
          "jik": ("tab:orange", "x"), "kij": ("tab:green", "o"), "ikj": ("tab:green", "x")}
for ax, (folder, ghz, name) in zip(axes, MACHINES):
    perm = read(f"{folder}/perm.csv", ghz)
    for k, (color, marker) in styles.items():
        rows = [r for r in perm if r["kernel"] == k]
        ax.plot([r["n"] for r in rows], [r["cycles"] for r in rows], color=color,
                marker=marker, markersize=4, linewidth=1, label=k)
    ax.set_title(name)
    ax.set_ylabel("Cycles / inner iteration")
    ax.grid(alpha=0.3)
axes[0].legend(ncol=3)
axes[1].set_xlabel("Matrix size n")
fig.tight_layout()
fig.savefig(f"{OUT}/loop_cycles.pdf")

# ---------- Report 1, Fig: n = 1000 vs n = 1024 ----------
fig, axes = plt.subplots(1, 2, figsize=(3.5, 2.2), sharey=True)
kernels = ["kij", "ijk", "kji"]
for ax, (folder, ghz, name) in zip(axes, MACHINES):
    tile = read(f"{folder}/tile.csv", ghz)
    x = range(len(kernels))
    ax.bar([i - 0.2 for i in x], [get(tile, k, 1000) for k in kernels], 0.4, label="n = 1000", color="tab:blue")
    ax.bar([i + 0.2 for i in x], [get(tile, k, 1024) for k in kernels], 0.4, label="n = 1024", color="tab:gray")
    ax.set_xticks(list(x), kernels)
    ax.set_title(name.replace(" Core", "").replace("-13620H", ""))
    ax.grid(axis="y", alpha=0.3)
axes[0].set_ylabel("Cycles / inner iteration")
axes[0].legend()
fig.tight_layout()
fig.savefig(f"{OUT}/loop_1000_vs_1024.pdf")

# ---------- Report 2, Fig: tile size sweep, one panel per machine ----------
fig, axes = plt.subplots(2, 1, figsize=(3.5, 4.6), sharex=True)
colors = {512: "tab:blue", 1000: "tab:green", 1024: "tab:red"}
for ax, (folder, ghz, name) in zip(axes, MACHINES):
    tile = read(f"{folder}/tile.csv", ghz)
    for n, color in colors.items():
        rows = [r for r in tile if r["kernel"] == "tiled" and r["n"] == n]
        ax.plot([r["T"] for r in rows], [r["cycles"] for r in rows], marker="o", markersize=4,
                color=color, label=f"tiled, n = {n}")
    ax.axhline(get(tile, "kij", 1024), color="black", linestyle="--", linewidth=1, label="untiled kij, n = 1024")
    ax.set_title(name)
    ax.set_ylabel("Cycles / inner iteration")
    ax.set_xscale("log", base=2)
    ax.set_xticks([8, 16, 32, 64, 128, 256], ["8", "16", "32", "64", "128", "256"])
    ax.grid(alpha=0.3)
axes[0].legend()
axes[1].set_xlabel("Tile size T")
fig.tight_layout()
fig.savefig(f"{OUT}/tile_sweep.pdf")

# ---------- Report 2, Fig: best tile vs untiled, n = 1024 ----------
fig, axes = plt.subplots(1, 2, figsize=(3.5, 2.3), sharey=True)
for ax, (folder, ghz, name) in zip(axes, MACHINES):
    tile = read(f"{folder}/tile.csv", ghz)
    best = min(r["cycles"] for r in tile if r["kernel"] == "tiled" and r["n"] == 1024)
    labels = ["kji", "ijk", "best\ntiled", "kij"]
    values = [get(tile, "kji", 1024), get(tile, "ijk", 1024), best, get(tile, "kij", 1024)]
    ax.bar(labels, values, color=["tab:red", "tab:orange", "black", "tab:green"])
    for i, v in enumerate(values):
        ax.text(i, v + 0.3, f"{v:.1f}", ha="center", fontsize=7)
    ax.set_title(name.replace(" Core", "").replace("-13620H", "") + ", n = 1024")
    ax.grid(axis="y", alpha=0.3)
axes[0].set_ylabel("Cycles / inner iteration")
fig.tight_layout()
fig.savefig(f"{OUT}/tile_vs_untiled.pdf")

print("figures written to", OUT)
