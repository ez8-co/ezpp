<h1 align="center">ezpp</h1>

<p align="center">单头文件 C++ 性能剖析器。用宏测量作用域，用调用树和火焰图定位瓶颈。</p>

<p align="center">
  <a href="https://github.com/ez8-co/ezpp/actions/workflows/ci.yml"><img alt="构建和测试状态" src="https://github.com/ez8-co/ezpp/actions/workflows/ci.yml/badge.svg?branch=master"></a>
  <a href="LICENSE"><img alt="MIT License" src="https://img.shields.io/badge/license-MIT-31775b"></a>
  <img alt="C++11 and later" src="https://img.shields.io/badge/C%2B%2B-11%2B-3263a8">
</p>

<p align="center"><strong>简体中文</strong> · <a href="README.en.md">English</a></p>

[EZPP Bench](#ezpp-bench) · [什么时候用 ezpp](#什么时候用-ezpp) · [快速开始](#快速开始) · [报告与 Agent](#报告与-agent) · [协程调用链](#协程调用链) · [在线剖析](#在线剖析) · [Python](#python) · [性能实测](#性能实测) · [性能优化准则](#性能优化准则) · [构建验证](#构建验证) · [路线图](#路线图)

## EZPP Bench

[![EZPP Bench 实测矩阵。五种 Agent 框架读取四种剖析器报告，图中展示评分、耗时和 token 用量。](benchmarks/bench-matrix.zh-CN.png)](benchmarks/BENCH.md)

查看诊断评分、耗时、token 用量及复现步骤。[EZPP Bench 排行榜](benchmarks/BENCH.md)

把下面这段话复制给你的 Agent，安装用于分析 ezpp 剖析报告的 `ezpp-profile` 技能。

```text
请为当前 Agent 安装 ezpp-profile 技能。
如果当前工作区已有 ezpp 仓库，请使用其中的 .agents/skills/ezpp-profile 目录。
否则从 https://github.com/ez8-co/ezpp/tree/master/.agents/skills/ezpp-profile 获取。
请按当前 Agent 支持的方式安装，确认安装后的 SKILL.md 可以找到，并告诉我安装路径。
```

## 什么时候用 ezpp

**你能修改源码，并且想知道一次操作在哪一步慢下来。** 在关心的函数里加 `EZPP()`，打开调用树，再导出一份 JSON。报告直接给出函数名、源码位置、调用次数和耗时，也可以原样交给 Agent 分析。

在等待负载的对照实验里，ezpp 量到 `await_batch` 的 **1,200 次等待累计花了 3.79 秒**，占整轮耗时约 **67%**。同组 CPU 采样把 `scan_batch` 排在首位，适合回答哪个函数消耗了最多 CPU。若只能拿到现成的二进制，或想研究缓存未命中等硬件事件，可以用 VTune。 [看实测调用树](benchmarks/RESULTS.md#先看一个慢任务)

## 快速开始

把 `ezpp.hpp` 放进项目，使用 C++11 或更新版本编译。下面的示例采集一次嵌套调用，然后导出 JSON 和折叠栈。

```cpp
#include "ezpp.hpp"
#include <chrono>
#include <thread>

void read_batch() {
    EZPP_EX("read batch");
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

int main() {
    EZPP_ADD_OPTION(EZPP_OPT_FORCE_ENABLE | EZPP_OPT_CALL_TREE);
    {
        EZPP();
        read_batch();
    }
    return EZPP_SAVE_JSON("profile.json") && EZPP_SAVE_FOLDED("profile.folded") ? 0 : 1;
}
```

只开启 `EZPP_OPT_FORCE_ENABLE` 即可收集平铺统计。需要查看同线程内的嵌套作用域和成对的 `EZPP_BEGIN` / `EZPP_END` 时，再开启 `EZPP_OPT_CALL_TREE`。对象生命周期宏参与平铺统计。即时输出宏在结束时打印文本，开启调用树后也会记录调用路径。

## 报告与 Agent

| 需要看什么 | 入口 | 输出 |
| --- | --- | --- |
| 哪些埋点最耗时 | `EZPP_PRINT()` / `EZPP_SAVE(path)` | 文本报告、递归次数、热点标记 |
| 耗时在哪里、接下来测什么 | `ezpp::inst().snapshot_json()` / `EZPP_SAVE_JSON(path)` | 带版本的 UTF-8 JSON、调用树和细分建议 |
| 各调用路径的耗时分布 | `ezpp::inst().folded_stacks()` / `EZPP_SAVE_FOLDED(path)` | 以纳秒加权的折叠栈，可渲染为火焰图 |

### 火焰图和 JSON 示例

在等待负载中，`run_batches` 共耗时约 5.70 秒，其中 `await_batch` 占约 66.5%。火焰图的宽度表示墙钟耗时，包含等待。 [对照实测](benchmarks/RESULTS.md#先看一个慢任务)

![等待负载的墙钟火焰图，run_batches 上方是占约三分之二的 await_batch 和占约三分之一的 scan_batch](benchmarks/wait-flamegraph.svg)

下面是同一次采集的 JSON 调用树节选，耗时单位为纳秒。 [完整快照](benchmarks/RESULTS.json#L686)

```json
{
  "schema_version": 1,
  "call_tree": {
    "captured_ns": 5696356063,
    "nodes": [
      {"id": 1, "parent_id": 0, "name": "run_batches", "calls": 1, "self_ns": 1366803},
      {"id": 2, "parent_id": 1, "name": "prepare_queries", "calls": 1, "self_ns": 143600},
      {"id": 3, "parent_id": 1, "name": "await_batch", "calls": 1200, "self_ns": 3789886342},
      {"id": 4, "parent_id": 1, "name": "scan_batch", "calls": 24, "self_ns": 1904959318}
    ]
  }
}
```

排查热点时，可以先在本机生成摘要，再交给 Agent。默认输出三个热点，保留源码位置、调用次数、原始纳秒值和父调用链。开启调用树时按 `self_ns` 排序，平铺模式按 `wall_ns` 排序。查递归、跨路径汇总或更多调用路径时，读取完整的 `profile.json`。 [ezpp-profile 技能](.agents/skills/ezpp-profile/SKILL.md)

```sh
python tools/ezpp_hotspots.py profile.json
```

```sh
flamegraph.pl --countname nanoseconds profile.folded > profile.svg
```

<details>
<summary>JSON 字段和采集边界</summary>

- 先检查 `schema_version == 1`。`site_id` 在单个进程内标识埋点。两个文件导出函数都会返回写入是否成功。
- `sites[].wall_ns` 是同一埋点完成的墙钟时间，重叠调用合并计时。`wall_percent` 以本轮的 `elapsed_ns` 为分母，达到 20% 时标记为 `hotspot`。不同埋点可重叠，百分比可合计超过 100%。
- `recursive_calls` 统计同线程重复进入同一埋点的次数。`active_calls` 和 `active_wall_ns` 记录仍在运行的调用。
- `call_tree.nodes` 汇总线程和协程上的调用路径。`parent_id == 0` 表示根。`inclusive_ns` 包含子调用，`self_ns` 扣除已采集子调用的耗时。`captured_ns` 是所有路径的 `self_ns` 之和，可能累计重叠的墙钟耗时。
- 采集上限为 128 层和 4096 条路径。超限调用计入 `dropped_calls`，其耗时可能留在父节点的 `self_ns` 中。完整采集里，累计耗时达到 `captured_ns` 20% 的路径会给出 `hint`。自身耗时至少占一半时建议细分埋点（`split_scope`），其余热点建议看子调用（`inspect_children`）。
- `EZPP_CLEAR()` 开启新一轮，丢弃旧一轮的统计和仍在运行的作用域。运行中的快照按埋点分别采样。比对完整调用次数时，等工作线程结束后导出。

</details>

## 协程调用链

C++20 调度器可为每个协程句柄保留一个 `ezpp::coroutine_context`。开启 `EZPP_OPT_CALL_TREE`，在协程体内照常使用 `EZPP()`。调度器在每次恢复和销毁句柄时调用对应的上下文。

```cpp
ezpp::coroutine_context profile;
profile.resume(handle);
// 挂起后可由另一线程用同一个 profile 恢复。
profile.resume(handle);
profile.destroy(handle);
```

接口适用于初始即挂起的协程。上下文应由调度器持有，存活到句柄销毁之后。同一个句柄的恢复和销毁必须串行进行，跨线程时由调度器同步交接。各协程的调用路径从根开始，同一埋点组成的相同路径会汇总。挂起时间计入跨越 `co_await` 的作用域墙钟耗时。通过 `await_suspend` 返回其他句柄的对称转移绕过调度器接口，需要改为显式调度才能切换剖析上下文。 [示例与回归测试](test/coroutine.cpp)

## 在线剖析

在线剖析使用本机 IPC。Linux 和 macOS 用 Unix 域套接字，Windows 用具名管道。应用包含 `ezpp_live.hpp`，开启剖析后在自有线程中调用 `ezpp::serve_local(address, stop)`。要结束服务，设置原子停止标志并等待该线程退出。默认端点可由 `ezpp::local_endpoint()` 获得，其中包含进程 ID。应用的标准输入输出可照常使用。 [示例源码](test/live.cpp)

先构建示例并运行应用。按 Enter 可正常退出。

```sh
cmake -S test -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target ezpp_live
./build/ezpp_live /tmp/ezpp-demo.sock
```

需要 HTTP 时，在另一个终端启动 Python 3.9+ 桥接器。它连接现有进程，可独立启动和停止。

```sh
python tools/ezpp_live.py --socket /tmp/ezpp-demo.sock --port 7070
```

Windows 上分别运行以下两条命令。示例使用 Visual Studio 生成器的输出路径。

```powershell
.\build\Release\ezpp_live.exe '\\.\pipe\ezpp-demo'
python tools/ezpp_live.py --pipe '\\.\pipe\ezpp-demo' --port 7070
```

桥接器仅监听 `127.0.0.1`，启动时输出连接地址和本轮令牌。HTTP 请求需带 `Authorization: Bearer <token>`。本机 IPC 端点供同一用户访问。

| 端点 | 响应 |
| --- | --- |
| `GET /snapshot` | 当前 JSON 快照 |
| `GET /folded` | 可渲染为火焰图的折叠栈 |
| `GET /pprof` | gzip 压缩的原生 Go pprof 数据 |

直接通过 IPC 读取时，发送一行 `json` 或 `folded`。回复以 `ok` 或 `error` 开头，以空行结束。已有自定义传输可继续调用 `ezpp::serve_live(input, output)`。使用 MinGW 构建 IPC 服务时链接 `advapi32`。

为 `/folded` 和 `/pprof` 开启 `EZPP_OPT_CALL_TREE`。已有的离线快照也可以直接转换。

```sh
python tools/ezpp_pprof.py profile.json profile.pb.gz
go tool pprof -top profile.pb.gz
```

pprof 的权重是埋点自耗时，包含等待，并随线程数累加。

## Python

把 `ports/python` 加到模块搜索路径即可使用。Python 版本只依赖标准库，采用显式 `with` 埋点，支持跨线程平铺统计和同线程调用树。它生成的 JSON 可用同一个 Agent 技能分析，也可转换为 Go pprof。 [Python 实现](ports/python/ezpp.py)

```python
from pathlib import Path
from ezpp import Profiler

profiler = Profiler(call_tree=True)
with profiler.scope("process batch"):
    result = sum(range(100_000))
Path("profile.json").write_text(profiler.snapshot_json(), encoding="utf-8")
```

## 性能实测

- **ezpp 采集开销**。哈希路径索引将调用树采集开销从 169 降到 153 ns/作用域。
- **示例程序的优化收益**。把重复线性查找改为成员索引后，合成 CPU 负载从 3.89 s 降到 3.33 ms，结果校验和一致。 [对照实测](benchmarks/RESULTS.md)

WSL2、GCC 14.2、musl 1.2.5、`-O3`。用同一份基准交替测改动前后各五轮，取中位数。 [复测方法](benchmarks/RESULTS.md#采集开销复测)

| 场景 | 每轮埋点次数 | 优化前 | 优化后 |
| --- | ---: | ---: | ---: |
| 单线程平铺 | 2,000,000 | 134 ns/次 | **121 ns/次** |
| 4 个线程平铺，争用同一埋点 | 1,600,000 | 794 ns/次 | **448 ns/次** |
| 单线程平铺，同一埋点递归 11 层 | 2,200,000 | 125 ns/次 | **60 ns/次** |
| 单线程调用树 | 2,200,000 | 208 ns/次 | **188 ns/次** |

平铺采集用每个埋点的互斥锁合并重叠计时。x86-64 Linux 上锁竞争时先短暂自旋，再阻塞等待。关闭调用树时，递归进入和退出内层作用域可复用外层计时。

## 性能优化准则

> [!IMPORTANT]
> **先度量，再优化，改完用同样的负载复测。** 《重构——改善现有代码的设计》第 69 页提醒读者，即使充分了解系统，也应实际度量性能。

- 第一个层次是语法层面，要基础扎实，《Efficient C++》、《More Efficient C++》、《Effective C++》、《More Effective C++》熟读于心，不要在语法上产生不必要的性能损耗，回头再来改，成本就大了，比如迭代器前++、RVO/NRVO、内联、避免多余拷贝等等。
- 第二个层次是常规的算法改进、流程优化等等，比如加位图、树改HASH、递归改循环、分支预测、缓存行、并行、异步、批量等等。
- 第三个层次是架构层面的改进，直接去除不必要的流程、模块等等，毕竟没有比不存在的东西性能更快的了。
- 第四个层次是直接加机器（scale-out）或者升级机器配置（scale-up），人力成本可能要比机器贵很多，而很多机器实际是空闲的，没必要去为了抠性能重构现有已经稳定运行的系统，容易引入风险（这条看业务场景，公有云、互联网业务适用，嵌入式、私有云、依赖低成本机器资源的业务不适用）。

## 构建验证

```sh
cmake -S test -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

用支持 `<coroutine>` 的 C++20 编译器构建时，可在配置命令中加 `-DEZPP_TEST_COROUTINES=ON`。GitHub Actions 在 Windows 和 Linux 上运行这些测试及 Bench 自测。

## 路线图

- [x] 递归提示、热点标记、耗时百分比和基于自耗时的细分建议
- [x] 树形调用链、JSON 快照、FlameGraph 折叠栈和 Agent 技能
- [x] 在线剖析（Unix 域套接字 / Windows 具名管道、独立 HTTP 桥接）与原生 Go pprof 导出
- [x] Python 埋点版本，共用 JSON 格式
- [x] 调度器显式恢复的 C++20 协程调用链
