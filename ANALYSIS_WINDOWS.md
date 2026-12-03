# Analysis of Results – Intel Core i7 (Windows)

All numbers below come from `results/windows/` (Windows laptop with an Intel Core i7-13620H, compiled with
`gcc -O2 -std=c11`, gcc 16.2 from MSYS2/MinGW-w64). We used the same `matmul.c` as the Mac run, with no changes.
The Mac results are in [ANALYSIS.md](ANALYSIS.md).

**Machine facts used below** (from `Get-CimInstance Win32_CacheMemory` on Windows, and Intel's product page
for the clock speed):

| | Intel Core i7-13620H (P-core) |
|---|---|
| Cores | 6 performance cores (P-cores) + 4 efficiency cores (E-cores) |
| L1 data cache | **48 KB** per P-core, 12-way (so 64 sets) |
| L2 cache | **1.25 MB** per P-core, 10-way |
| L3 cache | **24 MB**, shared by all cores |
| Cache line size | **64 bytes** (8 doubles) |
| Clock speed | up to **4.9 GHz** (max turbo, from intel.com) |

Some words we use:
- **P-core / E-core:** this chip has two kinds of cores. P-cores are fast. E-cores are slower and
  have smaller caches (32 KB L1, and 4 E-cores share one 2 MB L2). We ran the benchmark on the P-cores only
  (see Limitations), so the table above shows the P-core caches.
- **Way / set:** a cache is split into *sets*. Each memory address can only go into one set, and each set has a
  few slots (*ways*). Our L1 has 48 KB / (12 ways × 64 bytes) = **64 sets** of 12 slots each.

We report **cycles per inner loop iteration** = time per iteration × 4.9 GHz, like the slides and the Mac
analysis. Lower is better.

The laptop was plugged in during the run (the battery status in our log says "on AC power"), and the
Windows power mode was set to "Best performance". (Our log only recorded the power *plan*, which shows
"Balanced". On Windows 11 the power mode is a separate setting, so the log does not show it.)
The whole run took about 2.5 minutes.

---

## Project 1: Loop order

![Loop order graph](results/windows/perm.png)

Cycles per inner loop iteration:

| n | ijk | jik | kij | ikj | jki | kji |
|---|---|---|---|---|---|---|
| 64   | 1.21  | 1.14  | 1.23 | 1.42 | 2.42  | 2.34  |
| 128  | 2.15  | 2.22  | 1.34 | 1.32 | 9.28  | 9.13  |
| 192  | 2.16  | 2.23  | 1.29 | 1.30 | 7.68  | 7.49  |
| 256  | 2.19  | 2.31  | 1.30 | 1.32 | 10.02 | 9.99  |
| 384  | 2.21  | 2.38  | 1.30 | 1.33 | 8.93  | 8.83  |
| 512  | 10.12 | 10.38 | 1.32 | 1.33 | 20.76 | 21.06 |
| 768  | 7.09  | 6.84  | 1.33 | 1.34 | 15.64 | 15.48 |
| 1024 | 10.44 | 10.56 | 1.35 | 1.34 | 23.87 | 24.50 |

### What we see

1. **The three groups from the lecture show up clearly.** Pairs that share the same inner loop have almost
   the same times, and the ranking matches the theory:

   | Group | Inner loop walks... | Misses/iter (theory) | Measured at n = 1024 |
   |---|---|---|---|
   | `kij`, `ikj` | along rows of B and C | 0.5 | **~1.3 cycles** |
   | `ijk`, `jik` | along a row of A, down a column of B | 1.25 | **~10.5 cycles** |
   | `jki`, `kji` | down columns of A and C | 2.0 | **~24 cycles** |

2. **The difference is big.** At `n = 1024`, `kji` takes 5.4 seconds and `kij` takes 0.30 seconds.
   That is about **18× faster** for the same math.

3. **`kij` and `ikj` stay flat at about 1.3 cycles for every size**, even at `n = 1024` where the three
   matrices (24 MB) are as big as the whole L3. They read memory in order (stride 1), so every 64-byte line
   gives 8 useful doubles, and the hardware **prefetcher** (a part of the CPU that guesses which memory we will
   need next and loads it early) can follow the pattern easily.

   **No SIMD on Windows.** On the Mac, clang turned the `kij` loop into SIMD (vector) instructions, which
   do 2 multiply-adds at once. We checked the assembly that gcc made (`gcc -O2 -S`): it uses only
   `mulsd`/`addsd`, which work on **one** number at a time. This is true for **all** loops, including
   `kij`. So here every iteration costs at least about one cycle, while the Mac got 0.5.

