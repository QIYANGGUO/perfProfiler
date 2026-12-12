#pragma once
/**
 * perf_profiler.h — Lightweight per-region cycles/instructions profiler.
 *
 * Measures retired instructions and elapsed cycles for a code region, then
 * derives CPI = cycles / instructions.
 *
 * Backends (selected automatically at compile time):
 *  - Linux (default): perf_event_open(2) with PERF_COUNT_HW_CPU_CYCLES and
 *    PERF_COUNT_HW_INSTRUCTIONS. This is used even on RISC-V Linux kernels
 *    that do not grant userspace direct access to the cycle/instret CSRs
 *    (rdcycle / rdinstret may trap with SIGILL when scounteren disables user
 *    access — as seen on the SpacemiT X60 board).
 *  - Bare-metal RISC-V (!__linux__ && __riscv): raw CSR reads via inline asm
 *    (rdcycle / rdcycleh / rdinstret / rdinstreth).
 *
 * Define PERF_PROFILER_USE_CSR  to force the raw-CSR backend on Linux.
 * Define PERF_PROFILER_NO_LINUX to disable the perf_event_open backend.
 *
 * Usage:
 *   perf_ctx_t ctx;
 *   perf_ctx_open(&ctx);
 *   perf_ctx_reset_and_start(&ctx);          // snapshot start counters
 *   // ... region to profile ...
 *   perf_result_t r = perf_ctx_stop_and_read(&ctx);
 *   perf_print("label", &r);
 *   perf_ctx_close(&ctx);
 */

#ifndef PERF_PROFILER_H
#define PERF_PROFILER_H

/* syscall() requires _GNU_SOURCE/_DEFAULT_SOURCE on glibc; define it early so
 * it takes effect even when this header is included first. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <stdint.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Backend selection                                                  */
/* ------------------------------------------------------------------ */
#if defined(PERF_PROFILER_USE_CSR)
  #define PERF_PROFILER_CSR 1
#elif defined(__linux__) && !defined(PERF_PROFILER_NO_LINUX)
  #define PERF_PROFILER_LINUX 1
#elif defined(__riscv)
  #define PERF_PROFILER_CSR 1
#endif

#if defined(PERF_PROFILER_LINUX)
  #include <sys/types.h>
  #include <unistd.h>
  #include <sys/syscall.h>
  #include <linux/perf_event.h>
  #include <errno.h>
#endif

/**
 * Context keeps start/end snapshots plus private backend state.
 */
typedef struct {
    uint64_t cycle_start;
    uint64_t inst_start;
    int      ok;        /* 1 if counters are available */
    /* Private backend state (perf_event_open file descriptors on Linux). */
    int      fd_cycle;
    int      fd_inst;
} perf_ctx_t;

/** Result of one measurement region. */
typedef struct {
    uint64_t cycles;
    uint64_t instructions;
    double   cpi;   /* Cycles Per Instruction = cycles / instructions */
} perf_result_t;

/* ------------------------------------------------------------------ */
/* Backend helpers                                                     */
/* ------------------------------------------------------------------ */
#if defined(PERF_PROFILER_LINUX)
static inline int _perf_event_open(struct perf_event_attr *attr, pid_t pid,
                                   int cpu, int group_fd, unsigned long flags) {
    return (int)syscall(__NR_perf_event_open, attr, pid, cpu, group_fd, flags);
}

static inline uint64_t _perf_linux_read(int fd) {
    uint64_t v = 0;
    if (read(fd, &v, sizeof(v)) != (ssize_t)sizeof(v))
        return 0;
    return v;
}
#endif

#if defined(PERF_PROFILER_CSR)
static inline uint64_t _perf_read_cycle(void) {
#if __riscv_xlen == 64
    uint64_t v;
    __asm__ volatile("rdcycle %0" : "=r"(v));
    return v;
#else
    uint32_t hi, lo, hi2;
    do {
        __asm__ volatile("rdcycleh %0" : "=r"(hi));
        __asm__ volatile("rdcycle %0" : "=r"(lo));
        __asm__ volatile("rdcycleh %0" : "=r"(hi2));
    } while (hi != hi2);
    return ((uint64_t)hi << 32) | lo;
#endif
}

static inline uint64_t _perf_read_instret(void) {
#if __riscv_xlen == 64
    uint64_t v;
    __asm__ volatile("rdinstret %0" : "=r"(v));
    return v;
#else
    uint32_t hi, lo, hi2;
    do {
        __asm__ volatile("rdinstreth %0" : "=r"(hi));
        __asm__ volatile("rdinstret %0" : "=r"(lo));
        __asm__ volatile("rdinstreth %0" : "=r"(hi2));
    } while (hi != hi2);
    return ((uint64_t)hi << 32) | lo;
#endif
}
#endif

