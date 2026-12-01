# ezpp Bench

Agent harness × profiler。每格依次显示 **评分 / 耗时中位数 / token 中位数**。行按四列均分降序排列，同分并列。列也按完整参评行的平均分降序排列。

| 排名 | Harness | 平均评分 | ezpp | Intel VTune | gperftools | gProfiler |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | ZimaOS-Blue | **66.25** | **100.0** / 16.85 s / 6,869.5 | **55.0** / 13.34 s / 6,083.5 | **55.0** / 11.08 s / 5,608.5 | **55.0** / 10.80 s / 5,522.5 |
| 2 | Codex CLI | **53.75** | **100.0** / 4.48 s / 3,057.5 | **55.0** / 4.20 s / 2,834 | **55.0** / 3.78 s / 2,668.5 | **5.0** / 3.62 s / 2,606 |
| 3 | OpenClaw | **43.75** | **100.0** / 16.00 s / 4,043 | **50.0** / 15.06 s / 3,812 | **5.0** / 15.12 s / 3,653 | **20.0** / 14.76 s / 3,594.5 |
| 4 | Claude Code | **40.00** | **100.0** / 2.01 s / 991.5 | **55.0** / 1.80 s / 767.5 | **5.0** / 1.39 s / 594 | **0.0** / 1.36 s / 536 |
| 5 | DeepSeekHarness | **32.50** | **100.0** / 25.85 s / 6,957.5 | **10.0** / 25.58 s / 6,763.5 | **10.0** / 24.28 s / 6,608 | **10.0** / 24.12 s / 6,577.5 |

## 评分口径

每种 harness 读取四种 profiler 的固定实测报告。每列两题，各跑一轮，分别找 CPU 负载中的热点，以及等待负载中墙钟自耗时最高的函数。VTune Hotspots 软件采样、gProfiler 和 gperftools 的等待报告只包含 CPU 数据，正确返回三个 `null` 得 30 分。

- **70 分**给答对热点函数。
- **20 分**给准确报出原始数值和单位，或在缺少所问指标时明确返回空值。
- **10 分**给符合约定结构的纯 JSON。

模型服务和 Blue 服务启动后开始计时，耗时覆盖每次 harness 调用、推理和结果读取。表中 token 为答题回合的输入与输出之和。各 harness 上报的用量用 llama.cpp 日志核对。Blue 的实际用量按发送给模型的请求、对话模板和推理日志匹配。已匹配的模型任务号保存在逐题记录中，连接探测与后台标题生成单独排除。DeepSeekHarness 等框架的附加调用另记为 `auxiliary_usage`。 [逐题数据](BENCH.jsonl) · [输入与判分键](MATRIX_INPUTS.json) · [采集器实测](RESULTS.md)

## 测试环境

本轮在 Windows 上串行复跑 40 次，用同一台 Intel Arc A770 的 Vulkan 后端运行 Qwen3-4B-Instruct-2507 Q4_K_M。五种 harness 共用 llama.cpp b12864、16,384 token 上下文、温度 0、种子 42 和关闭提示词缓存的配置。四种剖析器的输入报告、题目和判分规则沿用上一轮。本轮耗时适合横向比较，上一轮 CPU 数据使用了不同的推理配置。

