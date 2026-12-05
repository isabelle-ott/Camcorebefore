---
title: W2-core
date: 2026-08-06
tags:
  - camcore
  - w2
  - v4l2
  - cpp
  - raii
  - tdd
aliases:
  - CamCore W2 Core
  - W2 核心执行合同
document_status: g0_frozen
w2_core_status: g0_achieved
source_phase: W2
source:
  - "[[W1_summary]]"
  - "[[W1-resonable-short]]"
  - "[[CamCore项目方案]]"
  - "[[未来4个月_CamCore核心学习与执行路线]]"
related:
  - "[[CamCore项目方案]]"
  - "[[未来4个月_CamCore核心学习与执行路线]]"
  - "[[W1_summary]]"
  - "[[W1-resonable-short]]"
---

# W2-core：资源安全与 V4L2 能力探测

本文档主要描述旧 W2 计划的资源所有权与摄像头能力探测合同，包括交付范围、失败处理和验收条件。

> [!abstract] 一句话结论
> W2-core 只闭合一条可交付的主链：CamCore 能安全拥有和释放 fd/mmap，能在真实目标板上只读地探测 V4L2 能力、格式、尺寸、帧率和设备身份，并输出可复核 JSON。它不实现 W3 的 streaming capture，也不因 MPP、GStreamer graph、性能或驱动旁线延期。

> [!note] 文档身份
> 这是 W2 开始前的执行合同和能力计划，不是完成声明。`w2_core_status` 只有在所有 Gate 和 closeout 条件满足后才改为 `achieved`。原始路线中的旁线延期必须在 closeout 中逐项列出，不能只写“其他延期”。

本文建立在 [[W1_summary]]、[[W1-resonable-short]] 和项目方案的 W2-W3 边界上。W1 已经证明目标环境、UVC 前置和输入合同；W2 开始把“外部工具能打开设备”变成“CamCore 自己能安全打开并解释设备”。

---

## 0. Capability

### 0.1 能力定义

| 项目 | W2-core 定义 |
| --- | --- |
| 主要操作者 | CamCore 开发者、板端验证者和后续 W3 Capture Core 实现者 |
| 新能力 | 给定一个受约束的 V4L2 device path，CamCore 能安全打开、读取 capability、枚举格式/尺寸/帧率、解析稳定身份并输出结构化报告 |
| 用户可见结果 | `camcore probe --device PATH --json` 返回可判断的成功或失败结果，不把 `/dev/video0` 当永久身份 |
| 后续消费者 | W3 `REQBUFS`/MMAP streaming、`poll`、`DQBUF/QBUF` 和逐帧 metadata |
| 成功信号 | 主机测试、失败注入、重复资源测试和目标 Orange Pi HIL 全部通过；没有未解释的 fd/mmap 增长 |
| 目标状态 | `W2-core: achieved`；未完成旁线写入 `deferred`，不修改事实 |

### 0.2 为什么需要 W2-core

W1 的简化主要移除了不阻塞 W2 的证据基础设施。W2 不应再次扩大为完整多媒体阶段，但也不能把资源所有权债推给 W3：一旦 `REQBUFS`、`mmap`、`DQBUF` 和 `QBUF` 同时出现，任何 fd 泄漏、映射失效、设备选错或错误路径不完整都会变成难以隔离的系统问题。

因此 W2-core 的收缩原则是：**删旁线，不删主骨架；删 streaming，不删资源合同。**

### 0.3 与原始路线的关系

原路线把 W2 定义为“C++ 资源管理与 V4L2 能力探测”，交付 `UniqueFd`、`MappedRegion`、稳定设备身份、格式/帧率枚举和失败路径测试；50 次重复 probe 无 fd/mmap 泄漏是周末验收条件。项目方案把更大的 RAII、format negotiation、buffer queue、`poll/eventfd` 和真实 capture trace 放在 W2-W3 的 Phase 1，其中真正的 streaming core 属于 W3。

本文件不是把原始 W2 改写成全部完成，而是提前声明一个可防守的最小交付面：

```text
W2-core = RAII resource layer + read-only V4L2 probe + evidence
W3      = real V4L2 streaming capture core
```

---

## 1. Scope

### 1.1 必须完成（W2-core）

以下项目是硬边界，不能以“先做一个 demo”替代：

