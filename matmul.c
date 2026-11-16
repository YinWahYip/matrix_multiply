/*
 * matmul.c - Matrix multiplication cache experiments
 *
 * Project 1: the six loop orders (ijk, jik, kij, ikj, jki, kji)
 * Project 2: tiled (blocked) matrix multiplication with tile size T
 *
 * Usage:
 *   ./matmul test     check that every version gives the right answer
 *   ./matmul perm     time the 6 loop orders for n = 64 ... 1024   (CSV output)
 *   ./matmul tile     time tiled version for n = 512, 1000, 1024 and T = 8 ... 256 (CSV output)
 *
 * Matrices are stored as one flat array in row-major order:
 *   element (i, j) of an n x n matrix is at index i*n + j
 */

#define _POSIX_C_SOURCE 200112L /* needed for posix_memalign on Linux */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

#ifdef _WIN32
#include <malloc.h> /* _aligned_malloc on Windows */
#endif

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

/* Allocate n*n doubles, aligned to 128 bytes (one Apple M5 cache line,
 * two Intel cache lines), so every row starts at the same place in a line. */
static double *alloc_matrix(int n)
{
    size_t bytes = (size_t)n * n * sizeof(double);
    void *p = NULL;
#ifdef _WIN32
    p = _aligned_malloc(bytes, 128);
#else
    if (posix_memalign(&p, 128, bytes) != 0) p = NULL;
#endif
    if (p == NULL) {
        printf("out of memory\n");
        exit(1);
    }
    return (double *)p;
}

static void free_matrix(double *m)
{
#ifdef _WIN32
    _aligned_free(m);
#else
    free(m);
#endif
}

static void fill_random(double *m, int n)
{
    for (int i = 0; i < n * n; i++)
        m[i] = (double)rand() / RAND_MAX;
}

/* Current time in seconds (timespec_get works on macOS, Linux and Windows) */
static double now(void)
{
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

/* ------------------------------------------------------------------ */
/* Project 1: the six loop orders (same code as the lecture slides)    */
/* All versions compute C = C + A * B. C must start at zero.           */
/* ------------------------------------------------------------------ */

void mm_ijk(double *a, double *b, double *c, int n)
{
    for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++) {
            double sum = c[i*n + j];
            for (int k = 0; k < n; k++)
                sum += a[i*n + k] * b[k*n + j];
            c[i*n + j] = sum;
        }
}

void mm_jik(double *a, double *b, double *c, int n)
{
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            double sum = c[i*n + j];
            for (int k = 0; k < n; k++)
                sum += a[i*n + k] * b[k*n + j];
            c[i*n + j] = sum;
        }
}

void mm_kij(double *a, double *b, double *c, int n)
{
    for (int k = 0; k < n; k++)
        for (int i = 0; i < n; i++) {
            double r = a[i*n + k];
            for (int j = 0; j < n; j++)
                c[i*n + j] += r * b[k*n + j];
        }
}

void mm_ikj(double *a, double *b, double *c, int n)
{
    for (int i = 0; i < n; i++)
        for (int k = 0; k < n; k++) {
            double r = a[i*n + k];
            for (int j = 0; j < n; j++)
                c[i*n + j] += r * b[k*n + j];
        }
}

void mm_jki(double *a, double *b, double *c, int n)
{
    for (int j = 0; j < n; j++)
        for (int k = 0; k < n; k++) {
            double r = b[k*n + j];
            for (int i = 0; i < n; i++)
                c[i*n + j] += a[i*n + k] * r;
        }
}

void mm_kji(double *a, double *b, double *c, int n)
{
    for (int k = 0; k < n; k++)
        for (int j = 0; j < n; j++) {
            double r = b[k*n + j];
            for (int i = 0; i < n; i++)
                c[i*n + j] += a[i*n + k] * r;
        }
}

/* ------------------------------------------------------------------ */
/* Project 2: tiled matrix multiplication (from the lecture slide)     */
/* Three outer loops walk over T x T tiles, three inner loops do a     */
/* small T x T matrix multiply. MIN handles n not divisible by T.      */
/* ------------------------------------------------------------------ */

#define MIN(x, y) ((x) < (y) ? (x) : (y))

void mm_tiled(double *a, double *b, double *c, int n, int T)
{
    for (int i = 0; i < n; i += T)
        for (int j = 0; j < n; j += T)
            for (int k = 0; k < n; k += T)
                /* T x T mini matrix multiplication */
                for (int i1 = i; i1 < MIN(i + T, n); i1++)
                    for (int j1 = j; j1 < MIN(j + T, n); j1++)
                        for (int k1 = k; k1 < MIN(k + T, n); k1++)
                            c[i1*n + j1] += a[i1*n + k1] * b[k1*n + j1];
}

/* ------------------------------------------------------------------ */
/* Table of the six loop orders, so we can loop over them              */
/* ------------------------------------------------------------------ */

typedef void (*mm_func)(double *, double *, double *, int);

static const char *perm_names[6] = { "ijk", "jik", "kij", "ikj", "jki", "kji" };
static mm_func perm_funcs[6] = { mm_ijk, mm_jik, mm_kij, mm_ikj, mm_jki, mm_kji };

/* ------------------------------------------------------------------ */
/* Timing                                                              */
/* ------------------------------------------------------------------ */

