# ezpp 对照实测

## 先看一个慢任务

这个任务同时等待和计算。ezpp 的调用树显示了整轮耗时和最耗时的两个分支。

```text
run_batches       5.696 s  整轮耗时
├─ await_batch    3.790 s  自耗时，1,200 次调用
└─ scan_batch     1.905 s  自耗时，   24 次调用
```

如果想**缩短用户等待的时间**，先检查 `await_batch` 为什么调用了 1,200 次。如果想**减少 CPU 消耗**，先检查 `scan_batch` 的重复线性查找。这组实验里，VTune、gProfiler 和 gperftools 都将 `scan_batch` 列为 CPU 热点。加好埋点后，ezpp 的 JSON 一次给出调用路径、次数、耗时和源码位置，方便直接定位到要检查的函数。 [等待函数源码](profile_case.cpp#L41) · [实测快照](RESULTS.json)

实验记录了采集时间、热点和优化收益。接入用时和人工诊断用时还需单独测量。Agent 对比使用的是同一份 ezpp 快照，衡量各 harness 的解读表现。

## 测试环境

2026 年 11 月 30 日。剖析器和工作负载在同一台 Intel Xeon E5-2696 v4 上运行，环境为 WSL2、Ubuntu 24.04 用户空间、GCC 13.3。二进制以 `-O3 -g -fno-omit-frame-pointer -pthread` 编译。Agent CLI 在 Windows 本机连接同一台 CPU 上的本地模型。

## 负载和判分

| 负载 | 每轮做什么 | 已知瓶颈 |
| --- | --- | --- |
| CPU，64 轮 | 在 8,192 项中反复查找同一批 32,768 个键 | `scan_batch` 的线性查找 |
| 等待，24 轮 | 每轮在查找前等待 50 次 | `await_batch` 占最长墙钟时间，`scan_batch` 消耗最多 CPU |

优化实现为键建立一次成员索引，查询改为一次索引读取。同一负载下四种 ezpp 配置和优化实现均校验结果。CPU 校验和为 `3174282190318022016`，等待负载为 `10463002056765874192`。计时从调用工作负载开始，到最后一个作用域结束。 [负载源码](profile_case.cpp) · [计时脚本](compare.py)

## 开销与优化收益

每种配置交错运行五次，表内取中位数。

| 配置 | CPU 负载 | 等待负载 |
| --- | ---: | ---: |
| 原实现，采集关闭 | 3.890 s | 5.723 s |
| 原实现，ezpp 平铺 | 3.969 s | 5.730 s |
| 原实现，ezpp 调用树 | 3.860 s | 5.696 s |
| 成员索引，采集关闭 | **3.329 ms** | **3.804 s** |

索引让 CPU 负载的进程总耗时从 3.894 s 降到 7.487 ms，等待负载的工作负载耗时缩短约 33.5%。复采时，CPU 负载的 `index_batch` 自耗时约 2.58 ms，等待负载的 `await_batch` 仍居墙钟热点首位。这些收益对应固定键域的合成负载。原实现各剖析模式之间的波动大于这批粗粒度埋点预计的采集成本。

独立微基准预热 2,047 条路径，每轮采集 220 万个作用域，共五轮。用哈希索引查找调用路径后，中位数从 **169.13 降至 152.73 ns/作用域**，减少 **9.7%**。同一组编译的平铺测量为单线程 88.99 → 88.40 ns/作用域，4 线程争用同一埋点为 331.69 → 333.08 ns/作用域。 [微基准源码](capture_cost.cpp)

### 采集开销复测

同一台 x86-64 主机的 WSL2，GCC 14.2、musl 1.2.5。用改动前后的头文件分别编译同一基准。每个场景交替测两版各五轮，取中位数。此前与 `236b731` 比较的四线程结果为 397 → 756 ns/作用域，属于另一批测量。

| 场景 | 优化前（ns/作用域） | 优化后（ns/作用域） |
| --- | ---: | ---: |
| `flat1`，单线程 | 134.06 | 120.98 |
| `flat4`，四线程争用同一埋点 | 793.89 | 448.13 |
| `flat_recursive`，单线程在同一埋点递归 11 层 | 124.59 | 60.20 |
| `tree`，单线程调用树 | 208.23 | 188.43 |
| `flat4`，四线程绑定到同一个逻辑 CPU | 236.28 | 113.75 |

未限制 CPU 亲和性的 `flat4` 中，进程 CPU 时间中位数从 4.223 s 降到 1.237 s。构建后分别以 `flat1`、`flat4`、`flat_recursive` 或 `tree` 为参数运行。绑定一个逻辑 CPU 的测试对两版使用相同的进程亲和性。 [微基准源码](capture_cost.cpp)

```sh
g++ -std=c++11 -O3 -pthread benchmarks/capture_cost.cpp -o /tmp/ezpp-capture-cost
/tmp/ezpp-capture-cost flat4
```

## 剖析器对照

报告同时覆盖 Google gperftools 的 CPU profiler 和 Intel/Granulate gProfiler。ezpp 的树按埋点墙钟自耗时排序，CPU 采样工具按它们采到的 CPU 活动排序。等待负载分别核对这两种指标。 [Google gperftools](https://github.com/gperftools/gperftools) · [Intel gProfiler](https://github.com/intel/gprofiler)

| 工具 | CPU 负载定位 | 等待负载定位 | 采集耗时 |
| --- | --- | --- | --- |
| ezpp 调用树 | `scan_batch` | 墙钟 `await_batch` | 进程总耗时中位数 3.863 / 5.700 s，首轮同时导出快照 |
| Google gperftools 2.15 | CPU `scan_batch` | CPU `scan_batch` | 工作负载 3.799 / 5.226 s，文本分析另需约 0.170 s |
| Intel gProfiler 1.57.1 | CPU `scan_batch` | CPU `scan_batch` | 工作负载 3.884 / 5.464 s，采集器 9.772 / 9.759 s |
| Intel VTune 2026.7 | CPU `scan_batch` | CPU `scan_batch` | 工作负载 3.734 / 5.778 s，采集器 8.991 / 11.247 s，另需 2.273 / 2.122 s 导出热点报告 |

三种 CPU 采样工具在每种负载各运行三次，`scan_batch` 均排在 CPU 热点首位。gperftools 在等待负载中把 97.9%–99.4% 的样本归到它。gProfiler 用 `cpu-clock`、99 Hz 和 2 s 采样窗，等待负载捕获的 46–48 个样本中有 45–47 个经过它。

VTune 采用 Hotspots 软件采样。当前主机的默认硬件特征洞察初始化失败，显式关闭 `enable-characterization-insights` 后才完成六次采集。gProfiler 的目标在采集器就绪后再进入计时段，采集器耗时包含启动和生成折叠栈。 [逐轮数据与报告摘要](RESULTS.json)

## Agent harness

每个 harness 对两份固定输入各运行三次。两者使用相同的 Qwen3-4B-Instruct-2507 Q4_K_M 本地模型（llama.cpp b12864）和技能指令。每次要求给出最主要的函数、精确的 `self_ns` 和下一步诊断。耗时包含 CLI 启动和推理。瓶颈和数值判分可从附有解释的响应中抽取 JSON，严格格式分单独计算。 [Agent 对比脚本](agent_compare.py) · [技能](../.agents/skills/ezpp-profile/SKILL.md)

| Harness | CPU Top‑1 | 等待 Top‑1 | 自耗时数值正确 | 严格 JSON | CLI 耗时中位数 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Codex CLI 0.171.0-alpha.13.2，默认工具集 | 3/3 | 0/3 | 3/6 | 1/6 | 112.71 s |
| Claude Code 2.1.332，限制模式 | 3/3 | 3/3 | 6/6 | 6/6 | 13.36 s |

Codex 在三个等待案例中都选中了外层 `run_batches`。这个作用域几乎包含整轮耗时，自耗时只有 1.37 ms，而 `await_batch` 自耗时为 3.790 s。这组结果衡量固定输入和本机模型配置，并记录了 Agent 是否能同时给出正确函数与可自动读取的结果。

## 复现

```sh
g++ -std=c++11 -O3 -g -fno-omit-frame-pointer -pthread benchmarks/profile_case.cpp -o /tmp/profile_case
python3 benchmarks/compare.py /tmp/profile_case /tmp/ezpp-results --cpu-rounds 64 --wait-rounds 24
python3 benchmarks/compare_native.py /tmp/profile_case /tmp/native-results \
  --vtune /path/to/vtune --gprofiler /path/to/gprofiler --libprofiler /path/to/libprofiler.so.0
python3 benchmarks/agent_compare.py /tmp/ezpp-results --codex /path/to/codex --claude /path/to/claude \
  --origin http://127.0.0.1:8080 --model ezpp-qwen3-4b --codex-default-tools
```

Agent 对比用同一个提供 OpenAI Responses 和 Anthropic Messages 接口的本机模型服务。服务启用认证时，通过 `EZPP_EVAL_API_KEY` 提供密钥。原生 profiler 的运行器会保留各轮工作负载输出和报告。 [采集脚本](compare_native.py)
