# Analysis of Results – Apple M5

All numbers below come from `results/mac/` (MacBook with Apple M5, compiled with `clang -O2`).
The Intel Core i7 results (i7-13620H on Windows) are in `results/windows/`, analyzed in
**[ANALYSIS_WINDOWS.md](ANALYSIS_WINDOWS.md)**, which also compares the two machines.

**Machine facts used below** (from `sysctl` on the Mac):

| | Apple M5 (performance core) | Intel Core i7 (from slides) |
|---|---|---|
| L1 data cache | 128 KB per core | 32 KB |
| L2 cache | 16 MB (shared by performance cores) | 256 KB |
| L3 / system cache | system-level cache (size not listed by Apple) | 8 MB |
| Cache line size | **128 bytes** (16 doubles) | 64 bytes (8 doubles) |
| Clock speed | ~4.4 GHz (we measured it) | — |

(The i7 in the slides is an older model. The i7-13620H we actually tested has a 48 KB L1, 1.25 MB L2
per core and 24 MB L3. See ANALYSIS_WINDOWS.md.)

We report **cycles per inner loop iteration** = time per iteration × 4.4 GHz, like the slides.
Lower is better. Every version does the same `n^3` iterations, so this is a fair comparison.

---

## Project 1: Loop order

![Loop order graph](results/mac/perm.png)

Cycles per inner loop iteration:

| n | ijk | jik | kij | ikj | jki | kji |
|---|---|---|---|---|---|---|
| 64   | 1.43 | 1.42 | 0.40 | 0.41 | 3.99  | 1.24  |
| 128  | 2.09 | 2.11 | 0.44 | 0.40 | 4.18  | 2.07  |
| 192  | 2.18 | 2.15 | 0.55 | 0.50 | 2.98  | 2.60  |
| 256  | 2.64 | 2.62 | 0.55 | 0.50 | 12.62 | 12.60 |
| 384  | 3.05 | 2.83 | 0.56 | 0.50 | 10.94 | 11.07 |
| 512  | 4.59 | 4.70 | 0.55 | 0.50 | 17.77 | 17.53 |
| 768  | 4.24 | 4.21 | 0.56 | 0.50 | 14.79 | 14.55 |
| 1024 | 5.04 | 5.12 | 0.57 | 0.50 | 21.78 | 21.60 |

### What we see

1. **The three groups from the lecture show up clearly.** The pairs that share the same inner loop
   (`kij`/`ikj`, `ijk`/`jik`, `jki`/`kji`) have almost identical times, just like the slide predicts.
   The ranking is the same as the theory:

   | Group | Inner loop walks... | Misses/iter (theory) | Measured at n = 1024 |
   |---|---|---|---|
   | `kij`, `ikj` | along rows of B and C | 0.5 | **~0.5 cycles** |
   | `ijk`, `jik` | along a row of A, down a column of B | 1.25 | **~5 cycles** |
   | `jki`, `kji` | down columns of A and C | 2.0 | **~22 cycles** |

2. **The difference is huge.** At `n = 1024`, `kji` takes 5.3 seconds and `kij` takes 0.14 seconds.
   That is about **40× faster** for the exact same math, and only the loop order changed.

3. **Small matrices are fast for everyone.** At `n = 64` all three matrices together are
   3 × 64 × 64 × 8 bytes = 96 KB, which fits in the 128 KB L1 cache. Then there are almost no misses, so
   loop order matters much less. (We do not have a clear explanation for why `jki` is slower than `kji`
   at `n = 64` and `128`. These runs take only microseconds, so small effects matter a lot.)

4. **The bad orders get a big jump at n = 256.** The `jki`/`kji` curve goes from ~3 to ~12.6 cycles
   between `n = 192` and `n = 256`. When the inner loop walks down a column, the 15 elements next to
   each one in the same 128-byte line are only used in later iterations. If the line was thrown out
   of the cache before then, we miss again. Once the columns no longer stay in L1, every access is a
   miss and performance collapses (more on why it happens exactly at 256 below).

5. **The good orders (`kij`, `ikj`) stay flat at about 0.5 cycles** for every size, even 1024 where the
   three matrices are 24 MB, bigger than the 16 MB L2. Two reasons:
   - They read memory in order (stride 1), so each 128-byte line gives 16 useful doubles. The hardware
     **prefetcher** can also see the pattern and load lines before we need them.
   - The inner loop `c[i][j] += r * b[k][j]` is easy for the compiler to turn into **SIMD**
     (vector) instructions. We checked the assembly: clang uses `fmla.2d`, which does 2 multiply-adds
     in one instruction, and unrolls it 4 times. So one "iteration" costs less than 1 cycle.
     The `ijk` inner loop adds into one `sum` variable, so it cannot be vectorized this way.

### Comparing with the theory

The theory predicts misses in the ratio 0.5 : 1.25 : 2.0 (1 : 2.5 : 4). Our measured times have the
same order but are much more spread out (1 : 10 : 40). The simple model does not include:

- **What a miss costs.** A miss that hits in L2 is cheap, a miss to main memory is expensive. In the
  `jki`/`kji` case most misses go far down the memory hierarchy.
- **The prefetcher** helps sequential access a lot and column access almost not at all.
- **SIMD** makes the good loops even faster, as explained above.
- **The bigger cache line on the M5.** With 128-byte lines, row access misses only 1 in 16
  (theory with 64-byte lines: 1 in 8), while column access still misses every time. So the gap
  between good and bad orders should be even bigger on the M5 than on the Intel i7.

---

## Project 2: Tiling

![Tiling graph](results/mac/tile.png)

Cycles per inner loop iteration (lines = untiled versions for comparison):

