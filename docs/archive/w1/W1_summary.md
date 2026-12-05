---
title: W1_summary
date: 2026-08-04
tags:
  - camcore
  - w1
  - cpp
  - tdd
  - linux
aliases:
  - CamCore W1 总结
document_status: complete
w1_short_status: achieved
original_w1_status: not-achieved
related:
  - "[[CamCore项目方案]]"
  - "[[未来4个月_CamCore核心学习与执行路线]]"
---

# W1_summary：CamCore 简化版 W1 全方位总结

本文档主要复盘简化版 W1 的诊断工具、环境与输入基线，结合源码、测试和验收证据说明该阶段完成了哪些工作。

> [!abstract] 一句话结论
> W1 没有实现 CamCore 自己的 V4L2 采集器；它建立的是一个可信起点：冻结范围，识别目标运行环境和摄像头，固定输入合同，用 Doctor、测试和外部 smoke 留下可复核证据。最终结论是 **W1-short achieved，Original W1 not-achieved（已重新收敛范围），可以进入 W2**。

本文以当前仓库、`docs/archive/w1/W1-resonable-short.md`、W1 closeout evidence 和 [[CamCore项目方案]] 为准。源码行号对应 2026-08-04 的仓库状态；代码变化后应以函数名和测试名重新定位。

> [!note] 文档身份
> 本文是 W1 closeout 之后按学习需求编写的复盘，不是新的 E0/E1/E2 Gate，也不替代 `docs/archive/w1/W1-resonable-short.md` 或 closeout evidence。它不会把 Original W1 改写成 achieved。

## 0. [L1-L3] 掌握等级与阅读方法

全文使用三个等级：


| 等级            | 含义                           | 到什么程度才算掌握                |
| ------------- | ---------------------------- | ------------------------ |
| **L1：必须记住**   | W2 会反复使用，或者关系到正确性、资源安全和证据诚实性 | 不查资料也能说出定义、用途、核心命令或核心规则  |
| **L2：需要深度理解** | 不要求逐字背诵，但必须能沿代码解释为什么这样设计     | 能画出数据流，指出资源所有者、失败路径和测试边界 |
| **L3：简单理解**   | 知道它解决什么问题，需要时能搜到并读懂          | 看到术语或命令不陌生，不要求记住全部参数     |


推荐阅读顺序：

1. 先读第 1、2、3 节，建立 W1 的整体模型。
2. 再读第 5 节，逐模块回答源码的六个问题。
3. 第 4 节作为 C++ 语法索引，第 7 节作为命令手册。
4. 最后用第 9 节的口头自检确认是否真的掌握，而不是只看懂了文字。

---

## 1. [L1] W1 整体讲了什么

### 1.1 W1 的核心不是“写了多少代码”，而是“冻结三个变量”

```text
E0：冻结范围
  -> 明确项目现在做什么、不做什么，哪些是事实，哪些仍是 unknown

E1：冻结环境
  -> 明确代码在哪个系统、内核、板卡、摄像头、工具链上运行

E2：冻结输入
  -> 明确后续实验使用什么 MJPEG/NV12 字节、格式、尺寸、帧数和哈希
```

三者的依赖关系必须记住：

```text
范围未冻结 -> 不知道该收集哪些环境事实
环境未冻结 -> 同一代码的结果无法比较
输入未冻结 -> 性能、正确性和回归结果无法比较
```

因此 W1 的总体能力是：**把“我觉得能运行”变成“别人能根据同一合同复核它为什么能运行、哪里还不能运行”。**

### 1.2 原始 W1 与最终简化版 W1-short

原始 W1 是完整 Phase 0，范围较大；最终为了避免继续建设基础设施，做了 rebaseline。两者不能混称为“都完成”。


| 项目       | 原始 W1                                  | 最终 W1-short                                                                   |
| -------- | -------------------------------------- | ----------------------------------------------------------------------------- |
| E0 范围    | 新建完整范围文档、事实/假设表                        | 直接引用权威方案和收敛文档                                                                 |
| E1 环境    | 双阶段 inventory/closing、完整命令和哈希链         | 一份脱敏最小 manifest + 一次 closeout                                                 |
| Doctor   | 六类 probe，严格状态合同                        | 保留现有实现，要求真实运行、JSON 合法、理由诚实                                                    |
| 外部 smoke | UVC、FFmpeg、GStreamer、MPP 都进入完整 Gate    | 全部尝试；只有设备身份、格式、权限和 UVC 采集阻塞 W2                                                |
| E2 输入    | fixture、完整 validator、可扩展 schema        | 固定一套同源 MJPEG/NV12、Frame contract、帧数、大小和 SHA-256                               |
| 工程质量     | 更完整的 coverage、格式化、静态分析与证据链             | 新 build、64 个 C++ 测试、15 个 Python 测试、warning gate、ASan/UBSan、`git diff --check` |
| 性能和平台基线  | benchmark schema、网络 offload/qdisc、存储性能 | 明确延期，在实际消费者出现前补                                                               |


必须使用下面这组准确表述：

```text
W1-short: achieved
Original W1: not-achieved; scope rebaselined
Next phase: W2
```

### 1.3 W1-short 最终完成事实

最终证据位于：

`evidence/w1/closeout/20260803T201704Z_d8db0d5ae9c2/`


| 项目                | 实际结果                                                               | 证据                                               |
| ----------------- | ------------------------------------------------------------------ | ------------------------------------------------ |
| 目标环境              | Ubuntu 24.04、kernel `6.1.0-1025-rockchip`、aarch64、Orange Pi 5 Plus | `manifest.json`                                  |
| Doctor            | exit `0`，合法 JSON，六个 probe                                          | `doctor.json`、`doctor-validation.txt`            |
| 摄像头               | 配置目标为 Astra Pro；公开证据验证 VID:PID `2bc5:0501` 和 `uvcvideo`，未独立保存产品名   | `src/doctor.cpp`、`manifest.json`、`uvc-smoke.txt` |
| 目标模式              | MJPEG 1280x720@30                                                  | `uvc-smoke.txt`                                  |
| UVC smoke         | MMAP 短采集成功                                                         | `uvc-smoke.txt`                                  |
| FFmpeg            | MJPEG copy 约 5 秒成功                                                 | `ffmpeg-smoke.txt`                               |
| GStreamer capture | 短时 capture pipeline exit `0`；artifact 未保存完整 argv 或精确 buffer 数      | `gstreamer-smoke.txt`                            |
| software H.264    | `unknown`，OpenH264 日志出现 `cmInitParaError`                          | `gstreamer-smoke.txt`、`gate.md`                  |
| MPP               | `unknown`；设备和库存在，FFmpeg 注册了 `h264_rkmpp`，GStreamer MPP element 缺失  | `mpp-smoke.txt`                                  |
| fixture           | 150 帧；NV12 共 `207360000` 字节                                        | `fixture-contract.txt`                           |
| fixture identity  | MJPEG/NV12 合同和 SHA-256 已冻结；大体积二进制未提交到当前仓库                          | `fixture-contract.txt`、`fixture.sha256`          |
| C++ 测试            | 64/64                                                              | `build-test.txt`                                 |
| Python 测试         | 15/15                                                              | `build-test.txt`                                 |
| ASan/UBSan        | 64/64，通过                                                           | `sanitizer.txt`                                  |
| 结论                | 无 W1-short 阻塞项，W2 可以开始                                             | `gate.md`                                        |


当前仓库只提交 fixture 合同、生成步骤和哈希；被忽略的
`artifacts/w1/fixtures/*` 大体积二进制不在仓库中。复现实验时必须取回 canonical
文件，或按固定命令重新生成，再用已提交的 SHA-256 验证身份。

`gate.md` 的 `Deferred` 行只摘要列出完整 collector、benchmark schema 和 MPP
verification，不是 Original W1 所有延期项的完整清单。完整范围以
`docs/archive/w1/W1-resonable-short.md` 第 6 节为准；这是 closeout 文档完整度上的限制，不是设备、UVC 或进入 W2 的阻塞项。

### 1.4 W1 没有做什么

下面这些不是 W1 已完成能力：

- CamCore 自己还没有执行 `VIDIOC_QUERYCAP`。
- 还没有正式格式、frame size、frame rate 枚举 API。
- 还没有 `open`/`mmap` 的 RAII 封装。
- 还没有 CamCore 自己的 MMAP capture loop、`DQBUF/QBUF` 所有权证明。
- 还没有正式 GStreamer graph、背压、恢复、RTSP、record 或性能 benchmark。
- MPP 还没有被固定 native sample 证明为 `verified`。

外部 `v4l2-ctl`、FFmpeg、GStreamer 能工作，只能证明前置环境和设备路径可用，**不能证明 CamCore 已经实现了这些能力**。

### 1.5 已明确延期的内容

以下内容没有消失，只是不再阻塞 W2：

- benchmark schema、p50/p95/p99、bootstrap 和正式 validator。
- 完整双阶段 E1 manifest 链、全文件/插件哈希审计。
- 继续扩展 `process_runner` 或 E1 collector。
- 网络 offload、qdisc、磁盘吞吐和正式性能基线。
- clang-format/clang-tidy 的完整 CI 门禁。
- MPP `verified`、RGA、DMA-BUF 和硬件 A/B。
- 为每个历史小步骤补 RED/GREEN evidence。
- 继续新增测试数量或把现有覆盖率推得更高。
- JD 矩阵、算法题和无 AI 练习；它们继续作为并行学习/求职任务。
- 教程、agent snapshot 和 learn log 的进一步润色或互相同步。

### 1.6 W2 的固定入口顺序

```text
UniqueFd
  -> MappedRegion
  -> VIDIOC_QUERYCAP
  -> format / frame-size / frame-rate enumeration
  -> stable device identity
  -> camcore probe --device ... --json
```

W1 与 W2 的关系可以概括为：**W1 证明“我们知道要打开哪台设备、要求什么格式、如何判断证据是否可信”；W2 才开始“由 CamCore 自己安全地打开、映射和采集”。**

---

## 2. [L1/L2] 当前代码的整体结构

### 2.1 程序主路径

```mermaid
flowchart LR
    A[main argc/argv] --> B{doctor --json?}
    B -->|否| C[stderr usage + exit 2]
    B -->|是| D[doctor_report_json]
    D --> E[OS collector]
    D --> F[Kernel collector]
    D --> G[CPU collector]
    D --> H[Camera collector]
    D --> I[GStreamer collector]
    D --> J[MPP collector]
    I --> K[process_runner]
    J --> K
    E --> L[ProbeResult]
    F --> L
    G --> L
    H --> L
    I --> L
    J --> L
    L --> M[nlohmann::json]
    M --> N[stdout JSON + exit 0]
```



最重要的通用模式是：

```text
真实系统边界 collector       //系统边界采集器
  -> 只读 observation       //只读观测
  -> 纯 parser / decision  //纯粹解析和决策逻辑
  -> 不可变 ProbeResult     //不可变观测结果
  -> JSON 序列化
```

这个分层让测试不必伪造整个 Linux 系统。测试可以直接传入 observation 或 fake reader，验证判断逻辑；真实 collector 只负责把系统事实读出来。

### 2.2 文件地图


