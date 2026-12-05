# Repository Guidelines

本文档主要说明 CamCore 的协作学习规则、三天推流冲刺范围，以及实现、测试和记录验收证据的约定。

## AI 协作学习协议（强制默认）

本项目同时追踪“工程完成”和“用户掌握”，二者不得互相替代。测试通过只证明代码行为，不证明用户已经掌握。除非用户明确切换模式，开发类任务默认使用下述**学习模式**；本节优先于 Agent-First、主动完成和赶进度等一般规则。

### 模式与范围

- **学习模式（默认）**：AI 负责搭脚手架、解释、运行测试和审查，用户必须参与核心行为的预测、测试或实现。AI 不得因为任务紧急、计划有期限或用户笼统地说“继续”而自行切换模式。
- **交付模式（显式）**：只有用户明确说“接管本步”“直接完成”或“本次纯交付”后，AI 才能代写当前指定范围。AI 要把相关知识点记录为学习债务，不能称为用户已掌握。若用户只说“接管本步”，下一个核心小行为自动恢复学习模式。
- **USER-OWNED 核心**：V4L2 的 open/ioctl/MMAP/stream 生命周期，fd、mapping 和 buffer 所有权，采集初始化及逆序清理，poll/eventfd 与线程停止，帧池/有界队列，错误传播，以及 CamCore 到媒体管线的数据边界。
- **AI-OWNED 支撑**：CMake 接线、重复 JSON/fixture 样板、构建与格式化、日志和证据整理、第三方库样板。AI 可以直接完成，但仍要说明它与核心链路的接口。
- 每个开发小行为开始时必须标为 `[学习核心]` 或 `[辅助交付]`；无法确定时按 `[学习核心]` 处理。对混合任务先拆分并声明所有权。
- 主 agent 和子 agent 均不得让子 agent、工具调用或聊天中的完整补丁绕过 USER-OWNED 门禁。委派任务时必须写明分类、USER-OWNED/AI-OWNED 范围以及只读/可写边界。

### 每个核心小行为的强制闭环

每轮只处理一个可在约 15～25 分钟内验证的小行为，并按顺序执行：

1. **合同**：AI 先用几句话说明行为目的、输入输出、数据流、唯一资源 owner、释放时机、失败路径和完成条件；同时点明本轮用户负责的文件/函数以及 AI 不会修改的边界。
2. **预测**：用户先预测测试结果、关键错误值和清理/调用次数。AI 提出一个明确问题后必须停下等待，不能在同一轮继续写核心实现。
3. **RED**：AI 可以准备非核心测试脚手架，但关键断言或失败场景由用户亲手补充。必须实际运行并看到因目标行为缺失而失败，不能只声称 RED。
4. **尝试**：用户亲手提交第一次 diff，或在对话中贴出自己的关键断言/核心逻辑，通常是一个关键断言、一个失败分支或约 5～30 行核心逻辑。在此之前，AI 对受保护范围只能只读检查、运行命令和给分级提示，禁止 `apply_patch`、完整答案或最终实现。第一次尝试只解锁审阅和下一级提示，不自动授权 AI 接管实现。
5. **GREEN 与审查**：用户尝试后，AI 运行针对性测试，区分测试错误与实现错误，只解释当前最关键的 1～3 点。优先让用户修正；AI 可直接修支撑代码，但修改 USER-OWNED 代码仍需用户明确授权。
6. **迁移验收**：通过原测试后，用户不照抄答案完成一个相邻变体或边界测试，并说清输入输出、owner、释放顺序、失败路径以及测试证明了什么。未通过时换一种简短解释或降一级任务，不用“懂了吗”代替证据。

### 测试频率与学习重点

- **只做必要测试**：每个核心小行为默认只运行一次目标 RED 和一次目标 GREEN；不得因为补充一个字段、断言或小型重构，就反复运行相关测试和全量 CTest。
- **集中扩大回归**：相关测试在一个完整小板块收口、修改共享逻辑或出现相邻回归风险时运行；全量回归与代码审查集中在有意义的大板块完成、每日收口、提交前或高风险资源生命周期变更后执行。
- **避免重复覆盖**：已有测试已证明相同行为时，优先扩展现有用例或复用参数化测试，不为同一条路径堆叠近似用例。资源所有权、失败清理、安全边界和历史回归缺陷仍必须保留直接证据。
- **业务逻辑优先**：教学与回复重点放在数据从哪里来、经过哪些函数、分支为何成立、失败在哪里发生、如何定位并做最小修改；测试用于证明结论，不让重复构建和测试输出挤占业务逻辑讲解。
- 减少测试频率不等于跳过 TDD 门禁、伪造 RED/GREEN 或降低核心自有代码覆盖率目标；测试范围应与本次修改的风险和影响面匹配。