- `UniqueFd`：move-only fd owner，定义无效值、析构关闭、move transfer、`release/reset` 和错误路径。
- `MappedRegion`：move-only address/length owner，定义 `MAP_FAILED`、零长度、`munmap`、move transfer 和错误 unwind。
- 最小、可传播的系统错误合同：操作名、资源/path 或 ioctl、原始 `errno`，以及面向 CLI 的稳定 reason。
- V4L2 `VIDIOC_QUERYCAP`：读取 capability，并正确处理 `V4L2_CAP_DEVICE_CAPS` 与 `device_caps` 的关系。
- 格式枚举：至少读取 pixel format、描述、frame size 和 frame interval；不假设只有 MJPEG。
- 稳定身份：关联当前 node、driver、USB VID/PID、serial 或稳定 topology/path；不能只依赖 node number 或 display name。
- `camcore probe --device PATH --json`：固定 schema、stdout/stderr 和 exit code 合同。
- 主机 unit/integration 测试、失败注入、重复资源测试、ASan/UBSan 证据。
- 目标 Orange Pi 上的真实 probe evidence，并确认目标 `MJPEG 1280x720@30` 能被枚举。

### 1.2 明确不做（W2-core）

- 不实现 `REQBUFS`、`QUERYBUF`、V4L2 buffer `mmap`、`QBUF`、`STREAMON`、`poll`、`DQBUF`、`STREAMOFF` 的完整 capture loop。
- 不保存真实采集帧，不做 30 分钟连续采集，不做 FPS、sequence gap 或 lease 守恒 Gate；这些属于 W3。
- 不接 GStreamer graph、`appsrc`、decode、H.264、record、RTP、RTSP、fanout、watchdog 或恢复状态机。
- 不实现 `FramePool`、`FakeCaptureBackend`、背压策略或跨线程 frame envelope。
- 不实现 `camcore-vcam`、VB2、内核模块、RGA、DMA-BUF 或驱动故障注入。
- 不把 MPP native sample 复测、benchmark schema、网络/存储基线或完整 E1 collector 扩展设为 W2 Gate。
- 不新增通用命令执行框架、通用错误框架或为未来所有设备预留的大型抽象。

### 1.3 旁线任务的处理

算法题、JD 矩阵、求职材料、教程润色和无 AI 练习继续保留在学习计划中，但不占用 W2-core 的工程 Gate。它们必须有独立记录，不要混入“W2 已完成”的技术证据。

### 1.4 时间盒与止损

- 建议 W2-core 使用 4-6 个有效工作日：前 3-4 天闭合 G1-G4，最后 1-2 天做 HIL、重复资源实验和 closeout。
- 原路线的日历日期只作历史参考；不能为了追赶旧日期降低资源安全或证据门槛。
- 任一非 blocker 的环境、工具或 schema 问题连续排查 60 分钟仍无结论，就保存最小 evidence，写入 deferred，并继续主链。
- 不因一个开放问题新增通用框架；若 G0 的决策无法在半天内收敛，先选择文档中的推荐方案并记录可逆性。
- G1/G2 的 owner 合同未通过时，不开始 G3；G3/G4 未通过时，不把 W2 标为 achieved，也不把失败推给 W3。

---

## 2. 三个掌握等级

| 等级 | W2-core 要求 |
| --- | --- |
| **L1：必须记住** | RAII、move-only、fd 与 `open/close`、`mmap/munmap`、`errno`、`QUERYCAP`、`V4L2_CAP_STREAMING`、node 不等于身份、失败必须 cleanup |
| **L2：需要深度理解** | 每条资源生命周期、V4L2 probe 状态机、capability 与枚举数据的关系、错误注入如何证明 owner、为什么 W2 不进入 streaming |
| **L3：简单知道** | FourCC 具体数值、所有 V4L2 pixel format、`fcntl`/`strace` 的全部参数、内核结构体的非相关字段 |

### 2.1 W2 结束时的口头标准

不看代码，能够回答：

1. fd 在哪个对象创建、转移和释放？
2. `MappedRegion` 如何知道自己是有效 mapping，为什么不能把 `MAP_FAILED` 当地址？
3. `QUERYCAP` 成功说明什么，不能说明什么？
4. 为什么格式枚举是只读探测，而不是格式协商或 capture？
5. 同型号、无 serial 的两台相机同时存在时，报告应该怎样避免误选？
6. open 成功但 ioctl 失败时，哪些资源必须已经释放？
7. 为什么 50 次 probe 的 fd 计数和单元测试的 fake syscall 证据不能互相替代？

---

## 3. Capability Contract

### 3.1 入口与边界

冻结的 CLI 入口：

```text
camcore probe --device /dev/v4l/by-id/... --json
```

最低输入规则：

- `--device` 必须出现且只能出现一次。
- 传入值作为一个 argv/path 使用，不经过 shell，不拼接 shell command。
- 允许的 path 仅为 `/dev/videoN`、`/dev/v4l/by-id/<component>` 和 `/dev/v4l/by-path/<component>`；完整规则以 [`docs/archive/w2/g0-scope-freeze.md`](g0-scope-freeze.md) 为准。
- path 的存在、可读性和可打开性分别报告；不能把“路径不存在”写成“设备不支持”。
- CLI 只读取设备，不改变 streaming state，不执行 `STREAMON`。