| | n = 512 | n = 1000 | n = 1024 |
|---|---|---|---|
| untiled `kji` (worst) | 17.51 | 1.66 | 22.38 |
| untiled `ijk` | 4.39 | 3.16 | 5.07 |
| untiled `kij` (best) | **0.55** | **0.56** | **0.57** |
| tiled T = 8   | 1.32 | 1.54 | **1.53** |
| tiled T = 16  | **1.32** | 1.41 | 2.42 |
| tiled T = 32  | 2.27 | **1.34** | 5.17 |
| tiled T = 64  | 3.83 | 1.82 | 5.89 |
| tiled T = 128 | 3.83 | 2.19 | 5.81 |
| tiled T = 256 | 3.72 | 2.80 | 6.13 |

### What we see

1. **Tiling helps a lot compared to the same loop order without tiles.** The tiled code from the slides
   uses the `ijk` order inside each tile. With a good tile size it is **3.3× faster** than untiled `ijk`
   (1.53 vs 5.07 cycles at `n = 1024`) and **15× faster** than untiled `kji`. Keeping small blocks in
   the cache and reusing them (temporal locality) fixes most of the damage from the bad access pattern.

2. **Tiling did not beat the best untiled order (`kij`).** `kij` stays about 3× faster. On the M5,
   `kij` already uses the cache very well: sequential access, a strong prefetcher, a huge 16 MB L2,
   and SIMD. The tiled version still walks down a column of B in its innermost loop, so it cannot use
   SIMD. Tiling a `kij`-style inner loop would probably be faster still, but that was not part of our
   plan.

3. **Small tiles were best, which surprised us.** The formula from our plan says three tiles should
   fit in the cache: `3 × T² × 8 bytes ≤ cache size`.
   - For the 128 KB L1: `T ≤ 73`, so T = 8, 16, 32 and 64 should all fit.
   - For the 16 MB L2: `T ≤ 836`, so every tile size we tried fits.

   So by the formula T = 64 should be as good as or better than T = 8. Instead, at `n = 1024`,
   T = 8 is the best (1.53) and T ≥ 32 is no better than not tiling at all. The next section explains why.

### Why powers of two are bad: conflict misses

We added `n = 1000` to the tile test to check our explanation. **The results at 1000 and 1024 are very
different, even though the matrices are almost the same size:**

- Untiled `kji`: **1.66** cycles at `n = 1000`, but **22.38** at `n = 1024` (13× slower!)
- Tiled with T = 32: **1.34** at `n = 1000`, but **5.17** at `n = 1024`

The reason is in the first lecture slides: the cache decides *where* to put a line using the
**set index bits** in the middle of the address. When we walk down a column, each step jumps one row:
`n × 8` bytes. For `n = 1024` that is 8192 bytes = 2¹³, a power of two. Adding a power of two to an
address does not change the low bits, so **every element of the column gets the same set index**.
They all fight for the few "ways" (slots) in one set and push each other out, even though the rest
of the cache is empty. These are called **conflict misses**. The slides' simple model only counts
cold and capacity misses, and our tile formula assumes the whole cache can be used.

With `n = 1000` the jump is 8000 bytes, not a power of two, so the column elements spread over many
different sets and stay in the cache.

This also explains other results:
- The `jki`/`kji` jump happens exactly at **n = 256** (stride 2 KB, a power of two), and `n = 768`
  (not a power of two) is *faster* than `n = 512` in the loop order graph.
- In the tiled code, a T × T tile of B uses T rows that land in the same sets. With T = 8 only 8 lines
  compete, which fits. With T = 32 or more there are too many and the tile does not stay in cache, so
  larger tiles lose. At `n = 1000` the best tile is T = 32, closer to what the formula predicts.

The lesson: **a tile has to fit not only in the cache size but also in the cache's sets.** Real libraries
avoid this by copying tiles into a small separate buffer or by padding the rows (for example using
`n = 1032` for the row length instead of 1024).

---

## Summary

| Question | Answer from our M5 data |
|---|---|
| Does loop order matter? | Yes, a lot: up to **40×** between `kij` and `kji` at `n = 1024`. |
| Do the lecture's three groups appear? | Yes. Pairs with the same inner loop perform the same, ranked `kij/ikj` < `ijk/jik` < `jki/kji`. |
| Does tiling help? | Yes, it makes the `ijk` order **3.3×** faster at `n = 1024`. |
| Best tile size? | Small: T = 8 or 16 (T = 32 at n = 1000). Bigger tiles suffer from conflict misses. |
| Best overall? | Plain untiled `kij`/`ikj`. On the M5 it is already cache-friendly and uses SIMD. |
| Surprise? | Powers of two (n = 256, 512, 1024) are much slower because of conflict misses. |

## Limits of our measurements

- **No hardware miss counts yet.** We measured time and turned it into cycles using a clock speed of
  4.4 GHz that we estimated ourselves. Our explanations (prefetching, conflict misses) fit the timing
  data, especially the 1000-vs-1024 test, but we did not count misses directly. The README lists tools
  that can (Instruments on Mac, `perf` / VTune on Intel).
- **The compiler matters.** With `-O2`, clang uses SIMD for `kij`/`ikj` but not for the others. A
  different compiler or flags (for example MSVC on Windows) may give different absolute numbers. The
  ranking should stay the same.
- **Compared with Intel.** Before running on Intel we expected the cache effects to show up at smaller
  `n` there, because of its smaller caches and 64-byte lines. This was right: the `jki`/`kji` jump came
  at `n = 128` instead of 256. The best tile on Intel was T = 16 (formula for its 48 KB L1: `T ≤ 45`).
  See ANALYSIS_WINDOWS.md for the full comparison.