4. **Small matrices are fast for everyone.** At `n = 64`, all orders take 1.1 to 2.4 cycles.
   The three matrices are 96 KB. That is more than the 48 KB L1, but it fits easily in the 1.25 MB L2,
   so a miss in L1 is cheap.

### Where do the jumps happen?

The slowdowns **do not** happen where the total size of the matrices (3 × n² × 8 bytes) passes the L1, L2 or
L3 size:

| n | 3 matrices | Fits in... |
|---|---|---|
| 64   | 96 KB  | L2 |
| 128  | 384 KB | L2 |
| 256  | 1.5 MB | L3 (just over the 1.25 MB L2) |
| 512  | 6 MB   | L3 |
| 1024 | 24 MB  | about the size of the whole L3 |

- `jki`/`kji` jump at **n = 128** (2.4 → 9.3 cycles), but at 128 everything still fits in L2.
- Nothing jumps at **n = 256**, where the matrices stop fitting in L2.
- `ijk`/`jik` **and** `jki`/`kji` jump at **n = 512** (about 4.6× and 2.3× slower than at 384), even though 6 MB fits
  easily in L3.
- `n = 768` is **faster** than `n = 512` for both bad groups.

What *does* match the jumps is **how many sets a column uses** (the same idea as the conflict misses in
ANALYSIS.md). Walking down a column jumps `n × 8` bytes each step. When this jump is a power of two (or has a
big power of two in it), all elements of the column land in only a few sets, so only a few lines can stay.

For example, `ijk` walks down one column of B (`n` lines). Then it walks down the next column, which uses the
same lines again. So it is fast only if those `n` lines stay in the cache.
We counted how many lines of one column each cache can hold (sets the column can use × ways):

| n | lines in one column | L1 can hold | L2 can hold | `ijk` cycles |
|---|---|---|---|---|
| 128  | 128  | 48 | 1280 | 2.15 |
| 256  | 256  | 24 | 640  | 2.19 |
| 384  | 384  | 48 | 1280 | 2.21 |
| 512  | 512  | 12 | **320** | **10.12** |
| 768  | 768  | 24 | **640** | **7.09** |
| 1000 | 1000 | 768 | 20480 (all) | 2.42 (from the tile test) |
| 1024 | 1024 | 12 | **160** | **10.44** |

The column never stays in L1 (L1 can hold at most 48 of its lines). That is fine as long as it stays in L2.
`ijk` becomes slow at exactly the sizes where **the column no longer fits in the L2 sets it can use**: 512,
768 and 1024. It stays fast at 1000. `768` is less slow than 512, maybe because there the column is only a
little too big (768 vs 640), not much too big (512 vs 320).

The `jki`/`kji` jump at **n = 128** fits the same idea for L1. These orders need two columns (of A and C) to
stay in cache. At `n = 64` the L1 can hold 96 of the needed 128 lines, which is close. At `n = 128` it can hold
only 48 of 256. From then on they need L2 for almost every access (about 8 to 10 cycles). At `n = 512` and
above, the columns no longer fit in the L2 sets either, and they jump again to 20+ cycles.

This explanation fits our numbers well, but we did not measure misses directly (see Limitations).

### Comparing with the theory

The theory predicts misses in the ratio 0.5 : 1.25 : 2.0 (1 : 2.5 : 4). At `n = 1024` we measured about
1 : 8 : 18. The order is the same, but the spread is bigger, for the same reasons as on the Mac: misses that go
to L3 cost much more than misses that hit L2, and the prefetcher helps the row walks a lot and the column walks
almost not at all. The spread is smaller than on the Mac (1 : 10 : 40), mainly because gcc did not use SIMD,
so our best loops are slower.

One more thing: `ijk`/`jik` stay at about 2.2 cycles from `n = 128` to `384`, while `kij` is 1.3, even though
the data stays in L2. We think part of this is not the cache: in `ijk` each `sum += ...` must wait for the
previous addition to finish, while in `kij` the additions are independent. We did not test this.

---

## Project 2: Tiling

![Tiling graph](results/windows/tile.png)

Cycles per inner loop iteration (lines = untiled versions for comparison):

| | n = 512 | n = 1000 | n = 1024 |
|---|---|---|---|
| untiled `kji` (worst) | 20.95 | 20.98 | 23.46 |
| untiled `ijk` | 8.80 | 2.42 | 10.45 |
| untiled `kij` (best) | **1.32** | 1.33 | **1.33** |
| tiled T = 8   | 2.17 | 2.05 | 2.09 |
| tiled T = 16  | **1.93** | 1.56 | **1.83** |
| tiled T = 32  | 2.55 | 1.38 | 2.39 |
| tiled T = 64  | 3.02 | **1.29** | 2.98 |
| tiled T = 128 | 3.23 | 1.87 | 3.19 |
| tiled T = 256 | 4.84 | 1.99 | 9.89 |

