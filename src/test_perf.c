/**
 * test_perf.c — Test suite for perf_profiler.h
 *
 * Exercises the public API of the profiler and validates that the counters
 * report sane values. Run with:
 *   make run          (native)
 *   make deploy       (push to the remote RISC-V board and run over SSH)
 */
#include <stddef.h>
#include <stdio.h>
#include <stdint.h>
#include <inttypes.h>
#include <string.h>

#include "perf_profiler.h"

static int g_pass = 0;
static int g_fail = 0;

#define SECTION(t)  printf("\n== %s ==\n", t)

#define CHECK(cond, name)                                              \
    do {                                                               \
        if (cond) { g_pass++; printf("  [PASS] %s\n", name); }         \
        else      { g_fail++; printf("  [FAIL] %s\n", name); }         \
    } while (0)

/* Result sink keeps the compiler from optimizing away measured work. */
static volatile uint64_t g_sink;

/* A small, deterministic ALU workload. noinline keeps its code isolated. */
static __attribute__((noinline)) uint64_t workload(size_t n) {
    uint64_t acc = 0x9e3779b97f4a7c15ULL;
    for (size_t i = 0; i < n; i++) {
        acc ^= acc << 13;
        acc ^= acc >> 7;
        acc ^= acc << 17;
    }
    return acc;
}

static void test_lifecycle(void) {
    SECTION("lifecycle");
    perf_ctx_t ctx;
    int rc = perf_ctx_open(&ctx);

    CHECK((rc == 0) == (ctx.ok == 1), "ok flag matches open() result");
    if (rc == 0) {
        CHECK(ctx.ok == 1, "perf_ctx_open() succeeds");
    } else {
        printf("  [SKIP] counters unavailable on this target\n");
    }

    perf_ctx_close(&ctx);
    CHECK(ctx.ok == 0, "perf_ctx_close() clears ok");

    perf_result_t r = perf_ctx_stop_and_read(&ctx);
    CHECK(r.cycles == 0 && r.instructions == 0 && r.cpi == 0.0,
          "stop_and_read() on closed ctx returns zeros");
}

static void test_measure(void) {
    SECTION("measurement");
    perf_ctx_t ctx;
    if (perf_ctx_open(&ctx) != 0) {
        printf("  [SKIP] counters unavailable on this target\n");
        return;
    }

    /* 1) near-empty region: a few instructions of read/syscall overhead. */
    perf_ctx_reset_and_start(&ctx);
    perf_result_t empty = perf_ctx_stop_and_read(&ctx);
    perf_print("empty region", &empty);
    CHECK(empty.instructions > 0, "empty region counts >0 instructions");
    CHECK(empty.instructions < 100000, "empty region instruction count is small");

    /* 2) real workloads of different sizes. */
    perf_ctx_reset_and_start(&ctx);
    g_sink = workload(1u << 16);
    perf_result_t small = perf_ctx_stop_and_read(&ctx);
    perf_print("workload(1<<16)", &small);

    perf_ctx_reset_and_start(&ctx);
    g_sink = workload(1u << 20);
    perf_result_t large = perf_ctx_stop_and_read(&ctx);
    perf_print("workload(1<<20)", &large);

    CHECK(small.instructions > 1000, "workload(1<<16) counts >1000 instructions");
    CHECK(large.instructions > small.instructions,
          "larger workload -> more instructions");
    CHECK(large.cycles > small.cycles,
          "larger workload -> more cycles");
    CHECK(small.cpi > 0.0 && small.cpi < 100.0,
          "CPI is a finite positive number");

    perf_ctx_close(&ctx);
}

static void test_print(void) {
    SECTION("perf_print");
    perf_result_t r = {123456789, 987654321, 0.125};
    perf_print("demo result", &r);
    CHECK(1, "perf_print() executes without crashing");
}

int main(void) {
    printf("perf_profiler test suite\n");

    test_lifecycle();
    test_measure();
    test_print();

    printf("\n-----------------------------------------------\n");
    printf("TOTAL: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
