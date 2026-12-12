# perfProfiler

轻量级 RISC-V / Linux 代码段性能测量库：统计某段代码的 **cycles（周期数）** 与
**instructions（已退休指令数）**，并计算 **CPI = cycles / instructions**。

- 单头文件、纯 C11、无外部依赖
- 自动选择后端：Linux 使用 `perf_event_open(2)`，裸机 RISC-V 使用内联汇编 CSR
- 简洁 API，可测量任意代码段

## 快速开始

```bash
make run      # 本地编译并运行
make deploy   # 推送到远程 RISC-V 板（在Makefile文件中配置远程平台）并运行
```

## 使用指南

### 引入

```c
#include "perf_profiler.h"
```

本库为 header-only，编译时添加 `-Iinclude` 即可，无需额外链接。

### 基本用法

```c
#include "perf_profiler.h"

static int compute(int n) { /* 被测代码 */ }

int main(void) {
    perf_ctx_t ctx;
    if (perf_ctx_open(&ctx) != 0) {
        /* 当前平台无可用计数器 */
        return 1;
    }

    perf_ctx_reset_and_start(&ctx);       /* 记录起点 */
    compute(1000);                         /* 被测代码段 */
    perf_result_t r = perf_ctx_stop_and_read(&ctx);

    perf_print("compute(1000)", &r);       /* 打印 cycles / insns / CPI */
    perf_ctx_close(&ctx);
    return 0;
}
```

### API 参考

| 函数 | 说明 |
| --- | --- |
| `perf_ctx_open(ctx)` | 初始化上下文；成功返回 0，失败返回 -1 |
| `perf_ctx_close(ctx)` | 释放资源，可安全重复调用 |
| `perf_ctx_reset_and_start(ctx)` | 记录测量区间起点 |
| `perf_ctx_stop_and_read(ctx)` | 返回区间差值 `cycles` / `instructions` / `cpi` |
| `perf_print(label, &r)` | 打印一行带标签的结果 |

## 注意事项

- 计数为**每进程硬件计数**，结果受 CPU 频率缩放、缓存、中断调度等影响，建议多次测量取稳定值。
- 测量区间越短，`reset_and_start` / `stop_and_read` 自身的开销占比越大。
- Linux 后端默认 `exclude_kernel=1`，只统计用户态计数。
- 计数器不可用时，`perf_ctx_open` 返回 -1，其余测量函数安全退化为无操作。