### 3.2 输出合同（冻结索引）

现有 `camcore doctor --json` 的六 probe 合同保持不变。W2 使用独立的 `V4l2ProbeReport`，不把 V4L2 细节塞进 W1 的 `ProbeResult`；规范 schema v1 以 [`docs/archive/w2/g0-scope-freeze.md`](g0-scope-freeze.md) 为准。

实现必须遵守 G0 冻结的 schema v1；完整规范、嵌套 `formats` 形状和失败输出示例只维护在 [`docs/archive/w2/g0-scope-freeze.md`](g0-scope-freeze.md)。运行时 JSON 可以包含真实的本地 path/identity，公开 evidence 必须另行脱敏；`probe_status` 与 `target` 永远分离。

### 3.3 stdout、stderr 和退出码

退出码和流的规范值已在 G0 冻结；实现不得沿用“可选部分 JSON”或把运行时诊断混入 stdout。完整表见 [`docs/archive/w2/g0-scope-freeze.md`](g0-scope-freeze.md)。

---

## 4. 资源与生命周期合同

### 4.1 `UniqueFd`

#### 责任

`UniqueFd` 唯一拥有一个 open file description 对应的进程 fd。它不拥有物理摄像头、USB 设备或 `/dev/videoN` 名称；关闭 fd 只结束当前打开实例。

#### 最小接口（G0 shape）

```cpp
class UniqueFd {
public:
    UniqueFd() noexcept;
    explicit UniqueFd(int fd) noexcept;
    ~UniqueFd() noexcept;

    UniqueFd(const UniqueFd&) = delete;
    UniqueFd& operator=(const UniqueFd&) = delete;
    UniqueFd(UniqueFd&& other) noexcept;
    UniqueFd& operator=(UniqueFd&& other) noexcept;

    [[nodiscard]] int get() const noexcept;
    [[nodiscard]] bool valid() const noexcept;
    [[nodiscard]] int release() noexcept;
    void reset(int new_fd = -1) noexcept;
};
```

G0 已冻结：不提供 `dup` 或 shared ownership；`reset(int new_fd = -1)` 只接管调用者明确交付的 fd，`release()` 交出裸 fd 后 owner 立即失效；所有 cleanup 失败进入可注入诊断 sink，析构不得抛异常。

#### 必测不变量

- copy constructor/assignment 不可用。
- moved-from 对象为 invalid，不再关闭资源。
- 一个 owner 最多对同一 fd 执行一次 close。
- destructor、move assignment、`reset` 的错误 unwind 不泄漏。
- `release` 转移裸 fd 后，`UniqueFd` 不再负责 close；调用者必须立即接管。
- `close` 失败不能让析构抛异常；必须交给 G0 冻结的 diagnostic sink。

### 4.2 `MappedRegion`

#### 责任

`MappedRegion` 拥有一段虚拟地址区间及其 length，并负责恰好一次 `munmap`。它不拥有映射背后的 fd；fd 和 mapping 是两个 owner，但具体设备是否允许 mapping 跨越 fd 关闭必须由设备 API 定义。W2 不依赖“关闭 fd 后 mapping 一定仍可用”这一假设。

#### 最小接口（G0 shape）

```cpp
class MappedRegion {
public:
    MappedRegion() noexcept;
    MappedRegion(void* address, std::size_t length) noexcept;
    ~MappedRegion() noexcept;

    MappedRegion(const MappedRegion&) = delete;
    MappedRegion& operator=(const MappedRegion&) = delete;
    MappedRegion(MappedRegion&& other) noexcept;
    MappedRegion& operator=(MappedRegion&& other) noexcept;

    [[nodiscard]] void* data() const noexcept;
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] bool valid() const noexcept;
    void reset() noexcept;
};
```

W2-core 先验证 mapping owner 的通用合同，不提前实现 V4L2 `QUERYBUF`/buffer mapping。真实 V4L2 buffer mapping 和 queue lease 属于 W3；W2 的 mapping 测试可以使用匿名 mapping 或可注入 syscall seam。如果未来确实需要放弃所有权，必须返回同时包含 address 和 length 的 ownership token，不能只返回裸地址。

#### 必测不变量

- `MAP_FAILED`、null、zero length 不被当作有效 region。
- moved-from region 不再调用 `munmap`。
- move assignment 先释放旧 region，再接管新 region，顺序可测试。
- `munmap` 失败不抛异常；失败必须进入诊断，并明确说明 syscall 已调用但内核是否释放成功无法由析构继续保证。
- address 与 length 始终成对保存，不能只保存裸指针。

### 4.3 fd、mapping 和 V4L2 node 的层次

```text
物理 USB camera
  -> USB interface
    -> uvcvideo driver
      -> /dev/videoN node
        -> open() 返回进程 fd
          -> mmap() 返回用户态 region
```