(The untiled numbers come from a separate run than the table in Project 1, so they differ a little. For example,
`ijk` at `n = 512` is 8.80 here and 10.12 there. This shows our timings can vary by about 10–15% between runs.)

### What we see

1. **Best tile size:** **T = 16** for `n = 512` and `n = 1024`. For `n = 1000` it is **T = 64**, with T = 32 very
   close (1.29 vs 1.38).

2. **Comparing with the formula** `3 × T² × 8 bytes ≤ cache size`:
   - 48 KB L1: `T ≤ 45`, so T = 8, 16 and 32 fit.
   - 1.25 MB L2: `T ≤ 233`, so everything up to T = 128 fits.
   - 24 MB L3: `T ≤ 1024`, so every tile size fits.

   The formula says T = 32 should be at least as good as T = 16 (both fit in L1). That is true at `n = 1000`,
   but at `n = 512` and `1024` T = 16 wins. This is the same pattern as on the Mac: when `n` is a power of two,
   the rows of a tile all land in the same few sets, so a tile that fits by size does not actually stay in the
   cache. At `n = 1000` there is no such problem, and the best tile (T = 64) is even a bit bigger than the L1
   formula allows. It still fits in L2. We do not have a clear reason why T = 64 beats T = 32 there. The
   difference is small (about 7%), so it could also be noise.

   The worst case is **T = 256 at n = 1024** (9.89 cycles, almost as slow as untiled `ijk`). Three 256 × 256 tiles
   are 1.5 MB, more than the 1.25 MB L2, and with `n = 1024` the rows also crowd into the same sets.

3. **Tiling beats untiled `ijk` by a lot.** The tiled code uses the `ijk` order inside each tile. With the best
   tile it is **5.7× faster** than untiled `ijk` at `n = 1024` (1.83 vs 10.45), **4.6×** at `n = 512`, and
   **12.8×** faster than untiled `kji` at `n = 1024`.

4. **Tiling does not beat `kij` (except tying it at n = 1000).** At `n = 512` and `1024`, `kij` is about
   **1.4×** faster than the best tile. At `n = 1000`, T = 64 (1.29) and `kij` (1.33) are about equal. That is
   within our run-to-run noise, so we call it a tie.

   This gap is much smaller than on the Mac, where `kij` was about 3× faster than the best tile. A likely
   reason: on the Mac, `kij` was sped up by SIMD and the tiled code was not. With gcc on Windows, neither uses
   SIMD, so they compete more fairly.

### n = 1000 vs n = 1024: conflict misses on Intel?

**Yes for `ijk` and for tiling, but not really for `kji`.**

- Untiled `ijk`: **2.42** cycles at `n = 1000`, **10.45** at `n = 1024`, so **4.3× slower** at the power of two.
- Tiled T = 256: **1.99** vs **9.89**, so **5× slower**. Tiled T = 32 and 64 are also about 2× slower at 1024.
- Untiled `kji`: **20.98** vs **23.46**, only **12% slower** at 1024.

