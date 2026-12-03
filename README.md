# Matrix Multiplication and the Cache

We multiply two `n x n` matrices (`C = A x B`) in different ways and measure how fast each way is.
Every version does the **same math** (`n^3` multiply-adds), so any speed difference comes from **how well
the code uses the CPU cache**.

- **Project 1 – Loop order:** the 6 orders of the `i`, `j`, `k` loops (`ijk, jik, kij, ikj, jki, kji`).
  This tests **spatial locality**: does the inner loop walk through memory one element after the other?
- **Project 2 – Tiling:** split the matrices into small `T x T` tiles and multiply tile by tile.
  This tests **temporal locality**: can we reuse data while it is still in the cache?

The results and our discussion are in **[ANALYSIS.md](ANALYSIS.md)** (Apple M5) and
**[ANALYSIS_WINDOWS.md](ANALYSIS_WINDOWS.md)** (Intel Core i7-13620H, plus a comparison of the two).

## Files

| File | What it is |
|---|---|
| `matmul.c` | All the C code: the 6 loop orders, the tiled version, a correctness test, and the timing code |
| `Makefile` | Build and run shortcuts for macOS / Linux |
| `plot.py` | Reads the CSV results, makes the graphs and prints a table |
| `results/mac/` | Our results from the Apple M5 MacBook (CSV files and graphs) |
| `results/windows/` | Our results from the Intel Core i7 Windows laptop |
| `ANALYSIS.md` | What we found on the Apple M5 |
| `ANALYSIS_WINDOWS.md` | What we found on the Intel i7, and the comparison |
| `reports/` | The two final IEEE reports (LaTeX source and PDF): `loop_order.pdf`, `tiling.pdf`, and `combined.pdf` with both |