关闭 fd 不会删除物理设备；释放 mapping 也不等于停止 streaming。W2 只建立 fd/region 的所有权基础和只读 ioctl 探测，不能提前宣称 capture lease 已经守恒。

---

## 5. V4L2 Probe Contract

### 5.1 只读状态机

```text
Created
  -> PathValidated
  -> Opened (UniqueFd)
  -> CapabilityRead
  -> FormatsEnumerated
  -> IdentityResolved
  -> Reported

任一阶段失败 -> Failed(reason, errno/operation)
所有终态 -> RAII cleanup
```

每个阶段只能使用前一阶段已证明的资源。失败时不继续猜测后续字段，不把部分数据伪装成 verified。

### 5.2 `QUERYCAP`

必须读取并保存：

- `driver`
- `card`
- `bus_info`
- `version`
- `capabilities`
- `device_caps`

如果 `capabilities & V4L2_CAP_DEVICE_CAPS` 非零，报告中的 effective capabilities 使用 `device_caps`；否则使用 `capabilities`。至少明确判断：

- 是否支持 single-planar capture：`V4L2_CAP_VIDEO_CAPTURE`
- 是否支持 multi-planar capture：`V4L2_CAP_VIDEO_CAPTURE_MPLANE`
- 是否支持 streaming：`V4L2_CAP_STREAMING`

当前 W3 provisional contract 以 single-planar UVC capture 为目标；如果设备只声明
multi-planar capture，W2 仍应完整报告这个事实，但 target/W3 compatibility 应是已知
不匹配，而不是把它误报成普通 `unknown`。

打开 flags 已由 G0 固定为 `O_RDWR | O_NONBLOCK | O_CLOEXEC`；不允许因设备拒绝读写而隐式 fallback。

W2 不调用 `STREAMON`，所以 capability 为 streaming 只表示驱动声明支持，不表示已经成功采集。

### 5.3 格式、尺寸和帧率枚举

建议调用顺序：

```text
VIDIOC_ENUM_FMT(index++)
  -> for each pixel format:
       VIDIOC_ENUM_FRAMESIZES(pixel_format, size_index++)
         -> for each size:
              VIDIOC_ENUM_FRAMEINTERVALS(pixel_format, width, height, interval_index++)
```

每类 `ENUM_*` 都要区分“正常枚举结束”和“真正失败”：在对应 index 返回 `EINVAL` 通常表示没有更多项目；`EIO`、`ENOTTY` 或其他错误才进入 failure reason。每次请求的结构体要先清零，且设置有限的最大 index/条目数，避免异常驱动造成无限枚举。frame interval 要保留原始 rational；分母为零或无法解释的值不能转换成 30 fps。

必须保留：

- FourCC 原值和可读四字符表示。
- `description`，但不把 description 当身份。
- discrete frame size；stepwise/continuous 要报告类型和边界，不得伪装成离散列表。
- discrete frame interval；stepwise/continuous 要保留 numerator/denominator 和范围。
- 每次 ioctl 的 index、pixel format、size 和 interval 失败原因。

目标判断只做观察：`MJPG + 1280x720 + 30 fps` 存在则 target present；不存在则报告 missing/unknown。W2 不执行 `S_FMT`，不改变设备当前格式。

### 5.4 稳定身份

身份需要分两层：

| 层 | 能证明什么 | 不能证明什么 |
| --- | --- | --- |
| 型号身份 | driver + VID/PID 与目标匹配 | 两台同型号设备中的物理哪一台 |
| 物理身份 | serial、`/dev/v4l/by-id`、USB topology/path 或明确端口策略 | 设备永远不会重新枚举 |

如果没有 serial 且有多个同 VID/PID 设备，probe 必须输出 `ambiguous` 或稳定错误，不能按枚举顺序偷偷选第一个。单设备环境可以报告型号 verified，但要保留“物理唯一性未证明”的字段或 evidence。

### 5.5 失败分类

| 阶段 | 示例 | 建议 reason | 资源要求 |
| --- | --- | --- | --- |
| path | 缺参数、路径不存在、类型不符 | `invalid_device_path` | 不应创建 fd |
| open | 权限拒绝、设备忙、设备消失 | `device_open_failed` | 已创建资源全部回收 |
| capability | `QUERYCAP` 失败、非 V4L2 | `querycap_failed` / `not_v4l2_device` | `UniqueFd` 离开作用域即 close |
| capability | 不支持 capture/streaming | `capture_capability_missing` | 不进行枚举或按策略标记 partial |
| format | enum ioctl 失败、返回非法结构 | `format_enumeration_failed` | fd 仍由 RAII 持有 |
| identity | VID/PID 缺失、不匹配、多个候选 | `identity_incomplete` / `identity_mismatch` / `identity_ambiguous` | 不报告 verified |
| target | 没有 MJPG 1280x720@30 | `target_mode_missing` | 命令可完成，能力结论不是 crash |
| system | `EINTR`、`EIO`、未知 errno | `syscall_failed` + operation + errno | 不丢失原始 errno |