| 文件                                              | 责任                                         | 等级    |
| ----------------------------------------------- | ------------------------------------------ | ----- |
| `include/camcore/version.hpp`、`src/version.cpp` | 公共版本接口                                     | L1    |
| `include/camcore/doctor.hpp`                    | 公共 Doctor 接口                               | L1    |
| `src/main.cpp`                                  | CLI 参数、stdout/stderr、退出码                   | L1    |
| `src/doctor_status.hpp`                         | `ProbeConclusion -> ProbeStatus` 诚实状态规则    | L1    |
| `src/probe_result.hpp/.cpp`                     | 不可变结果对象及 JSON 序列化                          | L1    |
| `src/doctor.cpp`                                | 调用六个 probe，组装最终 JSON                       | L1    |
| `src/os_release.hpp/.cpp`                       | 有界读取并解析 `/etc/os-release`                  | L2    |
| `src/kernel_probe.hpp/.cpp`                     | 调用 `uname(2)` 并判断 kernel 观测                | L2    |
| `src/cpu_probe.hpp/.cpp`                        | 读取 `/proc/cpuinfo`、架构和可选 device-tree model | L2    |
| `src/camera_probe.hpp/.cpp`                     | 枚举 sysfs video node，追溯同一 USB 父设备身份         | L1/L2 |
| `src/process_runner.hpp/.cpp`                   | 固定 allowlist 的外部进程执行、超时、输出上限和回收            | L1/L2 |
| `src/gstreamer_probe.hpp/.cpp`                  | 检查 GStreamer 版本和必需 element                 | L2    |
| `src/mpp_probe.hpp/.cpp`                        | 检查 MPP 设备、库、fixture 和固定 sample             | L2    |
| `tests/*_test.cpp`                              | parser、decision、collector 和安全边界测试          | L1/L2 |
| `tests/cli/doctor_cli_test.cpp`                 | 真实启动 CLI 的端到端契约测试                          | L2    |
| `tools/collect_w1_e1.py`                        | 收集、脱敏、哈希和发布 E1 manifest                    | L2    |
| `tests/tools/collect_w1_e1_test.py`             | collector 的 15 个测试                         | L2    |
| `CMakeLists.txt`、`tests/CMakeLists.txt`         | C++17、依赖、目标、warning、Sanitizer、测试发现         | L1/L2 |
| `Makefile`                                      | 常用构建、测试和 TDD evidence 快捷入口                 | L1    |


### 2.3 公共接口与内部接口

`include/camcore/` 下是调用方可以依赖的公共接口，目前只有：

```cpp
std::string_view version() noexcept;
std::string doctor_report_json();
```

`src/*.hpp` 是当前实现内部使用的头文件，例如 `ProbeResult`、`CameraTarget`、`CommandSpec`。`camcore::detail` 只是“内部实现”的命名约定，不是 C++ 访问控制；真正要稳定暴露的接口仍应放在 `include/camcore/`。

---

## 3. [L1] 如何从源码回答六个问题

以后读任何模块，都按下面顺序，不要从 `.cpp` 第一行漫无目的地往下看。

### 3.1 第一步：先看头文件中的函数签名和数据结构

函数签名直接告诉你主要输入/输出：

```cpp
ProbeResult decide_camera_probe(
    const CameraInventoryObservation& observation,
    const CameraTarget& target
);
```

从这段可以看出：

- 输入是两个只读引用，不复制、不修改调用方对象。
- 输出是按值返回的 `ProbeResult`，调用方得到自己的结果对象。
- 函数名是 `decide`，暗示它只判断 observation，不负责访问真实系统。

### 3.2 第二步：找生产入口和系统边界

常见生产入口是不带 reader 参数的重载，例如：

```cpp
ProbeResult collect_camera_probe(const CameraTarget& target);
```

继续跟到 `.cpp`，会看到它把 `read_camera_inventory_from_system` 传给可测试重载。这说明真实 I/O 在 reader/collector 中，判断在 decision 中。

### 3.3 第三步：沿 owning type 和 handle 找所有权

判断所有权时问：

1. 是值对象（`std::string`、`std::vector`），还是非拥有视图（`std::string_view`）？//是可以改的还是只能看的
2. 是 RAII 类型（`std::ifstream`），还是裸资源（`int fd`、`pid_t`）？//RAII是全自动，裸资源要自己打开关闭等
3. 裸资源在哪个函数创建，所有 return 路径是否释放？
4. 返回时是复制、移动，还是返回对外部内存的引用/视图？

例如 `std::ifstream input{path};` 离开作用域自动关闭文件；`PipePair` 中的 `int` 没有析构清理，因此必须沿 `close_fd()`、`close_all_streams()` 和各 return 路径检查。

### 3.4 第四步：枚举所有提前返回和错误码

失败路径通常表现为：

- `if (...) return {...};`
- `errno`/`std::error_code`
- `ProcessOutcome`
- `ProbeResult.reason`
- CLI 非零退出码。

不要只看成功分支。先列出所有 `reason`，再检查每个 reason 是否有对应测试。

### 3.5 第五步：用测试反向确认合同

测试名通常就是行为合同。例如：

- `DoesNotBorrowSerialFromHigherUsbAncestor`
- `RejectsShellInvocation`
- `KillsTimedOutChildAndReapsIt`
- `ReportsMissingRequiredElement`

测试能证明的是“测试构造的输入经过当前实现得到预期结果”。它不自动证明：

- 所有真实硬件都表现相同；
- 没执行到的分支没有 bug；
- 64 个测试就等于 80% C++ 覆盖率；
- 短 smoke 等于长时间稳定性。

### 3.6 第六步：明确写出“我是如何看出来的”

最终分析至少引用四类证据：


| 要回答的问题     | 优先看哪里                                        |
| ---------- | -------------------------------------------- |
| 它解决什么问题    | 文件名、公开函数、调用方、系统路径/命令                         |
| 输入和输出是什么   | 函数签名、struct 字段、CLI stdout/stderr/exit code   |
| 谁拥有资源、何时释放 | 局部对象类型、创建调用、析构、`close`、`waitpid`、`std::move` |
| 失败时怎样      | 提前返回、reason/outcome、errno、异常/退出码             |
| 测试证明什么     | 对应 `TEST` 名、fake 输入、断言内容                     |
| 测试没有证明什么   | 没有真实边界、没覆盖的输入、只有短时 smoke 的地方                 |


---

## 4. [L1-L3] C++ 语法与使用技巧

### 4.1 [L1] 必须记住

#### 4.1.1 声明与定义

- `.hpp` 通常放类型、函数声明和公共合同。
- `.cpp` 放实现；`#include` 头文件后由链接器把调用和定义连接起来。
- `#pragma once` 防止同一翻译单元重复包含头文件。
- `#include "camcore/doctor.hpp"` 查项目头文件；`#include <string>` 查标准/系统头文件。

#### 4.1.2 `namespace` 与匿名命名空间

```cpp
namespace camcore { ... }
namespace camcore::detail { ... }
namespace { ... }
```

- `camcore` 避免与其他库重名。
- `detail` 表示内部实现约定。
- `.cpp` 中的匿名命名空间让名字只在当前翻译单元可见。
- `::uname`、`::close` 前面的 `::` 明确选择全局命名空间中的 POSIX 函数。

#### 4.1.3 `const`、引用、值语义

```cpp
const CameraInventoryObservation& observation
```

表示只读引用：不复制整个对象，也不允许函数通过这个引用修改它。

```cpp
ProbeResult decide_camera_probe(...)
```

按值返回：调用者拥有返回的 `ProbeResult`。现代 C++ 会使用返回值优化或移动，通常不需要手写裸指针来“避免复制”。

`ProbeResult` 的成员都是 `const`：对象构造后字段不能被重新赋值。测试用 `static_assert` 证明它可拷贝构造，但不可拷贝赋值、不可移动赋值。

#### 4.1.4 owning string 与 non-owning view


| 类型                 | 是否拥有字符 | 典型用途                      | 风险              |
| ------------------ | ------ | ------------------------- | --------------- |
| `std::string`      | 是      | 保存结果、跨作用域返回、JSON 字段       | 有分配/复制成本        |
| `std::string_view` | 否      | 只读解析、查看字符串字面量或仍存活的 string | 原字符失效后 view 会悬空 |


`version()` 返回的 view 指向字符串字面量，字面量具有静态存储期，所以不需要释放且不会在函数返回后失效。

#### 4.1.5 `enum class` 与状态合同

`enum class` 比普通 enum 更强类型，不会随意转成整数，也不会把枚举值泄露到外层命名空间。W1 必须记住：

```text
success_conditions_met          -> verified
current_environment_unsupported -> unsupported
其他证据不足/失败/未执行情况      -> unknown
```

失败不等于 unsupported。缺命令、权限错误、超时、历史曾成功、名字看起来像，都必须保持 `unknown`。

#### 4.1.6 `[[nodiscard]]`、`noexcept`、`final`

- `[[nodiscard]]`：调用者忽略返回值时，编译器可警告。适合结果不应被丢弃的函数。
- `noexcept`：函数承诺不抛异常；若异常逃出该函数，程序会终止。
- `final`：类/struct 不能被继承。它不代表对象不可变；不可变来自 `const` 成员和没有修改接口。

#### 4.1.7 RAII 与“逻辑所有权”

- `std::ifstream` 是 RAII：构造时打开，析构时自动关闭。
- `std::string`、`std::vector` 自动管理动态内存。
- 当前 `process_runner` 的 `int fd` 只是裸句柄，不是 RAII。`ChildStreams` 是逻辑所有者，但必须手工调用 `close_fd()`。
- W2 的 `UniqueFd` 要把“必须手工记得 close”变成“对象析构自动 close”。

必须背下资源规则：**谁成功创建资源，谁就负责在所有成功和失败路径中恰好释放一次；转移所有权后，原所有者不再释放。**

#### 4.1.8 函数指针依赖注入

```cpp
using CpuInfoReader = CpuObservation (*)();
ProbeResult collect_cpu_information(CpuInfoReader reader);
```

`CpuInfoReader` 是“无参数、返回 `CpuObservation` 的函数指针”。生产代码传真实 reader，测试传 fake reader。这样测试不需要修改真实 `/proc`。

#### 4.1.9 CLI 的 `argc/argv`、标准流和退出码

```cpp
int main(int argc, char* argv[])
```

- `argc` 是参数数量，包含程序名。
- `argv[0]` 是程序名，`argv[1]`、`argv[2]` 是后续参数。
- 正常机器可读结果写 `stdout`；诊断和 usage 写 `stderr`。
- `0` 表示成功；CamCore 非法参数使用 `2`。

### 4.2 [L2] 需要深度理解

#### 4.2.1 `std::optional`

```cpp
std::optional<std::string> recheck_after = std::nullopt;
```

表示字段可以有值，也可以不存在。`has_value()` 检查是否存在，`*optional` 取得值。这里它用于给重要的 `unknown` 加复查时间，而不是创造第四种 status。

#### 4.2.2 `std::move`

```cpp
return {true, std::move(content), 0};
```

`std::move` 本身不移动数据，只把表达式转换为“允许被移动”的右值；目标类型的移动构造再接管内部缓冲区。移动后原对象仍可析构，但其具体内容不应再被依赖。

#### 4.2.3 `auto`、`constexpr` 和初始化列表

- `auto` 让编译器从右侧推导类型，适合类型明显或很长的表达式；不能用来逃避理解真实类型。
- `constexpr` 表示可在编译期求值的常量，例如超时、buffer size、必需 element 列表。
- `{...}` 聚合初始化按成员声明顺序构造 struct；顺序错误可能把值放入错误字段，因此 observation 成员多时要特别小心。

#### 4.2.4 lambda 与 STL 算法

```cpp
std::any_of(begin, end, predicate)
std::all_of(begin, end, predicate)
std::find_if(begin, end, predicate)
```

- `any_of`：至少一个元素满足条件就返回 true。`process_runner` 用它检查任一 argv 是否含内嵌 NUL。
- `all_of`：所有元素都满足条件才返回 true。GStreamer 用它确认 token 字符合法、必需 element 全部存在。
- `find_if`：返回第一个满足条件的迭代器；没找到则等于 `end()`。
- lambda 的 `[&available]` 表示按引用捕获，`[element]` 表示按值捕获。

#### 4.2.5 parser/decision 与 collector 分离