/* ------------------------------------------------------------------ */
/* Public API                                                          */
/* ------------------------------------------------------------------ */

/**
 * Initialize profiler context.
 *
 * Returns 0 on success, -1 if no backend is available. On failure the context
 * is left disabled (ok == 0) and all measurement calls become no-ops.
 */
static inline int perf_ctx_open(perf_ctx_t *ctx) {
    memset(ctx, 0, sizeof(*ctx));
    ctx->fd_cycle = -1;
    ctx->fd_inst  = -1;

#if defined(PERF_PROFILER_LINUX)
    struct perf_event_attr pe;
    memset(&pe, 0, sizeof(pe));
    pe.type           = PERF_TYPE_HARDWARE;
    pe.size           = sizeof(pe);
    pe.disabled       = 0;   /* count immediately */
    pe.exclude_kernel = 1;   /* userspace-only counts */
    pe.exclude_hv     = 1;

    pe.config = PERF_COUNT_HW_CPU_CYCLES;
    ctx->fd_cycle = _perf_event_open(&pe, 0, -1, -1, 0);
    if (ctx->fd_cycle < 0) {
        fprintf(stderr, "[perf] perf_event_open(cycles) failed: errno=%d\n", errno);
        return -1;
    }

    pe.config = PERF_COUNT_HW_INSTRUCTIONS;
    ctx->fd_inst = _perf_event_open(&pe, 0, -1, -1, 0);
    if (ctx->fd_inst < 0) {
        fprintf(stderr, "[perf] perf_event_open(instructions) failed: errno=%d\n", errno);
        close(ctx->fd_cycle);
        ctx->fd_cycle = -1;
        return -1;
    }

    ctx->ok = 1;
    return 0;
#elif defined(PERF_PROFILER_CSR)
    ctx->ok = 1;
    return 0;
#else
    fprintf(stderr, "[perf] no cycle/instruction counters available on this target.\n");
    return -1;
#endif
}

/** Close context and release backend resources. Safe to call when ok == 0. */
static inline void perf_ctx_close(perf_ctx_t *ctx) {
#if defined(PERF_PROFILER_LINUX)
    if (ctx->fd_cycle >= 0) { close(ctx->fd_cycle); ctx->fd_cycle = -1; }
    if (ctx->fd_inst  >= 0) { close(ctx->fd_inst);  ctx->fd_inst  = -1; }
#endif
    ctx->cycle_start = 0;
    ctx->inst_start  = 0;
    ctx->ok = 0;
}

/** Capture region start counters. */
static inline void perf_ctx_reset_and_start(perf_ctx_t *ctx) {
    if (!ctx->ok) return;
#if defined(PERF_PROFILER_LINUX)
    ctx->cycle_start = _perf_linux_read(ctx->fd_cycle);
    ctx->inst_start  = _perf_linux_read(ctx->fd_inst);
#elif defined(PERF_PROFILER_CSR)
    ctx->cycle_start = _perf_read_cycle();
    ctx->inst_start  = _perf_read_instret();
#endif
}

/**
 * Capture region end counters and return deltas.
 * Safe to call when ok == 0 (returns zeroed result).
 */
static inline perf_result_t perf_ctx_stop_and_read(perf_ctx_t *ctx) {
    perf_result_t res = {0, 0, 0.0};
    if (!ctx->ok) return res;
#if defined(PERF_PROFILER_LINUX)
    uint64_t cycle_end = _perf_linux_read(ctx->fd_cycle);
    uint64_t inst_end  = _perf_linux_read(ctx->fd_inst);
#elif defined(PERF_PROFILER_CSR)
    uint64_t cycle_end = _perf_read_cycle();
    uint64_t inst_end  = _perf_read_instret();
#else
    return res;
#endif
    res.cycles       = cycle_end - ctx->cycle_start;
    res.instructions = inst_end  - ctx->inst_start;
    res.cpi = res.instructions ? (double)res.cycles / (double)res.instructions : 0.0;
    return res;
}

/** Print a labelled performance result line. */
static inline void perf_print(const char *label, const perf_result_t *r) {
    printf("[PERF] %-45s  cycles=%14" PRIu64
           "  insns=%14" PRIu64 "  CPI=%.4f\n",
           label, r->cycles, r->instructions, r->cpi);
}

#endif /* PERF_PROFILER_H */