`unsupported` 只用于设备明确声明不支持的能力；路径、权限、ioctl 错误和证据不足应保持 `unknown` 或稳定 failure reason。

---

## 6. Implementation Contract

### 6.1 推荐模块边界

```text
include/camcore/
  unique_fd.hpp              # 若需要公共复用，再放入 include；否则先留 src/
  mapped_region.hpp
  v4l2_probe.hpp             # CLI 稳定接口

src/
  unique_fd.cpp              # 若实现不只在头文件
  mapped_region.cpp
  v4l2_syscalls.hpp/.cpp     # open/ioctl/mmap/munmap/close seam
  v4l2_probe.hpp/.cpp        # observation + decision + report
  v4l2_identity.hpp/.cpp     # sysfs/by-id/topology 解析

tests/
  unique_fd_test.cpp
  mapped_region_test.cpp
  v4l2_syscalls_test.cpp
  v4l2_probe_test.cpp
  v4l2_cli_test.cpp
```

这是建议的拆分，不是要求一次创建所有文件。优先保持现有仓库的“真实 I/O collector + 纯 decision/parser”模式；不要为了抽象而复制 W1 的 `ProbeResult` 结构。

### 6.2 syscall seam

测试需要能够控制以下边界：

```cpp
struct V4l2Syscalls {
    int (*open_device)(const char* path, int flags);
    int (*close_fd)(int fd);
    int (*ioctl_device)(int fd, unsigned long request, void* arg);
    void* (*map_region)(void* addr, std::size_t length,
                        int prot, int flags, int fd, std::int64_t offset);
    int (*unmap_region)(void* addr, std::size_t length);
};
```

实际签名可按 C++17 和现有风格调整。关键不是函数指针的具体形式，而是：

- 测试能注入 `open/ioctl/mmap/munmap/close` 的失败。
- 生产路径只经过一个明确 seam，避免测试替换半套系统调用。
- 每个失败点都能观察 owner 是否清理。
- `errno` 必须在失败 syscall 后立即保存，之后再构造诊断字符串。

### 6.3 结果与错误对象

错误对象已由 G0 冻结；C++ 内部字段可使用适合语言的名称，但序列化必须产生固定 JSON 键：

```cpp
struct ErrorContext {
    std::optional<int> format_index;
    std::optional<int> size_index;
    std::optional<int> interval_index;
};

struct SystemError {
    std::string code;
    std::string stage;
    std::string operation;
    std::string resource;
    std::optional<std::string> ioctl;
    std::optional<int> error_number;
    std::string message;
    ErrorContext context;
};
```

序列化时 `error_number` 映射为 JSON 的 `errno`；`ioctl` 和 `error_number` 没有值时写 `null`。结果使用自有 `V4l2ProbeReport` 返回，不引入第三方 result 库，也不修改 W1 `ProbeResult`。

### 6.4 线程与并发边界

W2 probe 是同步、单线程、只读操作。不得在 W2 为未来 capture 提前引入 worker thread、eventfd、取消状态机或共享 queue。这样可以让每个 fd/ioctl 生命周期在一个调用栈中可见，W3 再单独设计线程 owner。

---

## 7. TDD 与验证计划

### 7.1 执行顺序

```text
G0 冻结合同
  -> G1 UniqueFd RED/GREEN
  -> G2 MappedRegion RED/GREEN
  -> G3 syscall seam + V4L2 observation/decision
  -> G4 real CLI + JSON
  -> G5 target HIL + repeated resource test
  -> G6 closeout
```

每一阶段先写一个能因目标行为缺失而失败的测试，再写最小实现。编译错误、测试发现失败或断言写错不算有效 RED。

### 7.2 `UniqueFd` 测试矩阵

| 测试 | 证明 |
| --- | --- |
| default invalid | 初始对象不关闭无效 fd |
| owns valid fd | scope 结束后 fd 不再可用 |
| move construction | owner 转移，源对象不再 close |
| move assignment | 旧资源先释放，新资源后接管 |
| copy disabled | 编译期禁止双 owner |
| `release` | 裸 fd 明确转移，RAII 不再 close |
| `reset` | 替换和释放顺序明确 |
| close failure | 析构不抛异常，诊断策略稳定 |
| error unwind | 中间步骤失败仍无泄漏 |

### 7.3 `MappedRegion` 测试矩阵

| 测试 | 证明 |
| --- | --- |
| invalid/`MAP_FAILED` | 错误返回不成为有效 owner |
| valid anonymous mapping | address/length 成对保存 |
| move construction/assignment | 只由最终 owner unmap |
| zero length | 不创建非法 mapping |
| unmap failure | 析构不抛异常，记录 syscall 失败且不声称已释放 |
| injected mmap/munmap failure | unwind 路径不泄漏、不重复释放 |
| copy disabled | 不允许两个对象释放同一地址 |