这是 W1 最重要的设计技巧之一：

- collector 负责不稳定、会失败的系统 I/O；
- observation 是一次只读快照；
- parser/decision 是可重复的纯逻辑；
- 测试直接构造 observation，覆盖成功和失败判断。

这样做降低测试成本，但不能取代真实系统边界测试。Camera 的“错误借用上层 USB controller serial”就是实机遍历才暴露的问题，后来补了专门回归测试。

#### 4.2.6 有界读取和整数下溢防护

```cpp
if (content.size() > limit || count > limit - content.size()) {
    return {false, {}, EFBIG};
}
```

先确认 `content.size() <= limit`，再计算 `limit - content.size()`，避免无符号减法下溢。文件和子进程输出都必须有上限，否则环境异常可能造成无界内存占用。

#### 4.2.7 `errno` 与 `std::error_code`

- POSIX 调用失败后立即保存 `errno`，因为后续库调用可能覆盖它。
- `std::filesystem` 可以通过 `std::error_code&` 报错，避免异常中断枚举。
- 错误号只是诊断证据；对外合同仍转换成稳定的 reason，例如 `uname_failed`。

#### 4.2.8 为什么写 `std::string(probe_status_name(...))`

`probe_status_name()` 返回的是非拥有的 `std::string_view`，而 JSON 最终需要保存自己的字符串值。显式构造 `std::string` 有三个好处：

1. 明确把 view 指向的字符复制成 JSON 可拥有的字符串。
2. 不依赖 JSON 库对 `string_view` 的隐式转换细节。
3. 不能直接把 `ProbeStatus` enum 放进去，因为 enum 本身不包含 `"verified"` 这样的文本语义。

同理，`std::string(version())` 把版本 view 转为报告拥有的字符串。

#### 4.2.9 `nlohmann::json` 而不是手工拼 JSON

初始化列表建立对象，`dump()` 序列化；库负责引号、换行和特殊字符转义。`ProbeResultTest.SerializesRequiredFieldsAndSpecialCharacters` 证明带引号和换行的字段仍能往返解析。

### 4.3 [L3] 简单理解即可

#### 4.3.1 POSIX 进程与管道术语


| 术语           | 含义                         |
| ------------ | -------------------------- |
| `pipe`       | 创建一对 fd：一端读、一端写 //fd文件描述符  |
| `fork`       | 复制当前进程，产生子进程               |
| `dup2`       | 把管道写端复制成子进程 stdout/stderr  |
| `execve`     | 用新程序替换子进程映像，不经过 shell      |
| `fcntl`      | 查询/修改 fd 标志                |
| `FD_CLOEXEC` | `exec` 成功时自动关闭该 fd         |
| `O_NONBLOCK` | 没有数据时立即返回，不永久阻塞            |
| `poll`       | 等待多个 fd 的可读/挂断事件           |
| `kill`       | 发送信号，当前代码超时/超限时用 `SIGKILL` |
| `waitpid`    | 回收子进程退出状态，避免 zombie        |


概念和生命周期要理解，具体 flag 数值、macro 展开不需要背。

#### 4.3.2 少见转换和宏

- `static_cast`：显式、受类型系统检查的转换，例如 `streamsize -> size_t`。
- `reinterpret_cast`：按原始字节重新解释指针；这里只用于把 `errno` 的 bytes 写进 pipe，属于低层代码。
- `const_cast`：去掉 const；`execve` 的旧式 C API 需要 `char* argv[]`，当前字符串在子进程中不会被主动修改。
- `WIFEXITED`、`WEXITSTATUS`、`WIFSIGNALED`、`WTERMSIG`：解释 `waitpid` 的状态整数。
- `(void)::kill(...)`：明确忽略返回值，避免 warning。
- `[[noreturn]]`：函数不会正常返回，例如成功 `execve` 或调用 `_exit` 的 child path。

#### 4.3.3 FNV-1a

MPP probe 对 sample 输出计算 FNV-1a，作为轻量、稳定的诊断 fingerprint。它不是密码学哈希，不用于防篡改；W1 artifact identity 使用的是 SHA-256。

//SHA-256纯正的密码学哈希算法

---

## 5. [L1/L2] 逐模块源码分析

### 5.1 [L1] `version`：最小公共接口

**相关文件**：`include/camcore/version.hpp:1-22`、`src/version.cpp:1-9`、`tests/version_test.cpp`


| 问题     | 回答                                              |
| ------ | ----------------------------------------------- |
| 解决什么问题 | 向库和 Doctor 提供唯一版本字符串，避免各处各写一份                   |
| 输入     | 无                                               |
| 输出     | `std::string_view`，当前值为 `0.2.0`                 |
| 资源所有权  | view 不拥有内存；它指向静态字符串字面量，程序整个生命周期都有效，无需释放         |
| 失败时怎样  | `noexcept` 且没有失败分支；除非发生违反语言/运行时基本假设的致命问题，否则直接返回 |
| 测试证明什么 | `VersionTest.ReturnsProjectVersion` 冻结当前版本合同    |


**如何看出来**：函数声明没有参数，返回类型是 `std::string_view`，声明带 `noexcept`；实现直接 `return "0.2.0";`。测试把返回值与预期字符串比较。

### 5.2 [L1] `main.cpp`：CLI 边界

**相关文件**：`src/main.cpp:6-23`、`tests/cli/doctor_cli_test.cpp:321-350`


| 问题     | 回答                                                                                             |
| ------ | ---------------------------------------------------------------------------------------------- |
| 解决什么问题 | 把库函数变成可由用户和脚本调用的 `camcore doctor --json` 命令                                                    |
| 输入     | `argc` 和 `argv`；唯一合法参数组合是两个参数 `doctor --json`                                                  |
| 输出     | 合法：JSON + 换行写 stdout，exit `0`；非法：usage 写 stderr，exit `2`                                       |
| 资源所有权  | `doctor_report_json()` 返回的 string 是临时值，由表达式/iostream 使用后自动析构；没有裸资源                             |
| 失败时怎样  | 参数不匹配走稳定 usage 分支；当前入口没有 catch 意外异常的恢复合同                                                       |
| 测试证明什么 | 真实 fork/exec 构建后的 CLI；合法参数 stdout 是可解析 JSON 且 stderr 空，非法参数 stdout 空、stderr 有 usage、exit 为 `2` |


**如何看出来**：`if (argc == 3 && argv[1] == ... && argv[2] == ...)` 是合法分支；`std::cout`/`std::cerr` 和两个 `return` 明确了流与退出码。CLI 测试不是直接调用 `main()`，而是启动真实二进制，因此覆盖了链接、参数、标准流和进程退出。

### 5.3 [L1] 状态模型：`doctor_status` 与 `ProbeResult`

**相关文件**：`src/doctor_status.hpp`、`src/probe_result.hpp/.cpp`、`src/doctor.cpp:28-60`、`tests/doctor_test.cpp:38-216`

#### 它解决什么问题

系统探测会遇到很多细节原因，但对外只允许三种稳定状态：

```text
verified    当前这一次探测满足明确成功条件
unsupported 有充分证据证明当前环境不支持
unknown     未执行、失败、证据不足、冲突、缺依赖、权限、超时等
```

`ProbeConclusion` 表达细原因，`classify_probe_conclusion()` 收敛为 `ProbeStatus`；`ProbeResult` 统一保存 status、summary、evidence、reason 和可选 recheck 时间。

#### 输入与输出

- `classify_probe_conclusion(ProbeConclusion) -> ProbeStatus`
- `probe_status_name(ProbeStatus) -> std::string_view`
- `probe_result_to_json(const ProbeResult&) -> nlohmann::json`

#### 资源所有权与释放

`ProbeResult` 自己拥有 `std::string`、`std::vector<std::string>` 和 optional string。JSON 序列化时生成一个新的 JSON 值；输入只通过 `const&` 读取。所有内存由标准容器自动释放。

#### 失败时怎样

- 不充分的结论保守映射为 `unknown`。
- switch 末尾还有防御性 `unknown` 返回，避免未知 enum 值被误报成功。
- `recheck_after` 只在有值时进入 JSON。
- 这些函数没有自行捕获内存分配异常；W1 合同关注的是探测状态，不是假定任何异常都可恢复。

#### 测试证明了什么

- `ProbeStatusValuesAreFrozen`：只有三种名字，`unknown-with-deadline` 不是新状态。
- `ProbeConclusionsMapToHonestStatuses`：只有明确成功/明确不支持可以升级；其余保持 unknown。
- `IsImmutableValue`：结果可构造/复制，但不能赋值修改。
- `SerializesRequiredFieldsAndSpecialCharacters`：必需字段和转义正确。
- `SerializesOptionalRecheckAfter`：optional 字段按合同出现。

**如何看出来**：枚举列出了所有细原因；switch 明确每个映射；`ProbeResult` 的 `const` 成员表明构造后不修改；序列化实现中的 `has_value()` 决定 optional 字段；测试冻结了类型和 JSON 行为。

### 5.4 [L1] `doctor.cpp`：六个 probe 的编排器

**相关文件**：`include/camcore/doctor.hpp`、`src/doctor.cpp:16-87`、`tests/doctor_test.cpp:93-162`


| 问题     | 回答                                                                      |
| ------ | ----------------------------------------------------------------------- |
| 解决什么问题 | 提供一个稳定公共入口，一次收集六类环境事实并生成 schema version 1 JSON                          |
| 输入     | 无显式参数；隐式输入是当前机器的文件、syscall、sysfs 和外部工具状态                                |
| 输出     | 拥有自身内容的 `std::string` JSON                                              |
| 资源所有权  | 六个局部 `ProbeResult` 各自拥有数据；JSON 对象拥有组装后的值；`dump()` 返回 string 给调用者        |
| 失败时怎样  | 各 probe 应把预期失败转换为 `unknown + reason`；编排器本身不改写 probe 结论，也没有统一 catch      |
| 测试证明什么 | schema/version/六个 probe/字段类型/允许状态；每个 probe reason 不再是 `not_implemented` |


**如何看出来**：`doctor_report_json()` 依次调用六个 `collect_`*，然后在 `probes` 对象中逐项 `probe_result_to_json()`。没有共享可变全局状态；Astra Pro target 是 `.cpp` 内匿名命名空间常量。

> [!important] “独立结果”不等于“全部 verified”
> `DoctorIntegrationTest.UsesIndependentCollectorResults` 只要求六个 collector 都真正给出自己的 reason，不允许静态 `not_implemented` 占位。它没有要求目标机器上六项都成功。

### 5.5 [L2] OS probe：读取和解析 `/etc/os-release`

**相关文件**：`src/os_release.hpp`、`src/os_release.cpp`、`tests/os_release_test.cpp`、`tests/doctor_test.cpp:218-242`

#### 解决什么问题

确认当前系统能提供 `ID` 和 `VERSION_ID`，并把文件 I/O 与文本解析分开。

#### 输入与输出

```text
read_os_release_file()
  输入：固定路径 /etc/os-release
  输出：OsReleaseReadResult{success, content, reason}

parse_os_release(string_view content)
  输入：os-release 文本
  输出：ProbeResult

collect_os_probe(reader)
  输入：可注入 reader 函数指针
  输出：ProbeResult
```

#### 资源所有权与释放

- `std::ifstream input` 拥有文件句柄，函数 return 或作用域结束时自动 close。
- `std::array<char, 4096>` 是栈 buffer。
- `content` 是 owning string；成功返回时移动进 `OsReleaseReadResult`。
- parser 中的 `string_view` 只在 owning `line` 或 `content` 仍存活时使用。

#### 失败时怎样