Claude Code 2.1.332、Codex CLI 0.171.0-alpha.13.2、OpenClaw 2026.3.13 和 DeepSeekHarness 0.2.2-rc.5 沿用上一轮版本。ZimaOS-Blue 从正式标签 `0.11.1` 的源码（`d953ad2b`）构建 Windows 版本，通过流式会话接口调用。 [Blue 0.11.1](https://github.com/IceWhaleTech/ZimaOS-Blue/releases/tag/0.11.1)

## 技能与热点摘要的开销

比较「旧技能 + 完整 JSON」和「短技能 + 本机热点摘要」。原对照把技能文件从 4,199 缩至 1,455 字节，发现阶段的描述从 170 缩至 84 字节。Blue 0.11.1 复测使用仓库当前的 1,475 字节短技能。摘要默认保留前三个热点。

五种 harness 分批串行使用本机 Qwen3-4B-Instruct-2507 Q4_K_M 和 llama.cpp b12864，关闭提示词缓存。每种输入对 CPU 与等待快照各跑一次，要求仅凭给出的证据返回热点函数和精确纳秒值。下表取两题的中位数，token 为答题回合的输入与输出之和，耗时含 harness 调用和本机摘要生成。20 次运行均答对热点和数值，并返回约定格式的 JSON。 [逐题记录](SKILL_AB.jsonl) · [摘要工具](../tools/ezpp_hotspots.py)

| Harness | token 优化前 → 优化后 | 耗时优化前 → 优化后 |
| --- | ---: | ---: |
| Claude Code | 2,030.5 → **930.5**（−54.2%） | 20.19 s → **9.94 s**（−50.8%） |
| Codex CLI | 4,103 → **3,001.5**（−26.8%） | 44.56 s → **32.38 s**（−27.3%） |
| OpenClaw | 5,088 → **3,996**（−21.5%） | 69.66 s → **54.90 s**（−21.2%） |
| DeepSeekHarness | 8,015 → **6,912**（−13.8%） | 120.03 s → **111.66 s**（−7.0%） |
| ZimaOS-Blue 0.11.1 | 8,687 → **6,170.5**（−29.0%） | 27.40 s → **13.85 s**（−49.4%） |

Claude Code 和 Codex 使用 12,288 token 服务端上下文，OpenClaw、DeepSeekHarness 和 Blue 使用 16,384。Blue 0.11.1 的四次复测均使用本机 Intel Arc A770 的 Vulkan 后端。耗时按各 harness 自身前后比较。

两种输入明确要求直接从给出的证据作答，Blue 0.11.1 的四次复测均发送 0 个工具定义，token 用量通过 llama.cpp 日志核对。DeepSeekHarness 的短版两轮都产生了额外模型调用，已在逐题记录中单列。将这些调用计入后，DeepSeekHarness 的 token 中位数从 8,015 降到 7,723（−3.6%）。 [逐题记录](SKILL_AB.jsonl)

### Blue 0.11.0 的历史对照

Blue 0.11.0 的 A/B 测试中，完整 JSON 输入发送了 1 个工具定义，热点摘要发送了 18 个。短输入触发的工具回退增加了模型请求的开销。 [Blue 0.11.0 选择与回退逻辑](https://github.com/IceWhaleTech/ZimaOS-Blue/blob/0.11.0/server/internal/server/chat.go#L8635)

在 0.11.0 的对照实验中，按模型名缩小了工具列表。此配置在独立 Blue profile 中验证，模型名与 Provider Pool 中的模型 ID 一致。 [工具策略查找顺序](https://github.com/IceWhaleTech/ZimaOS-Echo/blob/0.11.0/server/internal/tools/policy.go#L122)

```yaml
tool_calling:
  by_provider:
    ezpp-qwen3-4b:
      allow: [tool_search]
```

保留原样的短技能、摘要和题面，在 Arc A770 上重跑两题。每轮只发出 `tool_search` 定义，CPU 题用 6,498 token、16.65 s，等待题用 6,539 token、16.62 s。两题均通过精确答案与 JSON 格式检查。中位数 **6,518.5 token / 16.64 s**，分别比 0.11.0 默认工具配置下的短版下降 **54.0% / 77.5%**。

### Blue 0.11.0 会话与 OpenAI 兼容接口对照

在 Blue 0.11.0 的本地修补版中，题面明确要求不用工具时，普通会话向模型发送 **0 个工具定义**。使用同一份短技能、热点摘要和题面，两条路径都通过 CPU 题和等待题的精确答案与 JSON 格式检查。

| 调用路径 | 工具定义 | CPU 题 token | 等待题 token | 中位数 |
| --- | ---: | ---: | ---: | ---: |
| Blue 0.11.0 流式会话 | 18 | 14,119 | 14,160 | 14,139.5 |
| Blue 修补版流式会话 | 0 | 6,144 | 6,185 | 6,164.5 |
| Blue OpenAI 兼容接口 | 0 | 615 | 632 | 623.5 |
| Claude Code | — | 924 | 937 | 930.5 |

Blue 三组运行使用前述 Arc A770、相同模型和关闭缓存的配置。按实际请求应用模型的对话模板和分词器，输入计数与推理日志一致。题目、短技能和热点摘要占 593 / 610 token。0.11.0 的工具定义另占 7,976 token。修补版随请求附加的三个系统消息共占 5,529 / 5,553 token，其中静态指令 885 token，配置块 2,581 token，带上下文包的动态块 2,063 / 2,087 token。表中 token 为答题回合输入和输出之和。

三组 Blue 运行的耗时中位数分别为 74.30 s、14.02 s 和 1.39 s。会话计时包含适配器进程，兼容接口计时覆盖 HTTP 请求，摘要在计时前生成。普通会话会另行生成会话标题，表中的 token 未计入该后台调用。

调用方已拥有足够的证据时，可以用带 `chat` 和 `proxy` 权限的 Blue API key，在 Blue 主服务端口向 `POST /v1/chat/completions` 发送 `model` 和包含题面与摘要的 `messages`，省略 `tools` 字段。此接口使用调用方提供的消息，适用于直接分析摘要。上方 harness 排行使用流式会话接口。 [Blue 0.11.0 兼容接口路由](https://github.com/IceWhaleTech/ZimaOS-Echo/blob/0.11.0/server/internal/bootstrap/runtime_proxy_surface.go#L56)

## 复现

在 `127.0.0.1` 上启动同时支持 OpenAI Responses、Chat Completions 和 Anthropic Messages 的模型服务。若服务要求令牌，通过 `EZPP_EVAL_API_KEY` 传入。

```sh
python benchmarks/ezpp_bench.py run --claude /path/to/claude --codex /path/to/codex \
  --origin http://127.0.0.1:8080 --model ezpp-qwen3-4b --output runs.jsonl
python benchmarks/ezpp_bench.py run \
  --adapter openclaw '["python","/absolute/path/benchmarks/harness_adapter.py","openclaw","/path/to/node","/path/to/openclaw.mjs"]' \
  --adapter dsh '["python","/absolute/path/benchmarks/harness_adapter.py","dsh","/path/to/node","/path/to/dsh-cli"]' \
  --origin http://127.0.0.1:8080 --model ezpp-qwen3-4b --output extra.jsonl
python -X utf8 benchmarks/ezpp_bench.py report runs.jsonl extra.jsonl
python benchmarks/test_ezpp_bench.py
```

用 `--adapter NAME '["executable","arg",...]'` 接入其他 harness。适配器从标准输入收题面，从标准输出返回含 `response` 与 `usage` 的 JSON。运行器通过 `EZPP_BENCH_ORIGIN` 和 `EZPP_BENCH_MODEL` 传入同一推理配置。 [运行器](ezpp_bench.py) · [内置适配器](harness_adapter.py)

Blue 使用启用 proxy 的独立 profile。在 Provider Pool 注册同一个本地模型服务，设置 OpenAI Chat Completions 格式，并通过 `EZPP_BLUE_TOKEN` 提供登录或预览令牌。适配器读取流中转发的上游 `usage`，上游未返回用量时该格显示「缺失」。

```sh
python benchmarks/ezpp_bench.py run \
  --adapter blue '["python","/absolute/path/benchmarks/harness_adapter.py","blue","http://127.0.0.1:9090","--provider","ezpp-local"]' \
  --origin http://127.0.0.1:8080 --model ezpp-qwen3-4b --output blue.jsonl
python -X utf8 benchmarks/ezpp_bench.py report runs.jsonl extra.jsonl blue.jsonl
```