The `ijk` and tiling results match the conflict-miss explanation from ANALYSIS.md (see also the "lines in one
column" table above). At `n = 1000` one step down a column is 8000 bytes. That is not a power of two, so the
column spreads over all sets.

**The `kji` result surprised us.** On the Mac, `kji` was 13× faster at 1000 than at 1024 (1.66 vs 22.38 cycles).
On Intel it is slow at both. By our set counting, at `n = 1000` the two columns `kji` needs (about 2000 lines,
128 KB) should fit in the L2, so we expected something like the 8–10 cycles we see at `n = 128`–`384`. Instead
we got 21. We do not know why. One idea we did not test: walking down a column touches a different 4 KB memory
page at every step. The CPU has a small table (the **TLB**) that remembers where each page is. With 2000 pages
per pass, this table may run out. The Mac uses bigger 16 KB pages, which would make this less of a problem
there. Checking this would need hardware counters.

---

## Comparison: Intel i7-13620H vs Apple M5

| | Intel i7-13620H (P-core) | Apple M5 (performance core) |
|---|---|---|
| L1 data cache | 48 KB | 128 KB |
| L2 cache | 1.25 MB per core | 16 MB shared |
| L3 cache | 24 MB | system-level cache (size not listed) |
| Cache line | **64 bytes** (8 doubles) | **128 bytes** (16 doubles) |
| Clock used for cycles | 4.9 GHz (Intel's max turbo) | ~4.4 GHz (measured) |
| Compiler | gcc 16.2 `-O2`, **no SIMD** | clang `-O2`, **SIMD for `kij`/`ikj`** |
| `jki`/`kji` first big jump | n = 128 | n = 256 |
| `ijk`/`jik` big jump | n = 512 | slower growth, ~2 → 4.6 cycles from n = 128 to 512 |
| Best tile (n = 1024) | T = 16 | T = 8 |
| Best tile (n = 1000) | T = 64 (T = 32 close) | T = 32 |
| `kji` / `kij` gap at n = 1024 | 18× | 40× |

Time in **seconds** at `n = 1024` (this is the fair way to compare overall speed, because the clock speeds
are different):

| | Intel i7 | Apple M5 | |
|---|---|---|---|
| `kij` (best order) | 0.30 s | 0.14 s | M5 about 2× faster |
| `ijk` | 2.29 s | 1.23 s | M5 about 2× faster |
| `kji` (worst order) | 5.37 s | 5.27 s | about the same |
| best tiled | 0.40 s (T = 16) | 0.37 s (T = 8) | about the same |

What we take from this:

- **Cache problems start at smaller n on Intel**, as ANALYSIS.md predicted. The `jki`/`kji` jump comes at
  128 instead of 256, which matches the L1 being smaller (48 KB vs 128 KB).
- **The bigger line size and SIMD make the M5's good loops much faster.** With 128-byte lines a row walk misses
  only 1 time in 16 (Intel: 1 in 8), and SIMD halves the work. So the gap between the best and the worst order is
  larger on the M5 (40×) than on Intel (18×). We cannot say how much of this is from the line size and how much
  from SIMD.
- **The worst loop (`kji`) is about equally slow on both machines** (~5.3 s). When almost every access misses,
  both machines wait for memory, and the faster core does not help much.
- **Best tile sizes are small on both** when `n` is a power of two. Intel's best (T = 16) is bigger than the M5's
  (T = 8), even though Intel's L1 is smaller. We do not have a clear explanation for this. Our tile sizes jump
  by 2× each step, so the true best could be in between.

---

## Summary

| Question | Answer from our Intel i7 data |
|---|---|
| Does loop order matter? | Yes: up to **18×** between `kij` and `kji` at `n = 1024`. |
| Do the lecture's three groups appear? | Yes. Pairs with the same inner loop perform the same, ranked `kij/ikj` < `ijk/jik` < `jki/kji`. |
| Where are the jumps? | `jki/kji` at n = 128, both bad groups at n = 512. They match where columns stop fitting in the L1 / L2 **sets**, not the total cache sizes. |
| Does tiling help? | Yes, **5.7×** faster than untiled `ijk` at `n = 1024`. |
| Best tile size? | T = 16 for n = 512 and 1024. T = 64 (or 32) for n = 1000. |
| Best overall? | Untiled `kij`/`ikj`. Tiling ties it only at `n = 1000`. |
| Conflict misses on Intel? | Yes, clearly for `ijk` (4.3×) and tiling. Not for `kji`, which is slow at 1000 too (unexplained). |

## Limitations

- **The clock speed is an estimate.** We used Intel's max turbo, 4.9 GHz. That is the speed of one P-core when
  only one core is busy. The real speed during our run could be lower (for example, if the laptop got hot).
  If it was 4.7 GHz, all cycle numbers would be about 4% lower. Times in seconds are not affected.
- **No hardware miss counters.** We only measured time. The explanations above (conflict misses, sets, prefetching,
  TLB) fit the timings but we did not count misses. Intel VTune (see README) could do this. Also, the L2 picks
  its set using *physical* addresses, which we cannot see, so our L2 "can hold" numbers are approximate. (The L1
  numbers are exact, because the L1 set only depends on the address bits inside a 4 KB page.)
- **A different compiler than the Mac.** The Mac used clang, we used gcc. The biggest effect: clang used SIMD for
  `kij`/`ikj` and gcc did not use it anywhere. So part of the Mac vs Intel difference comes from the compiler,
  not the hardware.
- **We pinned the program to the P-cores.** This chip has fast and slow cores. To stop Windows from moving the
  benchmark to a slow E-core, we started it with `start /high /affinity FFF matmul.exe ...`. This allows only
  logical CPUs 0–11, which we assume are the 6 P-cores (2 threads each). We did not change `matmul.c` or how it
  measures. The Mac run did not do this.
- **Run-to-run noise.** The same test differed by up to about 15% between the two runs (`ijk` at `n = 512`).
  Small differences (like T = 32 vs T = 64 at `n = 1000`) should not be trusted.
- **One run, one laptop.** We ran each benchmark once (the program itself keeps the best of 3 timings).