### 7.4 V4L2 probe 测试矩阵

| 层 | 测试重点 |
| --- | --- |
| path validation | 缺参数、未知根路径、非字符设备、符号链接策略 |
| `QUERYCAP` parser | device caps flag、capture/streaming bits、空字段 |
| format parser | MJPG、YUYV、未知 FourCC、重复 index、非法返回值 |
| size/interval parser | discrete、stepwise、continuous 和边界值 |
| identity decision | VID/PID 命中、driver 不符、serial 缺失、同型号歧义 |
| syscall failure | open/ioctl/enum 每个阶段失败和 errno 保留 |
| partial observation | 部分枚举失败不伪造完整 verified |
| CLI contract | JSON stdout、usage stderr、稳定 exit code |

### 7.5 重复资源 Gate

“50 次 probe 无 fd/mmap 泄漏”必须拆成两个可解释的实验：

1. 对真实或 fake probe 连续运行 50 次，记录 `/proc/self/fd` 数量或等价 fd snapshot；起止差异必须为零，异常路径也要覆盖。
2. 对 `MappedRegion` 的创建、move、失败和析构连续运行 50 次，使用 syscall spy、mapping 计数或可复核的进程地址证据确认 `munmap` 次数与成功 mapping 数一致。

单纯看到程序退出码 `0` 不证明资源释放；单纯 ASan/UBSan 也不等价于 fd 泄漏检测。

### 7.6 Sanitizer 与真实板端

- Debug warning gate 必须通过。
- ASan/UBSan 全量 C++ 测试必须通过；若关闭 LeakSanitizer，closeout 必须明确写出，不能声称已证明无泄漏。
- 主机 fake syscall 测试证明错误路径；目标板 HIL 证明真实 V4L2 UAPI 和设备状态，两者不能互相替代。
- 可选使用 `strace -e trace=openat,ioctl,mmap,munmap,close` 做诊断；strace 输出是辅助证据，不替代测试断言。

---

## 8. 分阶段执行清单

### G0：Scope freeze（先做）

- [x] 创建 `feat/w2-core` 并记录 W1 基线 commit；不修改 W1 已通过模块。
- [x] 冻结 JSON schema、退出码、path policy、identity confidence 和错误对象形式；规范来源为 [`docs/archive/w2/g0-scope-freeze.md`](g0-scope-freeze.md)。
- [x] 写出所有 deferred 项的完整列表，并给每项一个未来触发条件。
- [x] 明确 W2 不调用 `STREAMON`，不实现 W3 capture loop。

**G0 通过标准**：任何人能在 5 分钟内说出 W2-core 做什么、不做什么、如何判定完成。已由 [`docs/archive/w2/g0-scope-freeze.md`](g0-scope-freeze.md) 的 teach-back 清单固定。

### G1：UniqueFd

- [x] 先写失败测试，再实现 move-only owner。
- [x] 加入 warning-clean 编译和基础 API 文档。
- [x] 验证 invalid fd、close once、move transfer、copy disabled、reset/release 和 unwind。

**G1 通过标准**：单元测试证明每个 fd 只有一个 owner，失败路径不泄漏。

实现与 API 合同见 [`src/platform/unique_fd.hpp`](../../../src/platform/unique_fd.hpp) 和
[`docs/reference/unique-fd.md`](../../reference/unique-fd.md)；主机单元测试见
[`tests/platform/unique_fd_test.cpp`](../../../tests/platform/unique_fd_test.cpp)。warning-clean 全量 CTest
以及关闭 LeakSanitizer 后的 ASan/UBSan `UniqueFdTest` 均通过；fd cleanup 由真实
fd 断言和注入 close/sink 计数证明，不以 LeakSanitizer 代替。
`UniqueFd` 的 gcov/lcov 结果为 96.0% 行覆盖率（48/50）和 92.3% 函数覆盖率
（12/13）。

### G2：MappedRegion

- [x] 先写 `MAP_FAILED`、zero length、move 和 unmap 测试。
- [x] 决定是否通过 syscall seam 注入 `mmap/munmap` 失败。
- [x] 不接入 `REQBUFS`；只证明 region owner 合同。

G2 边界决策（2026-09-02）：

- `MappedRegion` 只拥有 `address + length`，不负责调用 `mmap`。
- `MAP_FAILED` 输入已覆盖；实际 `mmap` syscall seam 延后到 G3 的
  `v4l2_syscalls`。
- G2 未接入 `REQBUFS`；真实 V4L2 buffer mapping 和 queue lease 属于 W3。

