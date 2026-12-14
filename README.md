# perfProfiler

A lightweight RISC-V / Linux profiler for measuring code regions: it counts the
**cycles** and **retired instructions** of a region, and derives
**CPI = cycles / instructions**.

- Single header, pure C11, no external dependencies
- Automatic backend selection: Linux uses `perf_event_open(2)`, bare-metal RISC-V uses inline-asm CSR
- Simple API to measure any code region

## Requirements

- A C11 compiler and GNU Make
- Linux (uses `perf_event_open`) or bare-metal RISC-V (uses CSR)

## Quick Start

```bash
make run      # build and run locally
make deploy   # push to the remote RISC-V board (configure the remote platform in the Makefile) and run
```

## Usage

### Include

```c
#include "perf_profiler.h"
```

The library is header-only. Just add `-Iinclude` when compiling; no extra linking is needed.

### Basic Example

```c
#include "perf_profiler.h"

static int compute(int n) { /* code under test */ }

int main(void) {
    perf_ctx_t ctx;
    if (perf_ctx_open(&ctx) != 0) {
        /* no counters available on this platform */
        return 1;
    }

    perf_ctx_reset_and_start(&ctx);       /* record the start point */
    compute(1000);                         /* code under test */
    perf_result_t r = perf_ctx_stop_and_read(&ctx);

    perf_print("compute(1000)", &r);       /* print cycles / insns / CPI */
    perf_ctx_close(&ctx);
    return 0;
}
```

### API Reference

| Function | Description |
| --- | --- |
| `perf_ctx_open(ctx)` | Initialize the context; returns 0 on success, -1 on failure |
| `perf_ctx_close(ctx)` | Release resources; safe to call repeatedly |
| `perf_ctx_reset_and_start(ctx)` | Record the start point of a region |
| `perf_ctx_stop_and_read(ctx)` | Return the region delta `cycles` / `instructions` / `cpi` |
| `perf_print(label, &r)` | Print a labelled result line |

## Notes

- Counters are **per-process hardware counters**; results are affected by CPU frequency scaling, caches, and interrupt scheduling, so measure multiple times and take a stable value.
- The shorter the measured region, the larger the relative overhead of `reset_and_start` / `stop_and_read`.
- The Linux backend defaults to `exclude_kernel=1`, counting user-space only.
- When counters are unavailable, `perf_ctx_open` returns -1 and the other functions safely degrade to no-ops.
- You can reuse one `perf_ctx_t` to measure several regions: call `perf_ctx_reset_and_start` again before each region.

## Contributing

Contributions are welcome — feel free to open an issue or a pull request.