/* Time one multiplication (perm >= 0: loop order, perm < 0: tiled with T).
 * Small matrices finish too fast to time, so we repeat the multiply
 * until at least ~0.2 s has passed. We do this 3 times and keep the
 * fastest run (least disturbed by other programs).
 * Returns seconds for ONE multiplication. */
static double time_mm(int perm, int T, double *a, double *b, double *c, int n)
{
    double best = 1e30;
    for (int trial = 0; trial < 3; trial++) {
        int reps = 0;
        double start = now(), elapsed;
        do {
            memset(c, 0, (size_t)n * n * sizeof(double));
            if (perm >= 0) perm_funcs[perm](a, b, c, n);
            else           mm_tiled(a, b, c, n, T);
            reps++;
            elapsed = now() - start;
        } while (elapsed < 0.2);
        if (elapsed / reps < best) best = elapsed / reps;
    }
    return best;
}

/* ------------------------------------------------------------------ */
/* Modes                                                               */
/* ------------------------------------------------------------------ */

/* Compare c against the reference result; return 1 if they match */
static int same(double *c, double *ref, int n)
{
    for (int i = 0; i < n * n; i++)
        if (fabs(c[i] - ref[i]) > 1e-9 * n) return 0;
    return 1;
}

static int run_tests(void)
{
    int sizes[] = { 1, 7, 64, 100, 129 };
    int tiles[] = { 1, 8, 16, 32, 50, 256 };
    int failed = 0;

    for (int s = 0; s < 5; s++) {
        int n = sizes[s];
        double *a = alloc_matrix(n), *b = alloc_matrix(n);
        double *c = alloc_matrix(n), *ref = alloc_matrix(n);
        fill_random(a, n);
        fill_random(b, n);

        /* Reference: the plain textbook definition C[i][j] = sum_k A[i][k]*B[k][j] */
        for (int i = 0; i < n; i++)
            for (int j = 0; j < n; j++) {
                double sum = 0.0;
                for (int k = 0; k < n; k++) sum += a[i*n + k] * b[k*n + j];
                ref[i*n + j] = sum;
            }

        for (int p = 0; p < 6; p++) {
            memset(c, 0, (size_t)n * n * sizeof(double));
            perm_funcs[p](a, b, c, n);
            int ok = same(c, ref, n);
            printf("n=%-4d %-10s %s\n", n, perm_names[p], ok ? "OK" : "FAIL");
            failed += !ok;
        }
        for (int t = 0; t < 6; t++) {
            memset(c, 0, (size_t)n * n * sizeof(double));
            mm_tiled(a, b, c, n, tiles[t]);
            int ok = same(c, ref, n);
            printf("n=%-4d tiled T=%-3d %s\n", n, tiles[t], ok ? "OK" : "FAIL");
            failed += !ok;
        }
        free_matrix(a); free_matrix(b); free_matrix(c); free_matrix(ref);
    }
    printf(failed ? "\n%d TESTS FAILED\n" : "\nAll tests passed\n", failed);
    return failed ? 1 : 0;
}

static void run_perm(void)
{
    int sizes[] = { 64, 128, 192, 256, 384, 512, 768, 1024 };
    printf("kernel,n,T,seconds,ns_per_iter\n");
    for (int s = 0; s < 8; s++) {
        int n = sizes[s];
        double *a = alloc_matrix(n), *b = alloc_matrix(n), *c = alloc_matrix(n);
        fill_random(a, n);
        fill_random(b, n);
        for (int p = 0; p < 6; p++) {
            double t = time_mm(p, 0, a, b, c, n);
            double iters = (double)n * n * n; /* inner loop runs n^3 times */
            printf("%s,%d,0,%.6f,%.4f\n", perm_names[p], n, t, t / iters * 1e9);
            fflush(stdout);
        }
        free_matrix(a); free_matrix(b); free_matrix(c);
    }
}

static void run_tile(void)
{
    /* 1000 is added as a "not a power of two" comparison for 1024 */
    int sizes[] = { 512, 1000, 1024 };
    int tiles[] = { 8, 16, 32, 64, 128, 256 };
    int base[]  = { 0, 2, 5 }; /* untiled ijk, kij (best), kji (worst) to compare against */
    printf("kernel,n,T,seconds,ns_per_iter\n");
    for (int s = 0; s < 3; s++) {
        int n = sizes[s];
        double iters = (double)n * n * n;
        double *a = alloc_matrix(n), *b = alloc_matrix(n), *c = alloc_matrix(n);
        fill_random(a, n);
        fill_random(b, n);
        for (int x = 0; x < 3; x++) {
            double t = time_mm(base[x], 0, a, b, c, n);
            printf("%s,%d,0,%.6f,%.4f\n", perm_names[base[x]], n, t, t / iters * 1e9);
            fflush(stdout);
        }
        for (int x = 0; x < 6; x++) {
            double t = time_mm(-1, tiles[x], a, b, c, n);
            printf("tiled,%d,%d,%.6f,%.4f\n", n, tiles[x], t, t / iters * 1e9);
            fflush(stdout);
        }
        free_matrix(a); free_matrix(b); free_matrix(c);
    }
}

int main(int argc, char **argv)
{
    srand(42);
    if (argc == 2 && strcmp(argv[1], "test") == 0) return run_tests();
    if (argc == 2 && strcmp(argv[1], "perm") == 0) { run_perm(); return 0; }
    if (argc == 2 && strcmp(argv[1], "tile") == 0) { run_tile(); return 0; }
    printf("usage: %s test | perm | tile\n", argv[0]);
    return 1;
}