**G2 结论**：主机上的 region owner 合同已通过；G3 可以开始实现
`v4l2_syscalls` seam 和只读 V4L2 observation。

**G2 通过标准**：mapping address/length 始终成对，move 后只释放一次。

### G3：V4L2 observation/decision

- [ ] 实现受约束 path validation 和 `open`。
- [ ] 实现 `QUERYCAP`，正确计算 effective caps。
- [ ] 实现格式、frame size、frame interval 枚举。
- [ ] 实现 identity resolver 和 ambiguous policy。
- [ ] 为每个 ioctl failure 保留 operation、request/index 和 errno。

**G3 通过标准**：fake syscall/fixture 测试覆盖成功、部分失败和目标格式缺失。

### G4：CLI

- [ ] 实现 `camcore probe --device PATH --json`。
- [ ] 输出 schema version、requested path、identity、caps、formats、target status 和 errors。
- [ ] 确保正常 JSON 不混入日志；错误信息走 stderr。
- [ ] 写 CLI process test，验证 argv、stdout/stderr 和 exit code。

**G4 通过标准**：主机可运行 deterministic fake/integration CLI，schema validation 通过。

### G5：目标板 HIL

- [ ] 在 Orange Pi 上运行 probe，保存原始 JSON、命令、版本和当前 node 映射。
- [ ] 确认 `uvcvideo`、VID/PID、稳定路径策略和 `MJPG 1280x720@30`。
- [ ] 在同一进程内连续调用 50 次 probe API，保存 fd snapshot；另行运行 50 次 mapping lifecycle 测试，保存 `munmap` 计数/映射证据。由于 W2 不做 V4L2 buffer mapping，mapping 实验默认在主机测试 harness 中完成；单独启动并退出 50 个 CLI 进程只能证明进程边界行为，不能证明进程内没有泄漏。
- [ ] 对权限、设备消失或 ioctl 失败至少保存一类真实或可重放 evidence。

**G5 通过标准**：真实设备报告与 W1 fixture/模式合同一致，且没有未解释的资源增长。

### G6：Closeout

- [ ] 运行 build、CTest、Sanitizer 和必要的 Python regression。
- [ ] 保存 `w2-core` closeout 目录，不覆盖 W1 evidence。
- [ ] 记录 achieved、deferred、blocked 三类结果。
- [ ] 明确 W3 的第一条入口：`REQBUFS -> QUERYBUF -> mmap -> QBUF -> STREAMON`。

---

## 9. 命令手册

### 9.1 主机构建与测试

```bash
cmake -S . -B build-w2-core -G Ninja -DBUILD_TESTING=ON
cmake --build build-w2-core
ctest --test-dir build-w2-core --output-on-failure
```

Sanitizer：

```bash
cmake -S . -B build-w2-core-asan -G Ninja \
  -DBUILD_TESTING=ON -DCAMCORE_ENABLE_SANITIZERS=ON
cmake --build build-w2-core-asan
ASAN_OPTIONS=detect_leaks=0 \
  ctest --test-dir build-w2-core-asan --output-on-failure
```

### 9.2 板端前置检查

```bash
readlink -f /dev/v4l/by-id/*
v4l2-ctl --all --device /dev/videoN
v4l2-ctl --list-formats-ext --device /dev/videoN
stat -c '%A %U:%G %t:%T %n' /dev/videoN
```

这些命令只用于核对 path、权限和外部事实；它们成功不等于 CamCore probe 已实现。

### 9.3 CamCore probe

```bash
./build-w2-core/camcore probe --device /dev/v4l/by-id/REDACTED --json \
  > evidence/w2-core/probe.json \
  2> evidence/w2-core/probe.stderr
probe_status=$?
printf 'probe_exit_code=%s\n' "$probe_status"
```

保存 command line、exit code、stdout、stderr 和 `sha256sum`。不要把真实 serial、MAC、IP 或私人绝对路径直接放入公开 evidence。

### 9.4 资源诊断

资源 Gate 应由同一进程内的测试 harness 完成；实现对应测试后，可以使用类似命令筛选它：

```bash
./build-w2-core/tests/camcore_unit_test \
  --gtest_filter='V4l2ProbeResourceTest.RepeatedProbeDoesNotGrowFdCount'
```

测试内部在 50 次调用前后记录 `/proc/self/fd` 或等价 fd snapshot；`MappedRegion` 则通过 syscall spy、mapping 计数或其他可复核方法验证 `munmap` 次数。单独启动并退出 50 个 CLI 进程不能证明进程内无泄漏，因为进程退出会由内核回收剩余 fd。

可选诊断：

```bash
strace -f -e trace=openat,ioctl,mmap,munmap,close \
  ./build-w2-core/camcore probe --device /dev/videoN --json
```

---

## 10. Closeout 合同

### 10.1 Evidence 布局

建议只创建一个 W2-core closeout 目录：