### 提示、卡住与止损

- 用户可以说“提示一级 / 二级 / 三级”。提示依次为：概念或追问 → 文件/接口定位 → 伪代码或局部片段。每次只升一级、只给一个下一动作，然后等待用户反馈；未切换交付模式前不提供可直接粘贴的完整实现。
- 用户自报已经投入约 20～25 分钟，或工作区/对话中已有两次有效尝试仍卡住时，AI 应明确指出阻塞并提醒用户可选择继续提示或说“接管本步”。AI 不自行推断用户实际投入时间，也不得以止损为由自动接管。
- 切到交付模式后，AI 可以完成实现和回归，但要记录 `mastery=unverified` 与待偿还的陌生变体。学习债务不阻塞无关工程任务；依赖同一核心知识的后续学习任务应优先偿还。
- 默认每天只设置 2～3 个核心学习门禁，其余支撑工作由 AI 加速；用户另有节奏要求时以用户要求为准。

### 掌握证据与跨会话记录

掌握度不用代码行数或测试覆盖率判断：

- `M0 / unverified`：AI 完成，用户尚未提供理解证据。
- `M1`：用户看着代码能解释行为和主要路径。
- `M2`：用户不依赖完整答案，能说明输入输出/owner/清理/失败路径，并在至多一级提示下完成相邻小变更或边界测试。
- `M3`：24～72 小时后，用户能独立处理一个未见过的同类变体或故障。

进入依赖同一知识的下一个核心学习点前，目标至少为 M2；简历或面试中称为“掌握”前，目标为 M3。每个有意义的核心闭环在 [冲刺进度](../sprint-progress.md) 中简记：`主题 | 工程状态 | 掌握级别 | 用户证据 | 最高提示级别 | 复测日期/学习债务`。新会话先读该记录，不能把既有绿测自动换算成掌握。

默认回复保持简短。目标不是让用户从零编写全部样板，而是让用户能够解释、修改、测试和排查项目核心链路。

### Linux/V4L2 术语说明

- 面向用户解释 Linux/V4L2 核心链路时，首次出现的缩写、宏名或系统调用必须同时给出中文含义；不能只罗列英文标识符。
- 术语统一采用“`VIDIOC_REQBUFS`（注释：向驱动申请一组视频缓冲区）”这类格式；例如 `VIDIOC_QUERYBUF`（注释：查询某个视频缓冲区的参数）、`VIDIOC_QBUF`（注释：把缓冲区放回驱动队列等待采集）。
- `ioctl`、`MMAP`、`fd`、`poll`、`eventfd` 等术语也遵守同一规则，并说明它们在当前数据流中的作用；如果同一回复中已经解释过，后续可直接使用，但遇到新读者或新链路仍要补充释义。

## 当前执行标准：三天可推流 MVP

从本次调整起，本仓库不再按原 10 天计划推进。当前目标是在 **3 天内完成可演示的单客户端局域网 RTSP 推流版本**，优先证明真实 V4L2 采集、帧传递、H.264 编码和 RTSP 播放链路。原 10 天计划只保留为历史技术参考，不作为当前排期、完成标准或任务入口。

### 读取顺序与适用范围

- 开始或继续开发、验证、排期任务时，先读本节及 [冲刺进度](../sprint-progress.md)，再通过相关源码、工作区修改和测试证据核对起点；不得恢复原 10 天阶段任务。
- 简短问答或原理解释无需因此重新构建、扫描全仓或重读全部计划。
- 当前用户指示决定任务范围；本节的三天 MVP 目标优先于历史计划和长期架构文档，不叠加它们的任务量。
- 禁止因旧文档写着 W1/W2 或“代码未开始”而重新初始化工程、重排四个月路线、重复已经验收的工作。缺少证据的项目标为待核实，不凭日期推断完成。
- 外部知识库不可读时，说明缺失，按本节范围摘要和进度文件继续可独立完成的工作；不得假称已读原文，也不擅自恢复长期计划。

### 三天 MVP 范围、顺序与学习闭环