| 条件                    | status/reason                         |
| --------------------- | ------------------------------------- |
| 文件打不开                 | `unknown / os_release_open_failed`    |
| 大于 64 KiB             | `unknown / os_release_too_large`      |
| stream 未以 EOF 正常结束    | `unknown / os_release_read_failed`    |
| reader 是 null         | `unknown / os_release_reader_missing` |
| 缺 `ID` 或 `VERSION_ID` | `unknown / missing_required_fields`   |
| 两字段都存在                | `verified / required_fields_present`  |


#### 测试证明与没有证明的内容

- 证明引号、空格和基本 key/value 解析；缺失/畸形字段返回 unknown。
- 证明 injected reader 的成功和打开失败路径。
- 当前测试没有直接制造真实 64 KiB 超限文件或底层 stream read error，因此这些分支主要由代码检查保证，仍是覆盖缺口。

**如何看出来**：常量定义固定路径和上限；while 循环按 4096 bytes 读取；`trim()`/`unquote()` 处理格式；每个提前 return 给出稳定 reason；测试通过 fake reader 隔离真实文件系统。

### 5.6 [L2] Kernel probe：直接调用 `uname(2)`

**相关文件**：`src/kernel_probe.hpp/.cpp`、`tests/kernel_probe_test.cpp`


| 问题     | 回答                                                                            |
| ------ | ----------------------------------------------------------------------------- |
| 解决什么问题 | 获取正在运行的 kernel release 和 machine architecture，不启动外部 `uname` 命令                |
| 输入     | 生产入口无参；测试入口接收 `UnameReader`                                                   |
| 输出     | `KernelObservation` 后转换成 `ProbeResult`                                        |
| 资源所有权  | `struct utsname buffer{}` 位于栈；成功后字符复制到 owning `std::string`                   |
| 失败时怎样  | syscall 失败保存 errno，返回 `unknown/uname_failed`；字段空返回 `unknown/uname_incomplete` |
| 测试证明什么 | 成功、syscall 失败 observation、缺 release、缺 machine、injected reader                 |


**如何看出来**：`::uname(&buffer)` 是唯一系统边界；失败后第一件事就是复制 `errno`；`decide_kernel_probe()` 只消费 observation。需要注意：测试重载没有像 CPU/Camera 那样显式拒绝 null reader，调用者当前必须遵守非 null 前置条件。

### 5.7 [L2] CPU probe：兼容 ARM/device-tree 与 x86

**相关文件**：`src/cpu_probe.hpp/.cpp`、`tests/cpu_probe_test.cpp`

#### 解决什么问题

只看 `/proc/cpuinfo` 的固定字段在 ARM 和 x86 上不可靠。该模块组合：

- `/proc/cpuinfo` 的可用 CPU 字段；
- `uname.machine` 架构；
- 可选 `/proc/device-tree/model` 板卡型号。

#### 输入与输出

- `read_bounded_file(path, limit) -> BoundedFileRead`
- `read_cpu_information_from_system() -> CpuObservation`
- `parse_cpu_information(cpuinfo, architecture, device_tree_model) -> ProbeResult`
- `collect_cpu_information(reader) -> ProbeResult`

#### 资源所有权与释放

两个文件都由局部 `ifstream` RAII 管理；`utsname` 是栈对象；observation 拥有复制后的 strings。parser 使用 `string_view` 在输入存活期间切片，成功时再复制成 evidence string。

#### 失败时怎样


| 条件                                | 结果                                         |
| --------------------------------- | ------------------------------------------ |
| `/proc/cpuinfo` 打不开/读取失败/超过 1 MiB | `unknown/cpu_metadata_read_failed`，带 errno |
| `uname` 失败                        | 同上                                         |
| device-tree model 不存在             | 非致命；x86 可继续用 `model name`                  |
| reader 是 null                     | `unknown/cpu_reader_missing`               |
| arch 或基础元数据不完整                    | `unknown/cpu_metadata_incomplete`          |
| 有 arch 但找不到 model                 | `unknown/model_missing`                    |
| arch + model 成立                   | `verified/cpu_identity_present`            |


#### 测试证明了什么

- ARM/RK3588 的 device-tree model 会去除 NUL/空白。
- x86 没有 device-tree 仍可用 `model name`。
- damaged cpuinfo、缺 model、read failure 和 null reader 都保持 unknown。

**如何看出来**：`find_cpuinfo_field()` 按行找冒号；`find_cpu_model()` 尝试多种 key；三元表达式优先板卡 model；文件大小上限分别为 1 MiB 和 4096 bytes。

### 5.8 [L1/L2] Camera probe：稳定身份而不是相信 `/dev/video0`

**相关文件**：`src/camera_probe.hpp/.cpp`、`tests/camera_probe_test.cpp`

#### 解决什么问题

枚举 `/sys/class/video4linux/video`*，解析 symlink 指向的真实 sysfs 路径，沿父目录寻找同一个 USB 设备的 VID/PID/serial，并用以下条件验证目标：

```text
driver == uvcvideo
vendor_id == target.vendor_id
product_id == target.product_id
```

node number 和 product display name 只用于定位/诊断，不是稳定身份。当前
`uvcvideo + VID/PID` 合同能确认目标型号类别；如果同时插入两台相同且都没有 serial
的设备，它不能唯一标识某一台物理相机。W2 还需要定义 `by-id`、USB topology/path
或端口绑定策略。

#### 输入与输出

```text
read_camera_inventory_from_system()
  -> CameraInventoryObservation{enumeration_succeeded, video_nodes, errno}

decide_camera_probe(observation, target)
  -> ProbeResult

collect_camera_probe(target, reader)
  -> ProbeResult
```

每个 `VideoNodeObservation` 保存当前 node、name、driver、VID、PID、serial 的值快照。

#### 资源所有权与释放

- `directory_iterator`、`path`、`error_code`、`ifstream` 都是局部对象。
- `read_first_line()` 的 ifstream 离开函数自动关闭。
- vector 和 string 值被 observation 拥有。
- 没有打开 `/dev/videoN`，所以这里还没有 V4L2 fd 或 MMAP buffer 所有权。

#### 失败时怎样


| 场景                        | reason                       |
| ------------------------- | ---------------------------- |
| sysfs 枚举/canonical 失败     | `camera_enumeration_failed`  |
| 没有 video node             | `camera_not_found`           |
| 有 node 但 USB VID/PID 不全   | `camera_identity_incomplete` |
| 只有 display name 相同        | `camera_identity_unverified` |
| VID/PID 不匹配或驱动不是 uvcvideo | `camera_identity_unverified` |
| 驱动 + VID/PID 匹配           | `camera_identity_verified`   |


#### 关键历史 bug 与回归测试

旧逻辑曾从真实摄像头祖先读取 VID/PID，却继续向更高 USB controller 目录借用 serial，拼出不存在的身份。现在 `select_nearest_complete_usb_identity()` 选择**最近一个同时含 VID/PID 的同一祖先记录**；如果该设备没有 serial，就保持空。

`CameraUsbIdentitySelectionTest.DoesNotBorrowSerialFromHigherUsbAncestor` 专门冻结这个规则。其他测试证明：

- 源码中名为 Astra Pro 的目标即使没 serial，仍可凭 uvcvideo + VID/PID 验证；
- name-only、misleading name、identity incomplete 都不能 verified；
- fake inventory reader 会进入纯 decision。

#### 测试边界

C++ 单元测试主要构造 observation，不真实遍历当前 sysfs。目标名称 Astra Pro 来自
`src/doctor.cpp` 的配置和对应单元测试；W1 公开 closeout 的 `udevadm`、sysfs、
`v4l2-ctl` evidence 只独立证明目标板上存在 VID:PID `2bc5:0501`、驱动为
`uvcvideo` 的 UVC 设备，没有单独保存产品名证据。两类证据互补，但不能把源码常量
冒充硬件实测结果。

### 5.9 [L1/L2] `process_runner`：受控外部进程执行器

**相关文件**：`src/process_runner.hpp/.cpp`、`tests/process_runner_test.cpp`

#### 解决什么问题

GStreamer 和 MPP probe 需要执行少量固定外部命令。直接 `system()`/`popen()` 会引入 shell 解析、命令注入、超时难处理和输出无界等问题。runner 提供：

- 完整 argv allowlist；
- 不经过 shell 的 `execve`；
- stdout/stderr 分开捕获；
- timeout；
- 每个流的 output limit；
- child/process group 终止与回收；
- launch failure 与正常非零退出区分。

#### 输入与输出

```cpp
CommandSpec{
    argv,
    timeout,
    output_limit
}

CommandResult{
    outcome,
    exit_code,
    stdout_text,
    stderr_text
}
```

`ProcessOutcome` 有 `exited`、`launch_failed`、`timed_out`、`output_limit_exceeded`。

#### 资源所有权时间线

```text
父进程创建 3 个 pipe
  stdout_pipe + stderr_pipe + launch_pipe
        |
        +-- fork 后 child 关闭所有 read end
        |     dup2(write_end -> stdout/stderr)
        |     关闭原 write end
        |     execve 新程序
        |     exec 失败则把 errno 写入 launch_pipe 后 _exit
        |
        +-- parent 关闭所有 write end
              把 read end 设为 nonblocking
              poll + read 排空输出
              waitpid 回收 child
              close 所有剩余 read end
```

具体所有者：

- `ChildStreams` 在逻辑上持有六个 fd，但这些 `int` 没有析构函数，依靠 `close_fd()` 手工清理。
- child 进程由 `run_command()` 创建；父进程必须 `waitpid` 回收。
- `DrainState` 拥有捕获到的 string；返回时 move 到 `CommandResult`。
- `spec.argv` 的 strings 由调用者的 `CommandSpec` 拥有；fork 后 child 地址空间有副本，直到 `execve`。

#### 为什么需要第三条 `launch_pipe`

只看 child exit `127` 无法区分“目标程序自己返回 127”与“exec 根本没成功”。launch pipe 设置 `FD_CLOEXEC`：

- `execve` 成功：内核自动关闭写端，父进程读到 EOF；
- `execve` 失败：child 先把 errno 写入 pipe，父进程返回 `launch_failed`。

#### 失败时怎样


| 场景                                  | 结果/清理                                             |
| ----------------------------------- | ------------------------------------------------- |
| argv 空、timeout 负数、argv 不在 allowlist | 创建 child 前返回 `launch_failed`                      |
| `pipe`/`fork` 失败                    | 关闭已创建 fd，返回 `launch_failed`                       |
| `execve` 失败                         | child 回传 errno，父进程回收并返回 `launch_failed`           |
| 正常 exit 非零                          | `outcome=exited`，保留真实 exit code                   |
| 被 signal 终止                         | exit code 统一为 `128 + signal`                      |
| 超时                                  | kill process group + child，waitpid，返回 `timed_out` |
| stdout 或 stderr 超限                  | 保留上限内文本，kill/reap，返回 `output_limit_exceeded`      |
| `read` 被 `EINTR`                    | 重试                                                |
| 非阻塞时暂时无数据                           | `EAGAIN/EWOULDBLOCK`，回到 poll                      |


#### 测试证明了什么

- 空 argv、shell 调用和未列入的完整 argv 会被拒绝。
- 固定 echo 成功；false 的非零退出被保留；signal 映射为 `128+15`。
- 不存在的 helper 是 launch failure。
- sleep 超时后被终止并回收。
- stdout 和 stderr 都执行 byte cap。

#### 没有证明什么

- 它不是通用安全 sandbox，只允许当前硬编码命令。
- 测试没有证明任意复杂进程树、所有系统资源耗尽或所有 `fcntl/poll` 失败组合。
- fd 目前仍是手工清理；W2 应用 `UniqueFd` 后要把同样的失败路径重新测试。

### 5.10 [L2] GStreamer probe：版本 + 必需 element

**相关文件**：`src/gstreamer_probe.hpp/.cpp`、`tests/gstreamer_probe_test.cpp`

#### 解决什么问题

