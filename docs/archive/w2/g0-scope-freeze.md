# W2-core G0：Scope freeze

本文档主要记录旧 W2 启动时确定的探测输出字段、设备路径规则、退出码和错误清理约定。

状态：`achieved`（只冻结合同；尚未实现 W2）
冻结日期：2026-08-08
规范版本：`W2-G0-1`

## 1. 基线与工作区边界


| 项目           | 冻结值                                                 |
| ------------ | --------------------------------------------------- |
| 仓库           | `/home/luka/Documents/camcore`                      |
| 分支           | `feat/w2-core`                                      |
| W1 基线 commit | `c64c0d2d2f5d43d675a8b93f0b929a826e9a5d08`          |
| 基线状态         | 非 clean；分支创建前已经存在未提交改动                              |
| G0 允许修改      | 本 G0 文档和 `docs/archive/w2/W2-core.md` 的链接/状态文字                 |
| G0 禁止修改      | `src/`、`include/`、`tests/`、W1 evidence、W1 collector |


基线的 dirty 状态必须如实保留。当前已知的既有改动包括：

- `src/camera_probe.cpp`
- `src/main.cpp`
- `src/os_release.hpp`
- 未跟踪的 W1 复盘/学习文档，以及本来就存在的 `docs/archive/w2/W2-core.md`

这些改动不是 G0 的产物，不得回退、覆盖或伪装成 clean。后续 G1-G4 可以在同一分支实现新 W2 文件；若必须修改 `main.cpp`，只能做 `probe` 路由的最小增量，并用 Doctor CLI 回归证明 W1 合同未变。

## 2. W2-core 的一句话边界

W2-core 只交付：`UniqueFd`、通用 `MappedRegion`、只读 V4L2 `QUERYCAP` 和格式/尺寸/帧率枚举、稳定身份观察，以及 `camcore probe --device PATH --json` 的可复核报告。

W2-core 不交付：任何改变设备状态的 ioctl、真实 buffer queue、streaming、帧采集、长期采集、媒体 graph、编码、网络传输、背压或恢复。特别地，W2 **绝不调用 `STREAMON`，也不实现 W3 capture loop**。

允许的 V4L2 ioctl 只有：

`VIDIOC_QUERYCAP`、`VIDIOC_ENUM_FMT`、`VIDIOC_ENUM_FRAMESIZES`、`VIDIOC_ENUM_FRAMEINTERVALS`。

禁止的 ioctl/行为包括：

`VIDIOC_S_FMT`、`VIDIOC_REQBUFS`、`VIDIOC_QUERYBUF`、`VIDIOC_QBUF`、`VIDIOC_STREAMON`、`poll`、`VIDIOC_DQBUF`、`VIDIOC_STREAMOFF`，以及真实 V4L2 buffer `mmap`。W2 的 `MappedRegion` 只验证通用 owner 合同；W3 重新验证 buffer lease。

## 3. 冻结的 JSON schema v1

这是 `camcore probe --device PATH --json` 的规范输出。合法参数调用（包括运行时失败）都输出此形状；字段不会因错误种类而改变，无法取得的值使用 `null` 或空数组。

```json
{
  "schema_version": 1,
  "command": "probe",
  "probe_status": "verified",
  "reason": "probe_complete",
  "device": {
    "requested": "/dev/v4l/by-id/example",
    "resolved_node": "/dev/video1",
    "open_flags": ["O_RDWR", "O_NONBLOCK", "O_CLOEXEC"]
  },
  "querycap": {
    "driver": "uvcvideo",
    "card": "Example Camera",
    "bus_info": "usb-0000:01:00.0-1",
    "version": 1,
    "raw_capabilities": 0,
    "raw_device_caps": 0,
    "effective_capabilities": 0,
    "uses_device_caps": true,
    "capture_single": true,
    "capture_multi": false,
    "streaming": true
  },
  "identity": {
    "vid": "2bc5",
    "pid": "0501",
    "serial": null,
    "stable_path": "/dev/v4l/by-id/example",
    "model_status": "verified",
    "physical_status": "verified"
  },
  "formats": [],
  "target": {
    "pixel_format": "MJPG",
    "width": 1280,
    "height": 720,
    "interval": {"numerator": 1, "denominator": 30},
    "status": "present",
    "w3_compatibility": "compatible"
  },
  "errors": []
}
```