**Building the reports** (needs [tectonic](https://tectonic-typesetting.github.io), e.g. `brew install tectonic`):

```bash
.venv/bin/python reports/make_figures.py
```

```bash
cd reports && tectonic loop_order.tex && tectonic tiling.tex
```

```bash
../.venv/bin/python combine.py
```

`combine.py` merges the two reports into `combined.pdf` and keeps the citation links clickable.

## How the code works

**Storing a matrix.** C stores 2D arrays row by row (*row-major order*). We use one flat array, so
element `(i, j)` is at `m[i*n + j]`. Moving along a row (`j+1`) is the next address in memory.
Moving down a column (`i+1`) jumps `n` elements ahead. The matrices are allocated aligned to 128 bytes
so each row lines up with a cache line.

**The 6 loop orders** (`mm_ijk`, `mm_jik`, ...) are the same as the lecture slides. Only the order of the
three `for` loops changes. What matters is the **innermost** loop:

| Inner loop | Versions | What the inner loop touches | Misses per iteration (slides) |
|---|---|---|---|
| `j` | `kij`, `ikj` | rows of B and C (good) | 0.5 |
| `k` | `ijk`, `jik` | row of A (good), column of B (bad) | 1.25 |
| `i` | `jki`, `kji` | columns of A and C (both bad) | 2.0 |

**The tiled version** (`mm_tiled`) is the 6-loop code from the slides. The outer 3 loops jump by `T`
and pick three tiles. The inner 3 loops multiply those small tiles. If three tiles fit in the cache
(`3 x T x T x 8 bytes <= cache size`), the data is reused many times before it is thrown out.

**Correctness test** (`./matmul test`). It computes the answer with the plain textbook formula and checks
that all 6 loop orders and the tiled version (with many tile sizes, including ones that do not divide
`n`) give the same numbers.

**Timing.** For each test we repeat the multiplication until at least 0.2 seconds have passed and divide
by the number of repeats. We do this 3 times and keep the fastest, which is the run least disturbed by
other programs. The program prints `ns_per_iter` = time / `n^3`, the time for one inner loop iteration.

**Cycles per iteration.** The slides measure *cycles per inner loop iteration*. We get this as
`ns_per_iter x CPU speed in GHz`. You give the GHz to `plot.py`. This is an estimate because the clock
speed can change while running.

**Output format** (CSV): `kernel,n,T,seconds,ns_per_iter`. `T` is 0 for the untiled versions.

**What gets run:**
- `./matmul perm`: all 6 loop orders for `n = 64, 128, 192, 256, 384, 512, 768, 1024`
- `./matmul tile`: tiled with `T = 8, 16, 32, 64, 128, 256` for `n = 512`, `1000` and `1024`, plus untiled
  `ijk`, `kij` (best) and `kji` (worst) at those sizes for comparison. `n = 1000` is not in the
  original plan. We added it to show the difference between a power of two (1024) and a size that is
  not one (see ANALYSIS.md).

The full run takes about 4 minutes on the M5. It will take longer on an older laptop.

---

## Running on macOS

You need the Xcode command line tools (for the C compiler) and Python 3.

```bash
xcode-select --install
```

1. **Build and check correctness**

```bash
make test
```

The last line should say `All tests passed`.

2. **Run the benchmarks** (writes `results/mac/perm.csv` and `results/mac/tile.csv`)

```bash
make run
```

Close other programs and keep the laptop plugged in while this runs, so the timings are stable.

3. **Make the graphs**

```bash
python3 -m venv .venv
```

```bash
.venv/bin/pip install -r requirements.txt
```

```bash
.venv/bin/python plot.py results/mac 4.4
```

`4.4` is the clock speed in GHz of the Apple M5 performance cores. This makes `results/mac/perm.png` and
`results/mac/tile.png` and prints a table.

> **Finding the clock speed on a Mac:** Apple does not list it. We measured about 4.4 GHz on the M5
> by timing a loop of additions that each wait for the one before. Each addition takes 1 cycle,
> so additions per second = cycles per second.

Linux works the same way. Change `OUT = results/mac` in the `Makefile` if you want another folder.

## Running on Windows (Intel Core i7)

You need a C compiler and Python 3 (from python.org; tick "Add Python to PATH" in the installer).
Choose **one** compiler:

- **Option A – Visual Studio (MSVC):** install "Visual Studio Build Tools" with the
  "Desktop development with C++" workload. Then open the **x64 Native Tools Command Prompt for VS**.
- **Option B – MinGW-w64 (gcc):** for example from <https://winlibs.com>. Add its `bin` folder to PATH.

Use the normal **Command Prompt (cmd)** for everything below, **not PowerShell**. PowerShell's `>` saves
files as UTF-16, which breaks the CSV reader.

1. **Build** (in the project folder)

Option A (MSVC):
```bat
cl /O2 matmul.c
```

Option B (gcc):
```bat
gcc -O2 -std=c11 -o matmul.exe matmul.c
```

2. **Check correctness**

```bat
matmul.exe test
```

3. **Run the benchmarks**

```bat
mkdir results\windows
```

```bat
matmul.exe perm > results\windows\perm.csv
```

```bat
matmul.exe tile > results\windows\tile.csv
```

Nothing prints while this runs because the output goes into the files. Keep the laptop plugged in
and set the Windows power mode to "Best performance".

**Newer Intel chips (12th gen and later)** have fast P-cores and slow E-cores. Windows may move the
program to a slow E-core in the middle of a run. To keep it on the P-cores, start it like this instead
(`FFF` = logical CPUs 0–11, which are the P-cores on a chip with 6 P-cores; this is what we used):

```bat
start "" /b /wait /high /affinity FFF matmul.exe perm > results\windows\perm.csv
```

```bat
start "" /b /wait /high /affinity FFF matmul.exe tile > results\windows\tile.csv
```

4. **Make the graphs**

```bat
python -m venv .venv
```

```bat
.venv\Scripts\pip install -r requirements.txt
```

```bat
.venv\Scripts\python plot.py results\windows 4.7
```

Replace `4.7` with your i7's **max turbo frequency**. To find it, look up your CPU model (Task Manager →
Performance → CPU shows the name) on intel.com. Under load, the i7 usually runs near its turbo speed.

## Optional: counting cache misses

Our main measurement is time. Hardware cache-miss counters need extra tools:

- **Intel on Linux:** `perf stat -e L1-dcache-load-misses,LLC-load-misses ./matmul perm`
  (this counts the whole run, not each version separately).
- **Intel on Windows:** Intel VTune Profiler (free) → "Memory Access" analysis.
- **Mac:** Instruments (comes with Xcode) → "CPU Counters" template, then pick the L1D miss events.

To measure one version at a time, you would need to change `main()` so it runs only that version.