```text
evidence/w2-core/<UTC>_<short-commit>/
  run.txt
  probe-command.txt
  probe.json
  probe.stderr
  identity.txt
  formats.txt
  build-test.txt
  sanitizer.txt
  resource-repeat.txt
  gate.md
```

如果包含目标板原始路径或 serial，保留 private artifact；公开目录只放脱敏版本和 hash。

### 10.2 `gate.md` 模板

```text
W2-core status: achieved | blocked | in_progress
Commit / dirty state:
Build / CTest:
Sanitizer:
UniqueFd tests:
MappedRegion tests:
V4L2 QUERYCAP:
Format/size/interval enumeration:
Identity policy and result:
Target mode MJPG 1280x720@30:
50-run fd resource result:
50-run mmap resource result:
Blocking issue:
Deferred items (complete list with trigger):
W3 handoff: ready | not_ready
```

`gate.md` 必须单独回答三件事：

1. 哪些事实已由测试或 HIL 证明？
2. 哪些能力没有做、为什么不阻塞 W3？
3. W3 开始时的第一个可执行任务是什么？

### 10.3 Achieved 定义

只有以下条件全部满足，才能写 `W2-core status: achieved`：

- G1-G5 全部通过。
- 主机和目标板的结果没有互相矛盾，差异有解释和 evidence。
- 所有失败路径都保留稳定 reason 和原始 errno/operation。
- 重复资源实验没有未解释的 fd 或 mapping 增长。
- deferred 清单完整，且每项有后续触发条件。

### 10.4 Blocked 定义

以下任一项应阻止 W3，而不是被写成 unknown 后继续：

- 目标设备无法确认或 identity policy 会误选设备。
- 目标 `MJPG 1280x720@30` 不存在，或 `QUERYCAP` 无法证明 capture/streaming 前置能力。
- 真实 probe 或错误路径存在 fd/mmap 泄漏。
- CLI 输出不稳定，无法被脚本解析或无法区分能力缺失与执行失败。

MPP、GStreamer encoder、benchmark、驱动和完整 capture loop 不属于上述 W2-core blocker。

---

## 11. G0 决策索引

以下问题已在 G0 关闭，规范值和理由见 [`docs/archive/w2/g0-scope-freeze.md`](g0-scope-freeze.md)：

1. D1：新建 `V4l2ProbeReport`，不改 Doctor 的 `ProbeResult`。
2. D2：路径只限 `/dev/videoN`、`/dev/v4l/by-id/<component>`、`/dev/v4l/by-path/<component>`。
3. D3：型号和物理身份分开；同型号无 serial/topology 为 `ambiguous`，不自动选第一个。
4. D4：W2 只做通用 `MappedRegion` owner；V4L2 buffer mapping 留给 W3。
5. D5：cleanup `noexcept`，失败进入可注入诊断 sink，不重试 `close/munmap`。
6. D6：只读 `QUERYCAP/ENUM_*` 的 `EINTR` 最多重试 3 次。
7. D7：target mode 与 streaming 状态分离。
8. D8：30 fps 使用精确 `1/30` rational，不用浮点误差窗口。

---

## 12. Handoff

### 12.1 W3 入口

W2-core 完成后，W3 的第一条实现链固定为：

```text
VIDIOC_REQBUFS
  -> VIDIOC_QUERYBUF
  -> mmap per buffer (MappedRegion)
  -> QBUF every buffer
  -> STREAMON
  -> poll / cancellation
  -> DQBUF
  -> bytesused + metadata validation
  -> QBUF
  -> STREAMOFF / cleanup
```

W3 必须重新审计 `MappedRegion` 与 V4L2 buffer lease 的关系，不能把 W2 的通用 mapping 测试直接当作 queue ownership 证明。

### 12.2 Handoff 状态

| 项目 | 当前决策 |
| --- | --- |
| Ready for implementation | 是，G0 决策完成后进入 TDD |
| Needs architecture review | 仅需确认 Open Questions 1-8；不需要大架构重构 |
| Needs product clarification | 否；W2-core 的用户/操作者和成功结果已明确 |
| 下一条工作流 | `tdd-workflow` -> `verification-loop` |

### 12.3 最小下一步

先只做 G0 和 `UniqueFd` 的 RED 测试。第一轮不添加 V4L2、GStreamer、MPP 或线程代码；当 `UniqueFd` 的 owner、move 和失败路径合同稳定后，再进入 `MappedRegion`。

> [!success] W2-core 的完成标准
> 你能在 5 分钟内画出 fd/mmap/V4L2 node 的所有权图，运行一次 `camcore probe --device ... --json`，解释每个输出字段来自哪一个 ioctl/sysfs 事实，并能用测试和重复实验证明失败时资源确实被释放。达到这个标准后，进入 W3 才是增加 streaming 行为，而不是重新补资源基础。