### 3.1 字段和类型


| 字段                        | 固定类型/枚举                                   | 规则                                                                                                  |
| ------------------------- | ----------------------------------------- | --------------------------------------------------------------------------------------------------- |
| `schema_version`          | integer `1`                               | 删除、改名、改类型或新增枚举值必须升版本                                                                                |
| `command`                 | string `"probe"`                          | W2 不复用 Doctor 的顶层 schema                                                                            |
| `probe_status`            | `verified` / `unknown`                    | 表示探测流程是否完整，不表示目标模式是否存在                                                                              |
| `reason`                  | non-empty string                          | 机器判断用稳定 code；完整报告为 `probe_complete`                                                                 |
| `device`                  | object                                    | `requested`、`resolved_node`、`open_flags` 固定存在；不可得值为 `null`/`[]`                                     |
| `querycap`                | object / `null`                           | 只有 QUERYCAP 成功后填充；capability 缺失仍是事实，不是 ioctl 失败；`uses_device_caps` 表示 effective 值是否来自 `device_caps` |
| `identity`                | object / `null`                           | 型号与物理身份状态分开，见第 5 节                                                                                  |
| `formats`                 | array                                     | 每项保留 FourCC 原值和四字符表示、description、尺寸/interval 原始 rational；discrete、stepwise、continuous 不得互相伪装        |
| `target.status`           | `present` / `missing` / `unknown`         | 只观察 `MJPG + 1280x720 + 1/30`，不执行 `S_FMT`                                                            |
| `target.w3_compatibility` | `compatible` / `incompatible` / `unknown` | 仅表示 W3 前置事实，绝不表示已 streaming                                                                         |
| `errors`                  | array of error objects                    | 真正的输入、syscall、枚举或身份观察失败；能力缺失不塞入 errors                                                              |


`formats` 的每个尺寸和 interval 必须带 `kind: discrete|stepwise|continuous`。`discrete` 填具体值；另两类填 `range`（min/max/step，仍为整数或 rational），不得用浮点近似。未知值用 `null`。

`formats` 的嵌套最小形状固定如下（`range` 只在非 discrete 时使用）：

```json
{
  "pixel_format": "MJPG",
  "fourcc_value": 1196444237,
  "description": "Motion-JPEG",
  "sizes": [
    {
      "kind": "discrete",
      "width": 1280,
      "height": 720,
      "range": null,
      "intervals": [
        {
          "kind": "discrete",
          "numerator": 1,
          "denominator": 30,
          "range": null
        }
      ]
    },
    {
      "kind": "stepwise",
      "width": null,
      "height": null,
      "range": {
        "min_width": 320,
        "max_width": 1920,
        "step_width": 16,
        "min_height": 240,
        "max_height": 1080,
        "step_height": 8
      },
      "intervals": []
    }
  ]
}
```

上例中的 `step_height` 必须是整数。连续 interval 的 `range` 使用 `min/max/step` 三个 rational 对象；每个 rational 都是 `{numerator: integer, denominator: positive integer}`。

Schema v1 允许向后兼容地增加字段；已有字段的删除、改名、类型变化或枚举变化必须创建 schema v2。消费者必须忽略未知附加字段。

## 4. stdout、stderr 和退出码


| exit | 名称                 | stdout                                                                                 | stderr      |
| ---- | ------------------ | -------------------------------------------------------------------------------------- | ----------- |
| `0`  | `REPORT_COMPLETE`  | 合法 schema v1 JSON；即使 target missing、型号 mismatch、物理身份 unknown/ambiguous 或 capability 缺失 | 空           |
| `1`  | 保留                 | 不使用                                                                                    | 不使用         |
| `2`  | `USAGE_ERROR`      | 空                                                                                      | 稳定 usage 文本 |
| `3`  | `PATH_REJECTED`    | 合法 schema v1 JSON，`probe_status=unknown`                                               | 空           |
| `4`  | `OPEN_FAILED`      | 合法 schema v1 JSON，`probe_status=unknown`                                               | 空           |
| `5`  | `PROBE_INCOMPLETE` | 合法 schema v1 JSON，`probe_status=unknown`                                               | 空           |
| `70` | `INTERNAL_ERROR`   | 空                                                                                      | 稳定内部错误文本    |