只知道 `gst-launch-1.0` 存在还不够。W1 需要确认版本输出和五个 element：

```text
v4l2src jpegparse jpegdec appsrc appsink
```

collector 只允许两条固定命令：版本命令和 element inventory 命令。

#### 输入与输出

- 输入：`ProcessRunner` 函数指针；生产用 `run_command`，测试用 fake runner。
- 中间值：`GstreamerObservation`。
- 输出：`ProbeResult`。

C++ probe 的精确 argv 是 `gst-launch-1.0 --version`，以及一次
`gst-inspect-1.0 v4l2src jpegparse jpegdec appsrc appsink`。第 7 节逐个执行
`gst-inspect-1.0 ELEMENT` 的命令属于外部 closeout/runbook，两条路径不能混淆。

#### 资源所有权

GStreamer probe 自身只拥有 `CommandResult`、strings 和 vector，不持有子进程/fd；外部资源完全封装在 `process_runner` 的调用周期内。

#### 失败时怎样

优先级是：timeout -> output limit -> dependency/version failure -> missing element -> verified。缺 element 会生成 `missing=<element>` evidence。

#### 测试证明了什么

- 版本和五个 element 都有才 verified。
- missing dependency、missing element、timeout、output limit 分开报告。
- collector 只请求两条固定 argv。
- parser 接受真实 `Element:` 行和测试的一行一个 element 格式。

#### W1 closeout 中的真实差异

Doctor 当次 JSON 报告 GStreamer `unknown/gstreamer_elements_missing`，但外部逐项
`gst-inspect` 记录显示 element 存在，capture pipeline 也 exit `0`。目前只能确认以下
并列事实：

- Doctor 证明“当前 collector 的固定命令/解析路径没有验证通过”；
- external smoke 证明“另一次明确 pipeline 在目标环境完成了短运行”；
- 不能用 smoke 私自把 Doctor JSON 改成 verified，也不能用 Doctor unknown 否定已保存的独立 smoke。

现有 artifact 没有保存 Doctor 那次 `gst-inspect` 的原始 stdout/stderr，因此不能确定
根因。候选原因包括一次传入多个 element 的固定 argv 语义、parser 行为，或两次运行
之间的环境/时序状态变化。必须重跑 Doctor-side 固定 argv并保存原始 stdout/stderr，
才能判定是哪一项。这个差异不阻塞 W2，但应作为 probe backlog 保留。

### 5.11 [L2] MPP probe：能力必须由固定 sample 证明

**相关文件**：`src/mpp_probe.hpp/.cpp`、`tests/mpp_probe_test.cpp`

#### 解决什么问题

MPP 的设备节点或库文件“看起来存在”不等于编码能力可用。该 probe 分三层：

1. `/dev/mpp_service` 可读写；
2. 一个已知 `librockchip_mpp.so` 路径可读；
3. 固定 sample 使用固定 fixture 成功退出。

#### 输入与输出

- `MppAvailabilityReader -> MppAvailabilityObservation`
- `MppCommandRunner(CommandSpec) -> CommandResult`
- 二者合成 `MppObservation -> ProbeResult`

固定 sample argv 当前是：

```text
/usr/local/libexec/camcore/mpp_sample
  --fixture /usr/share/camcore/fixtures/nv12_640x480.yuv
```

#### 资源所有权

`access()` 只检查路径，不打开持久 fd。sample 进程资源由 runner 管理。输出 string 在 probe 中拼接后计算 FNV-1a，结果由 `ProbeResult.evidence` 拥有。

#### 失败时怎样


| 条件                     | reason                             |
| ---------------------- | ---------------------------------- |
| fixture 不存在            | `pending_e2_fixture`               |
| 设备/库/reader/runner 不可用 | `mpp_dependency_missing`           |
| sample timeout         | `mpp_sample_timed_out`             |
| 输出超限                   | `mpp_sample_output_limit_exceeded` |
| 未执行                    | `mpp_not_executed`                 |
| 执行但 exit 非零            | `mpp_sample_failed`                |
| 固定 sample exit 0       | `mpp_sample_verified`              |


#### 测试证明了什么

- 当前成功 sample 可以 verified，hash 为空也不否定 exit success。
- 缺 fixture 保持 pending，而不是 unsupported。
- 缺依赖、失败、timeout、output limit 分开。
- 只有 device name 不能证明能力。
- collector 必须执行固定 sample 命令。

#### 必须保留的限制

当前代码硬编码 `640x480` fixture，但 W1-short canonical fixture 是 `1280x720@30`。两者不是同一合同，因此 W1 没有为了刷绿而修改 probe，MPP 保持 unknown；在首次 MPP benchmark 前必须统一 fixture/sample 合同。

### 5.12 [L2] Python E1 collector：私有原始证据与公开脱敏 manifest

**相关文件**：`tools/collect_w1_e1.py`、`configs/w1/e1.example.json`、`tests/tools/collect_w1_e1_test.py`

虽然它不是 C++，但它是 W1 证据链的重要组成。


| 问题     | 回答                                                                                              |
| ------ | ----------------------------------------------------------------------------------------------- |
| 解决什么问题 | 用固定 config 执行环境命令，私下保存原始 stdout/stderr，公开发布脱敏字段、状态和哈希                                           |
| 输入     | `--config` JSON、环境变量 salt、当前系统/仓库/设备状态                                                          |
| 输出     | private run 目录、public `manifest.json`、`manifest.sha256`、进程退出码                                   |
| 资源所有权  | `Path`/bytes/dict 由 Python 管理；文件通过 context manager 或一次性 Path API 关闭；child 由 `subprocess.run` 管理 |
| 失败时怎样  | config/placeholder/隐私边界无效时 stderr + exit `2`；gate achieved `0`、not_achieved `1`、in_progress `3` |
| 测试证明什么 | 15 项覆盖配置、脱敏、parent lineage、fixture、dirty source、MPP、无 shell、超时/截断、唯一 run ID 等                   |


核心安全/可复现设计：

- config 上限 64 KiB；stdout/stderr 超过 1 MiB 时，collector 会在
`subprocess.run` 返回后标记并截断持久化内容。`subprocess.run` 此前已经把完整输出
缓存在内存中，所以这不是 C++ runner 那种运行时主动内存/output cap；
- `shell=False`，argv 是字符串数组；
- `LC_ALL=C` 固定可解析输出语言；
- salt 从 child 环境移除；
- private 文件 mode `0600`，目录 `0700`；
- public manifest 不保存原 serial、用户名、本机路径、MAC/IP；
- 对输出、binary、config、plugin、fixture 计算 SHA-256；
- unknown MPP 必须有 `reason + recheck_after`。

W1-short 决定冻结这个完整 collector，不再让它阻塞收尾。最终 closeout 采用更小的 manifest，并允许记录 dirty 状态；因此“完整 collector 会因 source dirty 返回 not_achieved”和“W1-short closeout 记录 dirty 但仍 achieved”属于两个不同 Gate 合同，不矛盾。

---

## 6. [L1/L2] 测试、TDD 与证据边界

### 6.1 64 个 C++ 测试的分层


| 测试层                     | 代表测试                      | 实际证明                                            |
| ----------------------- | ------------------------- | ----------------------------------------------- |
| 纯逻辑 unit                | status、parser、`decide`_*  | 固定输入到固定结果的行为                                    |
| collector + fake reader | OS/kernel/CPU/camera      | I/O 与 decision 的连接点可替换、错误能转换                    |
| runner integration      | `process_runner_test.cpp` | 当前 Linux 上真实 fork/exec/pipe/poll/wait 行为        |
| Doctor integration      | `DoctorReportJson`        | 六个真实 collector 能组成合法合同                          |
| CLI process test        | `DoctorCliTest`           | 构建出的二进制、argv、stdout/stderr、exit code            |
| HIL/external evidence   | closeout smoke            | 目标 Orange Pi 上 VID:PID `2bc5:0501` 的 UVC 设备短时能力 |


### 6.2 各模块测试覆盖重点


| 模块                             | 数量     | 重点                                               |
| ------------------------------ | ------ | ------------------------------------------------ |
| Version                        | 1      | 版本合同                                             |
| Doctor/status/result/OS parser | 9      | 状态、schema、不变值、序列化、OS parser                      |
| OS collector                   | 2      | fake read success/failure                        |
| Kernel                         | 5      | success、errno、缺字段、reader injection               |
| CPU                            | 8      | ARM/x86、optional DT、损坏输入、read/null failure       |
| Camera                         | 9      | 同祖先身份、无 serial、name 不可信、枚举失败                     |
| Process runner                 | 10     | allowlist、无 shell、exit/signal、timeout、output cap |
| GStreamer                      | 8      | version/elements、各类失败、固定命令和 parser               |
| MPP                            | 10     | fixture/dependency/sample/timeout/output cap     |
| CLI                            | 2      | 合法和非法用户流                                         |
| **合计**                         | **64** | 2026-08-04 本地重跑 64/64                            |


Python collector 另有 15 个 `unittest`，2026-08-04 本地重跑 15/15；对
`tools/collect_w1_e1.py` 的定向行覆盖率复核为 302 statements、61 missing、80%。

### 6.3 [L1] RED、GREEN、IMPROVE

```text
RED     先写期望行为，确认测试因缺少该行为而失败
GREEN   写最小实现，让同一个测试通过
IMPROVE 在测试保持全绿时重构，最后跑全量回归
```

有效 RED 必须是“断言因目标行为未实现而失败”，不是拼写错误、编译器找不到文件、测试未发现或网络依赖失败。不能通过降低断言来制造 GREEN。

Makefile 的 `tdd-red`/`tdd-green` 会把同一轮日志写到同一个 evidence 目录，并用 `.tdd-current` 防止 RED/GREEN 配错 run。

### 6.4 [L1] GoogleTest 断言

- `EXPECT_*`：非致命失败，当前测试函数继续执行，可一次看到多个差异。
- `ASSERT_*`：致命失败，当前测试函数立即停止，适合后续代码依赖该前置条件。
- `EXPECT_EQ(a, b)`：相等。
- `EXPECT_NE(a, b)`：不相等。
- `EXPECT_TRUE/FALSE`：bool 条件。
- `ASSERT_NO_THROW(expr)`：表达式不应抛异常。
- `SUCCEED()`：显式表示当前路径成功；真正通过仍要求没有其他断言失败。

例如访问 `evidence.at(0)` 前先 `ASSERT_EQ(evidence.size(), 2U)`，否则 size 已错时继续索引只会制造第二个无关故障。

### 6.5 [L2] CTest 与 GoogleTest 的关系

- GoogleTest 提供 `TEST()`、断言和测试可执行程序。
- `gtest_discover_tests()` 在构建后发现每个 GoogleTest case。
- CTest 统一注册、筛选和运行这些 case。
- `ctest -N` 只列出发现结果；`No tests were found` 绝不等于测试通过。

### 6.6 [L2] Sanitizer 证据怎么解释

- ASan 检查执行路径中的越界、UAF、double free 等地址错误。
- UBSan 检查执行路径中的部分未定义行为。
- “故意越界能被抓到”证明检测链路确实生效。
- “正常代码全绿”只证明本轮执行到的路径没有触发这些检查。
- `ASAN_OPTIONS=detect_leaks=0` 表示关闭 LeakSanitizer，不能声称已证明无泄漏。
- 用户态 ASan/UBSan 不验证内核驱动，也不发现所有逻辑错误或数据竞争。

### 6.7 [L1] 覆盖率不能由测试数量推断

W1 记录的是 **Python collector 行覆盖率达到 80%**。2026-08-04 本地使用 coverage
定向复核得到 302 statements、61 missing、80%。当前没有从 closeout 中得到“整个
C++ 项目 80% 行覆盖率”的独立报告。因此正确说法是：