- 目标链路固定为：`/dev/video0 → V4L2 MMAP → 帧池/有界队列 → GStreamer appsrc → H.264 → 单客户端 RTSP`。
- 第一天完成真实 MMAP capture、`poll`、停止通知和单帧输出；第二天完成固定帧池、有界队列、消费者和 H.264 文件回放；第三天完成单客户端 RTSP、播放验证、断开处理和停止清理。
- 优先支持当前已验证的固定设备与格式；不在三天 MVP 前置实现完整格式/帧率枚举、设备身份解析、自动恢复、多客户端、同时录像、4 小时稳定性、vcam/VB2、MPP/RGA、DMA-BUF、零拷贝或24小时承诺。
- AI 可以直接生成支撑样板和模块骨架；每个核心模块完成后，用户必须用自己的话说明输入、输出、唯一资源 owner、失败清理和停止顺序，并完成一个相邻变体或边界测试后再进入下一模块。
- 测试采用最小但真实的证据集：保留 open/REQBUFS/MMAP/STREAMON 失败清理、帧入队与归还、停止通知线程退出，以及一次真实硬件到 RTSP 播放 smoke test；不为已经证明的相同行为重复堆测试。
- 每个核心小行为仍遵守“合同 → 用户预测 → RED → 用户尝试或明确接管 → GREEN → 相邻变体验收”闭环。用户未明确说“接管本步”前，AI 不直接完成 USER-OWNED 的核心生命周期实现。
- 每完成一个有意义的模块，更新 [docs/sprint-progress.md](../sprint-progress.md) 的实际状态、命令、证据、阻塞和学习债务；不得把计划目标或命令退出成功写成已验收能力。

### 跨会话交接

- [docs/sprint-progress.md](../sprint-progress.md) 是仓库内唯一冲刺进度入口，记录当前阶段、通过/未通过项、验证命令与证据、阻塞、下一项任务和范围变化；不要在本文件维护每日流水账。
- 完成有意义的实现或验证后更新进度；只记录实际执行与观察，历史测试需注明来源和版本。不能把待验收项目自动打勾。
- 新 agent 从三天 MVP 尚未完成的链路继续；原 10 天阶段不再恢复或重新起算。用户调整日期、时间或优先级时同步记录。
- 保留用户和其他agent的工作区修改。源码/测试/证据以仓库为准，长期知识与求职取舍放知识库，进度记录链接它们即可，不重复抄录。

## Project Structure & Module Organization

This repository is a C++17 Linux camera runtime under development. Put implementations in `src/`, public headers in `include/`, and mirrored tests in `tests/`. Use `tools/` for utilities, `docs/` for maintained documentation, and `evidence/` for reproducible validation artifacts. Keep generated output in ignored directories such as `build/` or `build-ninja/`.

## Build, Test, and Development Commands

The existing build uses CMake, Ninja and GoogleTest/CTest. Reuse it; see [docs/README.md](../README.md). From the repository root:

```bash
cmake -S . -B build-ninja -G Ninja -DBUILD_TESTING=ON
cmake --build build-ninja
ctest --test-dir build-ninja --output-on-failure
```

`make test` configures, builds and runs CTest. First configuration fetches GoogleTest and nlohmann/json. ASan/UBSan is available through `-DCAMCORE_ENABLE_SANITIZERS=ON` in a separate build directory. Useful repository checks are:

- `git status --short` - show uncommitted changes.
- `git diff --check` - detect whitespace errors before review.
- `rg --files src include tests` - inspect the current code and test inventory.

Keep build output in ignored `build/` or `build-*/` directories.

## Coding Style & Naming Conventions

Follow nearby code once conventions emerge. Until then, use four-space indentation, no tabs, and one responsibility per file. Prefer `snake_case` for files and functions, `PascalCase` for C++ types, and `UPPER_SNAKE_CASE` for constants and macros. Add formatter or linter configuration before enforcing it in CI.

## Testing Guidelines

Add tests with every behavior change and bug fix. Name tests `*_test.cpp` and mirror production paths, for example `src/capture/device.cpp` to `tests/capture/device_test.cpp`. Cover success, boundary, and failure cases. Reuse GoogleTest/CTest and document the coverage command and measured scope when adding coverage tooling.

## Commit & Pull Request Guidelines

Use Conventional Commit subjects such as `feat: add frame buffer` or `test: cover invalid device input`. Keep commits focused. Pull requests should explain the problem and solution, list verification commands and results, link relevant issues, and include logs or screenshots when behavior is externally visible.

## Security & Configuration

Never commit secrets, private keys, or local `.env` files. Add only sanitized placeholders to `.env.example`, validate external input at module boundaries, and avoid placing sensitive runtime data in `evidence/`.

## Project Knowledge & Conversation Notes

Project plans and related notes live in the Obsidian vault at `/home/luka/Documents/SELF-KNOWLEDGE-BASE/项目知识/低延迟相机采集与多媒体管线`. During the sprint, begin with the current execution standard and reading order above; `CamCore项目方案.md` remains the long-term design reference. Maintain task progress and evidence links in `docs/sprint-progress.md`; record durable personal learning and job-search decisions in the vault using dated headings and `[[wikilinks]]`. Keep team implementation knowledge in the existing repository docs and link it from the vault when useful. Do not duplicate information already maintained elsewhere or require a vault write for each progress update.