`1` 保留，避免未来消费者把未定义的一般失败误判为某个 W2 阶段。合法 `probe` 调用永远不把日志混入 stdout；运行时错误全部由 JSON 的 `reason/errors` 表达。exit `0` 只表示报告完成，不表示目标模式存在或已经采集。

## 5. path policy 与 identity confidence

### 5.1 path policy（冻结）

只接受以下绝对路径形式：

1. `/dev/video` 后接一个或多个十进制数字；
2. `/dev/v4l/by-id/` 后接一个不含 `/`、`.`、`..` 的单一组件；
3. `/dev/v4l/by-path/` 后接一个不含 `/`、`.`、`..` 的单一组件。

拒绝相对路径、其他根目录、额外嵌套、目录、普通文件、未知字符设备和无法解析的 symlink。`by-id`/`by-path` 必须 canonicalize 到 `/dev/videoN` 字符设备；直接 `/dev/videoN` 也必须 `fstat` 确认是字符设备。固定 open flags 是 `O_RDWR|O_NONBLOCK|O_CLOEXEC`，不隐式 fallback 到只读或其他路径。使用 `lstat`/`realpath`/`fstat` 做事实检查，不用 `access()` 代替 open，也不执行 shell。

路径被拒绝、不存在或不是字符设备时，返回 exit `3`；此时不创建 fd。

### 5.2 identity confidence（冻结）

身份拆成两个字段：

- `model_status`: `verified`（`uvcvideo` + 目标 VID/PID 匹配）、`mismatch`（事实明确不匹配）、`unknown`（字段缺失或无法读）。
- `physical_status`: `verified`（serial、唯一 by-id 或明确 topology/by-path 选择）、`ambiguous`（多个同型号候选且没有唯一选择）、`unknown`（没有足够证据但未观察到冲突）。

绝不按枚举顺序自动选择同型号设备。`ambiguous` 是合法、完整的观察结论，exit `0`，但 `w3_compatibility` 不得为 `compatible`；只有 HIL 证明稳定选择后才允许 W3 handoff。身份 mismatch 同样报告事实，不伪造 `verified`。

## 6. 错误对象与资源清理

每个 `errors[]` 元素固定为：

```json
{
  "code": "querycap_failed",
  "stage": "capability",
  "operation": "ioctl",
  "resource": "/dev/video1",
  "ioctl": "VIDIOC_QUERYCAP",
  "errno": 25,
  "message": "Inappropriate ioctl for device",
  "context": {"format_index": null, "size_index": null, "interval_index": null}
}
```

所有键始终存在；不适用时为 `null`。`code`、`stage`、`operation` 和 `ioctl` 是稳定机器字段；`message` 只供人读，不参与判断。syscall 失败后必须立即保存原始 `errno`，再构造 message。path policy 错误的 `errno` 为 `null`，能力明确缺失和 target missing 不进入 errors。

`UniqueFd`/`MappedRegion` 是 move-only、析构 `noexcept`、每个资源最多调用一次 cleanup。显式 `reset`/`release` 可返回或记录 `SystemError`；析构 cleanup 失败通过可注入的 `noexcept` diagnostic sink 进入当前 probe 的 errors，不能抛异常、不能无条件重试 `close`/`munmap`，也不能声称内核已成功释放。W2 不提供 `dup` 或 shared ownership。

只对 W2 的只读 `QUERYCAP/ENUM_*` 在 `EINTR` 时最多重试 3 次；不把该策略泛化到 W3 的状态改变 ioctl。

## 7. G0 决策记录（8 个 Open Questions 已关闭）