```text
64 个 C++ 测试全绿
15 个 Python collector 测试全绿
Python collector 本次复核达到 80% 行覆盖率
不能据此宣称全部 C++ 源码达到 80% coverage
```

### 6.8 [L1] Unit test、smoke 和长期验证不能互相替代

```text
unit test  -> 证明特定输入/逻辑合同
integration/CLI test -> 证明模块连接和真实进程边界
hardware smoke -> 证明目标环境短时路径可用
long run/benchmark -> 证明稳定性和量化指标
```

W1 只完成了前三类中的当前最小集合，没有完成长期采集、资源守恒或性能分位数。

---

## 7. [L1-L3] W1 使用过的命令与指令

> [!note] 命令范围
> 第 7.1-7.8 节是 W1-short 和日常开发的核心命令；第 7.9-7.10 节主要来自完整 E1 collector，最终 W1-short 已把其中一部分延期；第 7.13 节是 W1 期间的 Orange Pi 网络排障旁支，不是 CamCore 构建命令。

### 7.1 [L1] CMake、Ninja、CTest 基础流程

```bash
cmake -S . -B build-ninja -G Ninja \
  -DBUILD_TESTING=ON \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build-ninja
ctest --test-dir build-ninja --output-on-failure
```


| 参数                                 | 含义                                       |
| ---------------------------------- | ---------------------------------------- |
| `cmake -S .`                       | 源码目录是当前仓库根目录                             |
| `-B build-ninja`                   | 所有生成文件和编译产物放入独立 build tree               |
| `-G Ninja`                         | 让 CMake 生成 Ninja 构建文件                    |
| `-DNAME=VALUE`                     | 设置一个 CMake cache 变量                      |
| `BUILD_TESTING=ON`                 | 进入 `if(BUILD_TESTING)`，构建测试目标            |
| `CMAKE_EXPORT_COMPILE_COMMANDS=ON` | 生成 `compile_commands.json` 供 clangd/工具读取 |
| `cmake --build`                    | 调用该 build tree 对应的底层构建器，这里是 Ninja        |
| `ctest --test-dir`                 | 到指定 build tree 中找已注册测试                   |
| `--output-on-failure`              | 成功保持简洁，失败时打印测试输出                         |


必须记住：**同一个 build 目录不能在 `Unix Makefiles` 与 Ninja 之间混用。** 生成器已写入 `CMakeCache.txt`，换生成器就换新目录。

只构建一个目标：

```bash
cmake --build build-ninja --target camcore_cli
cmake --build build-ninja --target camcore_unit_test
cmake --build build-ninja --target camcore_cli_test
```

`--target` 用于缩短反馈时间；最终仍要跑全量构建和回归。

### 7.2 [L1] Makefile 快捷入口


| 命令                                                                         | 等价作用                                      |
| -------------------------------------------------------------------------- | ----------------------------------------- |
| `make`                                                                     | configure + build                         |
| `make test`                                                                | configure + build + 全量 CTest              |
| `make tdd`                                                                 | 当前等价于 `make test`                         |
| `make clean`                                                               | 清理已编译目标，保留 CMake 配置和依赖                    |
| `make help`                                                                | 列出入口                                      |
| `make runID`                                                               | 保存时间、branch、commit、dirty 状态到新 evidence 目录 |
| `make tdd-red CASE=os_collector`                                           | 开始一轮预期失败并保存 RED build                     |
| `make tdd-green CASE=os_collector TEST_FILTER='^OsReleaseCollectorTest\.'` | 重用同一 run，构建并执行指定 GREEN 测试                 |


Makefile 不是另一套构建系统；它只是把 CMake + Ninja + CTest 的命令封装成稳定快捷入口。

可覆盖变量：

```bash
make BUILD_DIR=build-other build
make CMAKE=/path/to/cmake test
```

`?=` 表示“调用者没提供时才使用默认值”。

### 7.3 [L1/L2] 测试发现、筛选与覆盖率

```bash
ctest --test-dir build-ninja -N
ctest --test-dir build-ninja -R '^DoctorCliTest\.' --output-on-failure
./build-ninja/tests/camcore_unit_test \
  --gtest_filter='CameraProbeDecisionTest.*'
```


| 参数               | 含义                              |
| ---------------- | ------------------------------- |
| `-N`             | 只列出测试，不执行；用于确认是否真正 discover     |
| `-R REGEX`       | 只执行名字匹配正则的 CTest tests          |
| `--gtest_filter` | 直接运行 GoogleTest binary 时筛选 case |


Python collector：

```bash
python3 -m unittest -v tests/tools/collect_w1_e1_test.py
python3 -m coverage erase
python3 -m coverage run \
  --include='*/tools/collect_w1_e1.py' \
  -m unittest tests/tools/collect_w1_e1_test.py
python3 -m coverage report --show-missing --fail-under=80
```

- `-m unittest` 以 module 方式启动标准库测试器。
- `-v` 打印每个测试名。
- `--include` 只统计 collector 源文件。
- `--show-missing` 显示未覆盖行。
- `--fail-under=80` 小于 80% 时返回非零。

### 7.4 [L1] Sanitizer 构建

```bash
cmake -S . -B build-asan -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DBUILD_TESTING=ON \
  -DCAMCORE_ENABLE_SANITIZERS=ON
cmake --build build-asan
ctest --test-dir build-asan --output-on-failure
```

- Debug 保留更好的符号和诊断。
- `-fsanitize=address,undefined` 既需要编译插桩，也需要最终 executable 链接 runtime。
- `-fno-omit-frame-pointer` 改善 stack trace。

如果当前 ptrace 环境使 LeakSanitizer 本身无法工作，只能在记录限制后使用：

```bash
ASAN_OPTIONS=detect_leaks=0 ctest \
  --test-dir build-asan --output-on-failure
```

这不是“泄漏测试通过”。

### 7.5 [L1] CamCore CLI 与 JSON

```bash
./build-ninja/camcore doctor --json
./build-ninja/camcore doctor
```

- 第一条应输出 JSON 到 stdout 并返回 `0`。
- 第二条是故意的非法参数示例，应把 usage 写 stderr 并返回 `2`。

检查 shell 上一条命令退出码：

```bash
echo "$?"
```

检查 JSON 语法：

```bash
./build-ninja/camcore doctor --json | python3 -m json.tool
```

如果安装了 `jq`，也可使用 `jq .`；但 W1 的自动测试用 `nlohmann::json::parse()`，不依赖本机一定安装 jq。

### 7.6 [L1] Git、时间、哈希与 evidence


| 命令                              | 作用                                 |
| ------------------------------- | ---------------------------------- |
| `pwd`                           | 确认当前工作目录，避免在错误仓库执行                 |
| `git status --short`            | 紧凑显示 tracked/untracked 变更          |
| `git status --porcelain=v1`     | 为脚本提供稳定机器可读格式                      |
| `git rev-parse HEAD`            | 当前完整 commit SHA                    |
| `git rev-parse --short=12 HEAD` | 12 位短 SHA，适合 run ID                |
| `git branch --show-current`     | 当前 branch                          |
| `git diff`                      | 查看未暂存修改内容                          |
| `git diff --stat`               | 查看文件/行数摘要                          |
| `git diff --binary HEAD`        | 包括二进制 patch 的当前差异，用于 evidence hash |
| `git diff --check`              | 检查尾随空格、冲突 marker 等 whitespace 问题   |
| `git check-ignore -v PATH`      | 说明某个路径被哪条 ignore 规则忽略              |
| `date '+%Y%m%dT%H%M%S%z'`       | 本地带时区 run timestamp                |
| `date -u '+%Y-%m-%dT%H:%M:%SZ'` | UTC timestamp                      |
| `sha256sum FILE`                | 计算字节身份                             |
| `sha256sum -c manifest.sha256`  | 按 sidecar 重新校验文件                   |
| `stat -c '%n %s' FILE`          | 输出文件名和 byte size                   |
| `mkdir -p DIR`                  | 创建目录和缺失父目录；已存在不报错                  |
| `tee FILE`                      | 同时把 stdin 显示在终端并写文件                |


SHA-256 能证明“当前 bytes 与记录时相同”，不能单独证明来源可信、媒体语义正确或没有恶意替换整个记录链。

### 7.7 [L2] 操作系统、CPU 与工具链检查


| 命令                                                          | 读取什么                           |
| ----------------------------------------------------------- | ------------------------------ |
| `c++ --version`                                             | 编译器版本                          |
| `cmake --version`                                           | CMake 版本                       |
| `ninja --version`                                           | Ninja 版本                       |
| `cat /etc/os-release`                                       | OS ID、版本等                      |
| `uname -srmo`                                               | kernel name/release/machine/OS |
| `lscpu`                                                     | CPU architecture/topology/型号摘要 |
| `cat /proc/cpuinfo`                                         | kernel 暴露的逐 CPU 文本信息           |
| `cat /proc/device-tree/model`                               | device-tree 板卡型号，可能含结尾 NUL     |
| `cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor` | 当前 CPU governor                |
| `cat /sys/class/thermal/thermal_zone0/temp`                 | 温度原始值，常以毫摄氏度表示                 |


`/proc` 和 `/sys` 是内核导出的虚拟文件系统，不应假定其内容与普通磁盘文件完全相同；读不到也不能直接解释为硬件 unsupported。

### 7.8 [L1/L2] 摄像头身份、格式和 UVC smoke

先确认稳定 alias：

```bash
ls -l /dev/v4l/by-id/
readlink -f /dev/v4l/by-id/CONFIRMED_CAMERA
udevadm info --query=property \
  --name /dev/v4l/by-id/CONFIRMED_CAMERA
```

- `ls -l` 显示 symlink。
- `readlink -f` 解析所有 symlink，得到当次 `/dev/videoN`。
- `udevadm info` 获取 VID/PID、driver、serial/path 等属性。

枚举能力：

```bash
v4l2-ctl --list-devices
v4l2-ctl --device "$CAMCORE_DEVICE" --all
v4l2-ctl --device "$CAMCORE_DEVICE" --list-formats-ext
```

- `--all` 显示当前 capability、format、control 等综合信息。
- `--list-formats-ext` 枚举 pixel format、frame size 和 frame interval。

短时 UVC MMAP 采集：

```bash
timeout 15s v4l2-ctl \
  --device "$CAMCORE_DEVICE" \
  --set-fmt-video=width=1280,height=720,pixelformat=MJPG \
  --set-parm=30 \
  --stream-mmap=4 \
  --stream-count=150 \
  --stream-to=/dev/null
```


| 参数                      | 含义                            |
| ----------------------- | ----------------------------- |
| `timeout 15s`           | 外层硬超时，防止命令永久挂住                |
| `--set-fmt-video`       | 请求目标宽高和 MJPEG fourcc          |
| `--set-parm=30`         | 请求 30 fps                     |
| `--stream-mmap=4`       | 由 v4l2-ctl 申请 4 个 MMAP buffer |
| `--stream-count=150`    | 采集 150 帧，理论上约 5 秒             |
| `--stream-to=/dev/null` | 真正读取帧但丢弃 payload，不写大文件        |


这条命令使用了 V4L2 MMAP，不代表 CamCore 已实现 MMAP；实现者是 `v4l2-ctl`。

实机身份排查脚本中还使用了：

```bash
for n in /sys/class/video4linux/video*; do
  [ -e "$n" ] || continue
  readlink -f "$n"
  tr -d '\0' < "$n/name"
  udevadm info --query=property --path="$n"
done
```

- `for ...; do ...; done` 遍历匹配路径。
- `[ -e "$n" ]` 检查存在；`|| continue` 不存在就跳过本轮。
- `< FILE` 把文件接到 stdin。
- `tr -d '\0'` 删除 NUL，便于终端阅读。
- 所有变量引用都加双引号，避免空格和 glob 二次展开。