| 决策                    | 冻结值                                                                |
| --------------------- | ------------------------------------------------------------------ |
| D1 报告类型               | 新建 `V4l2ProbeReport`；W1 `ProbeResult`/Doctor schema 不改             |
| D2 允许路径               | 只限第 5.1 节三类；固定 `O_RDWR                                             |
| D3 同型号无 serial        | 记录 `physical_status=ambiguous`，不自动选第一个；exit 仍为 0，W3 不兼容            |
| D4 mapping 范围         | W2 只做通用/匿名 `MappedRegion` owner；V4L2 `QUERYBUF` mapping 留给 W3      |
| D5 cleanup 失败         | `noexcept` diagnostic sink；显式操作可返回错误；不重试 cleanup                   |
| D6 EINTR              | 只读 `QUERYCAP/ENUM_`* 最多重试 3 次                                      |
| D7 target 与 streaming | `target.status` 与 `w3_compatibility` 分离；W2 没有 `streaming_verified` |
| D8 30 fps             | 原始 rational 必须精确等于 `1/30`；stepwise 只能数学证明可达，禁止浮点误差窗口               |


## 8. Deferred 完整清单

延期不是取消。每项必须在触发条件发生前完成；触发条件未发生时，不得把它写成 W2 blocker。


| #   | deferred 项                                                             | 未来触发条件                          |
| --- | ---------------------------------------------------------------------- | ------------------------------- |
| 1   | benchmark schema、p50/p95/p99、bootstrap、正式 validator                    | 第一次正式性能声明或 A/B benchmark 开始前    |
| 2   | E1 collector 扩展                                                        | 现有命令无法保存下一项必需的可复核证据时            |
| 3   | `process_runner` 通用命令/allowlist 扩展                                     | 出现第二个真实固定命令消费者且当前接口不足时          |
| 4   | inventory/closing manifest 链与全文件/插件哈希审计                                | 外部发布或可复现审计开始前                   |
| 5   | 为历史小步骤补 RED/GREEN/full-ctest evidence                                  | 外部审计明确要求逐步 TDD 证据时              |
| 6   | 超出 W2 Gate 的覆盖率扩展                                                      | coverage 低于 80% 或新增行为暴露测试缺口时    |
| 7   | clang-format/clang-tidy 完整 CI 门禁                                       | 首次公开发布 Gate 前                   |
| 8   | 网络 offload/qdisc、磁盘吞吐和正式网络/存储基线                                        | record/RTSP/背压压测开始前             |
| 9   | MPP `verified`、fixture 统一和硬件 A/B                                       | 第一次 MPP 编码 benchmark 开始前        |
| 10  | RGA、DMA-BUF 和 zero-copy 证据                                             | 下阶段选择硬件转换或 zero-copy 目标时        |
| 11  | GStreamer graph、decode/encode、record、RTP/RTSP、fanout、watchdog、recovery | W3 稳定 frame source 交付后启动对应媒体能力时 |
| 12  | W3 capture loop、保存帧、30 分钟/FPS/sequence/lease Gate                      | W2 achieved 且 W3 正式开始时          |
| 13  | FramePool、FakeCaptureBackend、背压、线程 envelope、eventfd/cancel queue       | W3 并发或多消费者合同设计时                 |
| 14  | `camcore-vcam`、VB2、kernel module、driver fault injection                | 用户态失败注入不足或进入驱动阶段时               |
| 15  | 任意字符设备 path、`dup`/shared ownership、大型通用错误框架                            | 出现第二类消费者且当前最小合同经评审确认不足时         |
| 16  | JD 矩阵、算法题、无 AI 练习、求职材料                                                 | 按独立学习/求职计划的节点执行                 |
| 17  | 教程、agent snapshot、learn-log 的润色同步                                      | onboarding 或对外发布文档需要时           |


## 9. G0 通过检查（5 分钟 teach-back）

在开始 G1 前，学习者必须能不看代码回答：

1. W2 的主链是 RAII owner -> 只读 capability/format/identity probe -> JSON report；不做 streaming。
2. `STREAMON`、`REQBUFS`、`QUERYBUF`、`QBUF`、`DQBUF`、`STREAMOFF` 和真实 V4L2 buffer mapping 全属于 W3。
3. exit `0` 表示报告完成，不表示 target present；exit `2/3/4/5/70` 各自对应什么阶段。
4. `model_status` 与 `physical_status` 为什么分开；同型号无 serial 时为什么不能选第一个。
5. 一个错误对象如何保留 `code/stage/operation/resource/ioctl/errno/message/context`，以及为什么 `errno` 必须立即保存。
6. G0 通过需要 branch+commit+dirty 证据、五类合同已冻结、deferred 每项有 trigger，并确认没有调用 `STREAMON`。

答不出任一项，就回到本文件对应小节做一个最小实验或复述，不进入 G1。