### 7.9 [L2] FFmpeg、GStreamer 与 fixture

#### FFmpeg capture smoke

```bash
timeout 20s ffmpeg -hide_banner -loglevel info \
  -f v4l2 \
  -input_format mjpeg \
  -video_size 1280x720 \
  -framerate 30 \
  -i "$CAMCORE_DEVICE" \
  -t 5 \
  -map 0:v:0 \
  -c:v copy \
  -f null -
```


| 参数                           | 含义                        |
| ---------------------------- | ------------------------- |
| `-f v4l2`                    | 输入 demuxer 是 Video4Linux2 |
| `-input_format mjpeg`        | 要求摄像头输出 MJPEG             |
| `-video_size` / `-framerate` | 目标尺寸/帧率                   |
| `-i`                         | 输入设备                      |
| `-t 5`                       | 运行约 5 秒                   |
| `-map 0:v:0`                 | 选择第一个输入的第一路视频             |
| `-c:v copy`                  | 不解码、不重编码，原样复制压缩 packet    |
| `-f null -`                  | 输出到 null muxer，不生成媒体文件    |


#### GStreamer inventory 与 capture

```bash
gst-inspect-1.0 --version
gst-inspect-1.0 v4l2src
gst-inspect-1.0 jpegparse
gst-inspect-1.0 jpegdec
gst-inspect-1.0 appsrc
gst-inspect-1.0 appsink
```

`gst-inspect-1.0 ELEMENT` 检查 element 是否注册，并显示 plugin、pad、property 和实际 `.so` Filename。

```bash
timeout 20s gst-launch-1.0 -e \
  v4l2src device="$CAMCORE_DEVICE" num-buffers=150 \
  ! image/jpeg,width=1280,height=720,framerate=30/1 \
  ! jpegparse \
  ! fakesink sync=false
```

- `!` 把前一个 element 的 src pad 连接到下一个 sink pad。
- `image/jpeg,...` 是 caps filter。
- `num-buffers=150` 让 source 产生有限 buffer 后 EOS。
- `-e` 在结束时向 pipeline 发送 EOS，便于正常收尾。
- `fakesink` 消费数据但不保存；`sync=false` 不按 clock 等待播放。

软件 H.264 路径在 `jpegparse` 后增加：

```text
jpegdec ! videoconvert ! openh264enc ! h264parse ! fakesink
```

但 W1 closeout 中 OpenH264 即使 process exit `0`，日志仍出现 `cmInitParaError`，因此不能只看 `$?` 就写 verified。

#### 同源 fixture 生成

```bash
CAMCORE_FIXTURE_DIR=artifacts/w1/fixtures
mkdir -p "$CAMCORE_FIXTURE_DIR"

ffmpeg -hide_banner -loglevel warning \
  -f lavfi \
  -i "testsrc2=size=1280x720:rate=30" \
  -frames:v 150 -an -threads 1 \
  -fflags +bitexact -flags:v +bitexact \
  -c:v mjpeg -q:v 3 -pix_fmt yuvj420p \
  -f mjpeg -n \
  "$CAMCORE_FIXTURE_DIR/source_1280x720_30fps.mjpeg"

ffmpeg -hide_banner -loglevel warning \
  -f mjpeg \
  -i "$CAMCORE_FIXTURE_DIR/source_1280x720_30fps.mjpeg" \
  -frames:v 150 -an -threads 1 \
  -pix_fmt nv12 -f rawvideo -n \
  "$CAMCORE_FIXTURE_DIR/decoded_1280x720_30fps.nv12"
```

- `lavfi testsrc2` 生成确定的测试图案源。
- `-frames:v 150` 固定帧数。
- `-an` 不要音频。
- `-threads 1` 降低并行带来的不确定性。
- `+bitexact` 请求更可重复的输出；最终仍以 canonical artifact + SHA-256 为准。
- `-q:v 3` 是 MJPEG quality 参数。
- `-pix_fmt nv12 -f rawvideo` 输出无 header 的紧密 raw NV12。
- `-n` 目标已存在时拒绝覆盖，避免意外改写 canonical fixture。

验证：

```bash
ffmpeg -v error -f mjpeg \
  -i "$CAMCORE_FIXTURE_DIR/source_1280x720_30fps.mjpeg" \
  -f null -
stat -c '%n %s' "$CAMCORE_FIXTURE_DIR"/*.nv12
sha256sum "$CAMCORE_FIXTURE_DIR"/*.mjpeg \
  "$CAMCORE_FIXTURE_DIR"/*.nv12
```

NV12 紧密排列公式必须记住：

```text
Y  = width * height                    = 1280 * 720 = 921600
UV = width * height / 2                = 460800
一帧 = width * height * 3 / 2          = 1382400 bytes
150 帧 = 1382400 * 150                 = 207360000 bytes
```

大小正确仍不能单独证明 UV 顺序、颜色范围、stride 和内容正确，所以还要有格式合同、decode/frame count 和哈希。

注意：当前仓库没有跟踪上面两个大体积 fixture 二进制，只保留合同、生成命令和
`fixture.sha256`。因此 `sha256sum -c` 只有在先取回 canonical 文件，或重新生成文件
后才有意义；“哈希已冻结”不等于“二进制已随仓库分发”。

### 7.10 [L3] 完整 E1 collector 的 MPP、网络、存储命令

这些命令要会认、会解释；W1-short 已延期完整网络/存储 Gate，不要求全部背下。

#### MPP inventory


| 命令                                                  | 用途                         |
| --------------------------------------------------- | -------------------------- |
| `stat /dev/mpp_service`                             | 节点类型、权限、owner/group        |
| `ldconfig -p`                                       | dynamic linker cache 中已注册库 |
| `find /usr /opt -maxdepth 5 -type f -iname '*mpp*'` | 有界搜索 MPP sample/文件         |
| `journalctl -k --since='-2 min' --no-pager`         | 最近 kernel log，关联 sample 运行 |
| `ffmpeg -hide_banner -h encoder=h264_rkmpp`         | FFmpeg 是否注册该 encoder 及选项   |
| `gst-inspect-1.0 mpph264enc`                        | GStreamer 是否注册相应 element   |


库/节点/encoder name 存在都是 inventory，不等于固定输入的 native sample 已成功。

#### Network


| 命令                                      | 用途                            |
| --------------------------------------- | ----------------------------- |
| `ip -details -json link show dev IFACE` | link 类型、MTU、flags 等 JSON      |
| `ip -json address show dev IFACE`       | 地址 JSON；公开证据需脱敏               |
| `ip -json route show`                   | 路由表 JSON                      |
| `ethtool -i IFACE`                      | 网卡 driver/firmware/bus info   |
| `ethtool IFACE`                         | link、speed、duplex 等           |
| `ethtool -k IFACE`                      | checksum/GSO/GRO 等 offload 开关 |
| `tc -s -j qdisc show dev IFACE`         | queue discipline 与统计 JSON     |


#### Storage and clock


| 命令                                                        | 用途                                |
| --------------------------------------------------------- | --------------------------------- |
| `findmnt --json -T PATH`                                  | 找到承载某路径的 mount/filesystem/options |
| `lsblk --json -o NAME,TYPE,SIZE,FSTYPE,MOUNTPOINTS,MODEL` | block device topology             |
| `df -B1 PATH`                                             | 以 bytes 显示容量和可用空间                 |
| `timedatectl show -p NTPSynchronized -p Timezone`         | NTP sync 和时区                      |


不要在未确认挂载点上直接运行无界 `fio` 或大文件写入。配置 baseline 与性能 benchmark 是两件事。

### 7.11 [L2] Collector 配置和运行命令

```bash
cp configs/w1/e1.example.json configs/w1/e1.local.json
rg -n 'REPLACE_' configs/w1/e1.local.json
python3 -m json.tool configs/w1/e1.local.json >/dev/null
```

- `cp` 复制可提交模板为本地私密配置。
- `rg` 最终应无输出，说明占位符已替换。
- `>/dev/null` 丢弃格式化 JSON，只用 exit code 验证语法。

salt 隐藏输入：

```bash
read -rsp "CAMCORE_E1_SALT: " CAMCORE_E1_SALT
echo
export CAMCORE_E1_SALT
```

- `-r` 不处理反斜杠转义；`-s` 不回显；`-p` 显示 prompt。
- salt 不应写入配置、命令行、Git 或日志。

运行 collector：

```bash
python3 tools/collect_w1_e1.py \
  --config configs/w1/e1.local.json
echo "exit=$?"
```


| 退出码 | 意义                                     |
| --- | -------------------------------------- |
| `0` | `achieved`                             |
| `1` | `not_achieved`，查看 blockers             |
| `2` | config/输入/执行参数错误                       |
| `3` | `in_progress`，典型为 inventory 等待 fixture |


校验公开结果和泄漏：

```bash
python3 -m json.tool evidence/w1/manifests/RUN_ID/manifest.json
sha256sum -c evidence/w1/manifests/RUN_ID/manifest.sha256
rg -n '/home/|/dev/v4l/by-id/|ID_SERIAL_SHORT=|ID_PATH=' \
  evidence/w1/manifests/RUN_ID
```

最后一条预期无敏感值输出。

### 7.12 [L1/L2] Shell 符号必须读懂


| 写法                            | 含义                                  |
| ----------------------------- | ----------------------------------- |
| `"$VAR"`                      | 展开变量并保持为一个参数；路径变量默认都应加引号            |
| `$(command)`                  | command substitution，把 stdout 作为字符串 |
| `\` 行尾                        | 命令在下一行继续；反斜杠后不能再有空格                 |
| `cmd1                         | cmd2`                               |
| `>`                           | 覆盖写文件                               |
| `>>`                          | 追加写文件                               |
| `2>&1`                        | 把 stderr 合并到 stdout 当前去向            |
| `< file`                      | file 作为 stdin                       |
| `/dev/null`                   | 丢弃写入的数据                             |
| `&&`                          | 前一条成功才执行下一条                         |
| `                             |                                     |
| `$?`                          | 最近一个前台 pipeline 的状态                 |
| `set -e`                      | 未处理的非零命令使脚本退出                       |
| `set -u`                      | 使用未定义变量时退出                          |
| `set -o pipefail`             | pipeline 中任一命令失败都使整体失败              |
| `${PIPESTATUS[0]}`            | Bash 中取得 pipeline 第一个命令真实退出码        |
| `[ -e PATH ]` / `[ -r PATH ]` | 检查存在 / 可读                           |


为什么 `tee` 常与 `pipefail` 一起用：

```bash
set -o pipefail
ctest --test-dir build-ninja --output-on-failure 2>&1 \
  | tee evidence/test.txt
status="${PIPESTATUS[0]}"
```

如果只看 `tee` 的 exit code，前面的 test 失败可能被掩盖。`PIPESTATUS[0]` 保留 ctest 的状态。

### 7.13 [L3] Orange Pi SSH/共享网络排障命令

这些命令是 W1 期间为了让板端能安装依赖、执行 smoke 而使用的环境排障，不属于 CamCore API。


| 命令                              | 判断哪一层                             |
| ------------------------------- | --------------------------------- |
| `ssh ubuntu@10.42.0.2`          | PC 到板端 SSH 是否可达                   |
| `ip route`                      | 板端地址和默认路由                         |
| `ping -c 3 10.42.0.1`           | 板端到共享网关的 L3 可达性                   |
| `ping -c 3 1.1.1.1`             | 不依赖 DNS 的互联网可达性                   |
| `getent hosts ports.ubuntu.com` | 系统 resolver/DNS 是否工作              |
| `ip route get 1.1.1.1`          | PC 选择哪个出口接口                       |
| `sudo ufw status verbose`       | UFW policy                        |
| `sudo nft list ruleset`         | nftables 完整规则                     |
| `sudo iptables -S FORWARD`      | forward chain policy/rules        |
| `sudo iptables -S DOCKER-USER`  | Docker 插入的用户转发链                   |
| `sudo apt update`               | 修复后对 DNS + TCP + repository 的综合验证 |


本次根因是 Docker 相关 forward 规则阻止共享网络转发。`iptables -I ...` 会修改系统防火墙状态，不能把历史修复命令当成通用命令反复执行；先检查当前 rule、interface 和 topology，再做最小、可回滚变更。

---

## 8. [L1-L3] 三级总复习清单

### 8.1 [L1] 必须能够脱口而出的内容

- W1 的核心是 E0 范围、E1 环境、E2 输入三类冻结，不是实现 capture。
- `W1-short achieved`，但 `Original W1 not-achieved; scope rebaselined`。
- `verified` 必须满足当前明确成功条件；失败/缺证据不是 `unsupported`，而是 `unknown`。
- `/dev/videoN` 会变化；摄像头身份依赖同一设备的 driver + VID/PID + 稳定 alias/path，不能只信名字。
- collector/observation/decision/result 分层，以及为什么这样可测试。
- `std::string` 拥有字符，`std::string_view` 不拥有字符。
- `ifstream` 自动关闭；裸 fd 必须在所有路径 close；child 必须 waitpid。
- `ProbeResult` 是不可变值，按值返回；`recheck_after` 不是第四种 status。
- CLI 正常 JSON 用 stdout + exit `0`；usage/错误用 stderr + 非零。
- 三条基础命令：configure、build、ctest。
- TDD 的 RED/GREEN/IMPROVE 及“有效 RED”的定义。
- unit test、硬件 smoke、长期稳定性证明的边界不同。
- MJPEG 1280x720@30 是目标输入；150 帧约 5 秒。
- 紧密 NV12 一帧 `width*height*3/2`，本 fixture 为 `1382400` bytes，150 帧为 `207360000` bytes。
- W2 顺序：`UniqueFd -> MappedRegion -> QUERYCAP -> formats -> stable identity -> probe CLI`。

### 8.2 [L2] 必须能沿源码讲清楚的内容

- `doctor_report_json()` 如何调用六个 probe 并组 JSON。
- 每个 probe 的输入/输出、resource owner、failure reason 和对应测试。
- fake reader 函数指针如何把真实 I/O 与纯判断分开。
- Camera 为什么必须从同一个 USB 祖先取 VID/PID/serial。
- `process_runner` 三条 pipe、fork/dup2/execve、poll、timeout/output cap、kill/reap 的生命周期。
- 为什么完整 argv allowlist + `execve` 比拼 shell string 更安全。
- 为什么保存 errno 要紧跟失败 syscall。
- `string_view` lifetime、`optional`、`move`、lambda、`any_of/all_of/find_if`。
- Doctor GStreamer unknown 与 external smoke success 为什么能同时成立。
- MPP 为什么设备和库存在仍不能 verified。
- Python collector 的 public/private 边界、salt、hash、shell=False、exit code。
- ASan/UBSan 能证明什么、不能证明什么。

### 8.3 [L3] 知道意思、需要时能查即可

- `FD_CLOEXEC`、`O_NONBLOCK`、`pollfd`、`EINTR/EAGAIN` 的具体 API 细节。
- `reinterpret_cast`、`const_cast` 和 wait status macros。
- FNV-1a 的常量和计算细节。
- nlohmann JSON template/serializer 内部实现。
- 完整 E1 双阶段 parent manifest 和 plugin hash 细节。
- network offload/qdisc、storage topology 命令的全部字段。
- MPP/RGA/DMA-BUF/硬件 A/B 的后续实现细节。
- benchmark schema、bootstrap、p95/p99 的正式统计方法。

---

## 9. [L1/L2] 补充：常见误区、已知限制与 W2 交接

### 9.1 [L1] 十个常见误区


| 错误说法                                     | 正确说法                                                       |
| ---------------------------------------- | ---------------------------------------------------------- |
| 有 `/dev/video0` 就找到目标相机                  | node 会变，必须验证稳定身份和格式                                        |
| 名字是 Astra Pro 就能 verified                | display name 只是提示，VID/PID/driver 才是当前合同                    |
| 命令不存在说明 unsupported                      | 通常只是 unknown/dependency_missing                            |
| 某次历史成功就能 verified                        | verified 描述当前 run 的明确证据                                    |
| Doctor unknown 表示设备一定不能用                 | 表示 Doctor 当前没有充分验证；需看 reason 和独立 evidence                  |
| exit code 0 就一定完成媒体语义                    | 还要检查 stderr/bus log/output，例如 OpenH264 的 `cmInitParaError` |
| 64 个测试通过就是 80% coverage                  | 测试数与行/分支覆盖率不是一回事                                           |
| ASan 全绿说明没有内存 bug                        | 只覆盖本轮执行路径和 ASan 能检测的类别                                     |
| `std::string_view` 会自动保存 string          | 它不拥有内存，原对象销毁后会悬空                                           |
| 外部 v4l2-ctl MMAP 成功说明 CamCore capture 完成 | 只证明工具/驱动/设备前置路径可用                                          |


### 9.2 [L2] 当前已知限制

1. Doctor GStreamer probe 与外部 smoke 结果存在差异；现有证据不能锁定根因，需要重跑固定 `gst-inspect` argv、保存原始 stdout/stderr，再复核 argv 语义、parser 和运行状态。
2. Doctor JSON 记录 camera node 为 `/dev/video1`，closeout smoke 当时使用 `/dev/video0`；这再次说明 node number 不是身份。VID/PID/driver 才是关联依据。
3. MPP probe 的固定 fixture 是 640x480，而 W1 canonical fixture 是 1280x720；首次 MPP benchmark 前必须统一。
4. OpenH264 pipeline process exit `0` 但日志有 encoder error，所以 software H.264 保持 unknown。
5. `process_runner` 的 fd 仍是手工管理，不是 RAII；W2 `UniqueFd` 应降低 unwind 风险。
6. Kernel injected reader 没有 null guard；当前调用点保证非 null，但合同不如其他 collector 完整。
7. C++ 单元测试大量覆盖纯 decision，但真实 sysfs、真实文件超限/stream error 和更多系统调用失败组合仍需 integration/HIL。
8. W1-short 未完成 C++ 全项目 coverage 报告、clang-tidy/clang-format 完整 Gate 和长期稳定性。
9. 当前仓库没有提交 canonical fixture 二进制；复现者必须取回或重新生成，并核对已提交 SHA-256。
10. `gate.md` 的 Deferred 行不是 Original W1 延期项的完整枚举；完整列表仍以 `docs/archive/w1/W1-resonable-short.md` 为准。
11. Camera 当前用 driver + VID/PID 验证型号类别；两台相同无 serial 设备同时存在时，仍缺少唯一物理设备选择策略。

### 9.3 [L1] 进入 W2 前的交接清单

- W1-short closeout 明确为 achieved。
- 目标摄像头型号类别（driver + VID/PID）和 MJPEG 1280x720@30 已确认。
- UVC MMAP 外部 smoke 成功。
- canonical MJPEG/NV12 合同、150 帧、大小和 SHA-256 已冻结；二进制需另行取回或重生成。
- 当前代码可构建，64 个 C++ 测试和 15 个 Python 测试通过。
- ASan/UBSan closeout evidence 通过。
- MPP 和 OpenH264 的 unknown/限制已在 closeout 中记录。
- `gate.md` 未枚举全部 Original W1 延期项；复核时必须同时查看 `docs/archive/w1/W1-resonable-short.md` 的完整清单。
- W2 先写 `UniqueFd` 失败测试，再写实现。
- `UniqueFd` 需证明 invalid fd、close once、move transfer、copy disabled、错误 unwind。
- `MappedRegion` 必须建立在清楚的 fd/length/`MAP_FAILED` 所有权合同上。
- 不把 W1 的外部 tool smoke 复制成 W2 内部实现结论。

### 9.4 [L1/L2] 口头自检题

不看本文，逐题用自己的话回答：

1. E0、E1、E2 分别冻结什么？为什么按这个顺序？
2. W1-short achieved 与 Original W1 not-achieved 为什么不矛盾？
3. verified、unsupported、unknown 的证据门槛分别是什么？
4. 为什么 `/dev/video0` 和摄像头名字不能作为稳定身份？
5. `ProbeResult` 的五个字段是什么？谁拥有其中的 string/vector？
6. `std::string` 与 `std::string_view` 的所有权差异是什么？
7. `std::optional` 在 Doctor 合同中解决什么问题？
8. 为什么 collector 和 decision 要分开？fake reader 又解决什么？
9. 从 `main.cpp` 哪几行能看出 stdout/stderr 和 exit code 合同？
10. OS、kernel、CPU、camera 各自读取哪些系统边界？
11. Camera 的历史 serial bug 是怎样产生的，测试如何防止复发？
12. `process_runner` 为什么不用 shell？为什么 allowlist 要匹配完整 argv？
13. 三条 pipe 分别做什么？父子进程分别关闭哪一端？
14. timeout/output limit 后为什么既要 kill 又要 waitpid？
15. `FD_CLOEXEC` 如何让父进程区分 exec 成功和失败？
16. GStreamer verified 需要哪些条件？external smoke 又多证明了什么？
17. 为什么 MPP 设备节点和 `.so` 存在仍不足以 verified？
18. `ctest -N` 与 `ctest --output-on-failure` 有什么区别？
19. 什么才是有效 RED？为什么编译器拼写错误不算？
20. ASan 主动检出、Sanitizer 全绿、普通测试全绿分别证明什么？
21. 1280x720 NV12 一帧为什么是 1382400 bytes？
22. 为什么 size + SHA-256 仍不能完整证明 raw NV12 语义？
23. W1 evidence 中哪几项仍是 unknown，为什么不阻塞 W2？
24. W2 为什么先做 `UniqueFd`，再做 `MappedRegion`？
25. 一个新模块完成后，你怎样回答“问题、I/O、所有权、失败、测试、证据位置”六问？

答不出的题不靠背答案解决：回到对应函数和测试，用一次最小实验重新建立理解。

---

## 10. [L3] 参考入口

- 上位方案：[[CamCore项目方案]]
- 四个月路线：[[未来4个月_CamCore核心学习与执行路线]]
- 简化范围：`docs/archive/w1/W1-resonable-short.md`
- W2-core 执行合同：`docs/archive/w2/W2-core.md`
- Doctor 合同：`docs/reference/doctor_contract.md`
- 原始 W1 学习指南：`docs/archive/w1/W1.md`
- CMake/Ninja/TDD：`docs/learn_log/2026-07-23-1.md`
- Sanitizer：`docs/learn_log/2026-07-24-1.md`
- CLI/JSON：`docs/learn_log/2026-07-24-2.md`
- Probe TDD：`docs/learn_log/W1_8.4_step3_probe_tdd.md`
- CLI TDD：`docs/learn_log/W1_8.4_step5_cli_tdd.md`
- E1 collector：`docs/learn_log/W1_9_E1_environment_freeze_tdd.md`
- Orange Pi 网络排障：`docs/learn_log/2026-07-27_orangepi_ssh_network.md`
- 最终证据：`evidence/w1/closeout/20260803T201704Z_d8db0d5ae9c2/`

> [!success] W1 最终掌握标准
> 能用 5-10 分钟从整体上解释 W1 为什么存在；能沿任一 probe 回答六问；能独立构建、筛选测试、运行 Doctor、检查真实 UVC 前置；能明确说出测试和 smoke 没有证明什么。达到这个标准后，进入 W2 才不是“跳到新代码”，而是把 W1 建立的所有权、失败和证据方法应用到真实 V4L2 资源层。

