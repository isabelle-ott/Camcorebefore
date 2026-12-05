# W1-resonable-short: W1 合理收敛版

本文档主要记录旧 W1 计划如何缩小验收范围，列出进入 W2 前必须完成的环境、摄像头和测试输入检查，以及延期事项。

> 目标：用最多一个有效工作日关闭进入 W2 前真正必要的风险，然后开始
> `UniqueFd`、`MappedRegion`、V4L2 `QUERYCAP` 和格式枚举。本文是收敛决策，
> 不是对原始 W1 完整 Gate 的完成声明。

## 1. 收敛结论

W1 不再继续扩展基础设施。现有 Doctor、probe、`process_runner`、E1 collector、
测试和历史 evidence 全部冻结；除非它们阻塞本页的必做项，否则不再重构、补抽象、
补覆盖率或补逐步骤证据。

完成本页的必做项后，状态记录为：

```text
W1-short: achieved
Original W1: not-achieved (scope rebaselined; remaining items deferred)
Next phase: W2
```

不能为了进入 W2，把原始 W1 的 E0-E2 直接改写成全部 `achieved`。被删减的条目
统一记入延期清单，在它们真正影响 benchmark、发布或求职声明时再完成。

## 2. 当前基线

截至 2026-08-04，以下内容已经具备，不再重复建设：

- C++17、CMake、Ninja、GoogleTest 和 CTest 工程骨架。
- `camcore doctor --json` 及 OS、kernel、CPU、camera、GStreamer、MPP 六类 probe。
- `verified`、`unsupported`、`unknown` 的诚实状态合同。
- 64 个 C++ 测试和 15 个 Python 测试通过。
- E1 collector、配置模板和 80% Python 行覆盖率。
- Debug warning gate、ASan/UBSan 构建入口及已有检出证据。

当前真正未关闭的 W1 风险只有：

1. 目标 Orange Pi 环境还没有一份最终、可读、脱敏的最小 manifest。
2. 目标摄像头身份、目标格式和外部 smoke 尚未形成一次最终 closeout 记录。
3. 同源 MJPEG/NV12 fixture、SHA-256 和最小 Frame contract 尚未冻结。
4. 尚无一份明确区分“已完成、延期、阻塞”的 W1-short closeout 结论。

## 3. 硬性时间盒

- 总时间上限：6-8 小时，最多一个有效工作日。
- 任一非关键问题连续排查 60 分钟仍无结论，记录 evidence 后延期。
- 不为满足旧检查表而新增通用框架、测试框架、schema 框架或日志框架。
- 时间盒结束后，只要第 8 节的 W2 入口条件成立，就进入 W2。

建议分配：

| 工作 | 上限 |
| --- | ---: |
| 目标板 manifest、Doctor 和设备身份 | 2 小时 |
| UVC、FFmpeg、GStreamer、MPP smoke | 2 小时 |
| MJPEG/NV12 fixture、哈希和合同 | 2-3 小时 |
| clean build、Sanitizer、closeout 记录 | 1 小时 |

## 4. 必须完成

### 4.1 E0-short：引用现有范围，不再新写范围文档

- [ ] 引用 `CamCore项目方案.md` 和四个月路线作为目标、非目标和 W1/W2 边界。
- [ ] 明确 W1 不实现 `QUERYCAP`、MMAP capture、正式 GStreamer graph、背压或恢复。
- [ ] 把所有未验证能力写为 `unknown` 或延期，禁止写成“已支持”。

本文件本身就是 E0-short 的收敛记录，不再创建 `scope-and-contracts.md`、新 ADR 或
另一份 W1 总结。

### 4.2 E1-short：只保存一份最小环境记录

在目标 Orange Pi 上保存一份最终 manifest。它至少包含：

- [ ] UTC 时间、Git commit 和 `git status --short`；dirty 状态只记录，不作为硬阻塞。
- [ ] OS、kernel release、architecture、板卡/CPU 型号。
- [ ] 编译器、CMake、FFmpeg 和 GStreamer 版本。
- [ ] 摄像头 VID/PID、`uvcvideo` driver、稳定身份依据和当前 `/dev/videoN` 映射。
- [ ] 目标输入模式：MJPEG 1280x720@30。
- [ ] GStreamer 必需 element 是否存在。
- [ ] MPP 状态、reason 和 `recheck_after`。
- [ ] 主网络接口/link 状态、存储 filesystem 和可用空间。
- [ ] 本轮 fixture ID 和 SHA-256。

公开 manifest 不得包含原始 serial、MAC、IP、hostname、用户名或私人绝对路径；必要
身份使用脱敏值或 salted hash。

现有 `tools/collect_w1_e1.py` 如果能在 30 分钟内完成配置和运行，就直接使用一次。
如果它被非关键的 plugin hash、双阶段 parent manifest、qdisc/offload 或完整命令集
阻塞，不再修改 collector；改为保存上述最小 manifest，并把完整 collector Gate 标为
`deferred`。

不再要求：

- inventory/closing 两次 run 及 parent lineage。
- 对每个 plugin、系统二进制和配置文件做完整哈希。
- 完整网络 offload、qdisc 和存储性能基线。
- source tree 必须完全 clean；但必须记录 commit、dirty 文件和必要 patch。

### 4.3 Doctor：必须真实运行，但不要求全部 verified

- [ ] 在目标 Orange Pi 运行 `camcore doctor --json`。
- [ ] 输出是合法 JSON，包含六个 probe，且没有 `not_implemented`。
- [ ] 每个 `unknown` 都有稳定 reason；MPP `unknown + reason + recheck_after` 可以通过。
- [ ] 保存精确命令、退出码和原始 JSON。

Doctor 的某个 probe 为 `unknown` 不自动阻塞 W2。摄像头 probe 若为 `unknown`，必须由
`udevadm`、sysfs 和 `v4l2-ctl` 的外部 evidence 确认目标设备；该 Doctor 差异记录为
W2 backlog，不在 W1 继续扩展 probe 框架。

### 4.4 外部 smoke：全部尝试，只有 UVC 是 W2 硬阻塞

每条命令保存 argv、退出码、stdout 和 stderr，不再为它们另写自动化 runner。

| Smoke | W1-short 要求 | 是否阻塞 W2 |
| --- | --- | --- |
| `v4l2-ctl` 格式枚举 | 必须成功确认 MJPEG 1280x720@30 | 是 |
| UVC MMAP 采集到 `/dev/null` | 必须成功完成短时采集 | 是 |
| FFmpeg MJPEG copy 5 秒 | 必须尝试并保存结果 | 否，失败进入媒体 backlog |
| GStreamer capture 5 秒 | 必须尝试并保存结果 | 否，失败进入媒体 backlog |
| GStreamer software H.264 5 秒 | 必须尝试并保存结果 | 否，失败进入媒体 backlog |
| MPP 设备/库/sample inventory | 必须尝试并形成诚实状态 | 否，允许 `unknown` |

只有以下情况阻止进入 W2：目标摄像头身份不能确认、目标格式不存在、权限导致设备无法
打开，或 UVC 短时采集失败。FFmpeg、GStreamer encoder 和 MPP 的问题不会阻止 W2
资源层及 V4L2 probe 开发。

### 4.5 E2-short：固定一套同源输入，不开发 validator

沿用原 W1 的 5 秒、150 帧、1280x720@30 合同，只维护一套 canonical fixture：

```text
artifacts/w1/fixtures/source_1280x720_30fps.mjpeg
artifacts/w1/fixtures/decoded_1280x720_30fps.nv12
```

- [ ] MJPEG 由固定命令生成，NV12 从该 MJPEG 解码，二者同源。
- [ ] 保存 FFmpeg 完整版本和完整生成命令。
- [ ] MJPEG 能完整 decode，并确认恰好 150 帧。
- [ ] NV12 明确为 8-bit 4:2:0、Y + interleaved UV、紧密排列。
- [ ] `stride_y = stride_uv = 1280`，单帧 `1,382,400` 字节。
- [ ] 150 帧 NV12 总大小为 `207,360,000` 字节。
- [ ] 保存两份文件的 SHA-256、大小、帧数和 artifact 位置。
- [ ] 重放节奏使用 monotonic clock；manifest UTC 只用于关联 run。

验证只需要 FFmpeg decode、frame count、`stat` 和 `sha256sum`。W1-short 不实现新的
validator 程序，也不要求把约 207 MB NV12 文件提交进普通 Git。生成命令、版本、
manifest 和 hash 必须提交；大文件保留在忽略的 `artifacts/`，公开发布前再决定 artifact
storage 或 Git LFS。

当前 `src/mpp_probe.cpp` 使用硬编码的 `nv12_640x480.yuv`，与本节 canonical
1280x720 fixture 不是同一合同。不要为了 W1-short 再维护第二套 fixture，也不要为了
把 MPP 变成 `verified` 修改 runner；在 W2 的 MPP 复测前单独统一该合同。

### 4.6 最终工程 Gate

- [ ] 从一个新的 build 目录完成 configure、build 和全部 CTest。
- [ ] Debug 构建零 warning。
- [ ] 当前 ASan/UBSan 构建和测试全绿。
- [ ] Python collector 测试保持全绿；不再新增覆盖率测试。
- [ ] `git diff --check` 通过。
- [ ] 保存一份 W1-short closeout 记录。

不要求重新制造或补齐历史 RED。已有测试全绿即可；历史 evidence 不复制到新目录。

## 5. 最小输出布局

只新增一次最终 closeout evidence，避免继续生成大量微步骤目录：

```text
evidence/w1/closeout/<UTC>_<short-commit>/
  manifest.json
  doctor.json
  uvc-smoke.txt
  ffmpeg-smoke.txt
  gstreamer-smoke.txt
  mpp-smoke.txt
  fixture.sha256
  build-test.txt
  sanitizer.txt
  gate.md

artifacts/w1/fixtures/
  source_1280x720_30fps.mjpeg
  decoded_1280x720_30fps.nv12
```

`gate.md` 只回答：运行环境、成功项、失败项、延期项、限制、W2 是否可以开始。不要
再次转录完整命令输出。

## 6. 明确延期，不阻塞 W2

以下内容从 W1-short 移除：

- benchmark schema、p50/p95/p99、bootstrap 和正式 benchmark validator。
- 为 E1 collector 增加能力、抽象或更多命令。
- 为 `process_runner` 增加通用命令、更多 allowlist 或新的进程管理特性。
- inventory/closing parent manifest 链和全文件哈希审计。
- 每个小 TDD 循环独立提交 RED/GREEN/full-ctest 日志。
- 新增测试数量或把当前覆盖率继续推高。
- clang-format/clang-tidy 的完整 CI 门禁；在首个公开发布 Gate 前补齐。
- 网络 offload/qdisc、磁盘吞吐和正式性能基线；在 record/RTSP 或背压测试前完成。
- MPP `verified`、RGA、DMA-BUF 或硬件 A/B；MPP 可保持带期限的 `unknown`。
- JD 矩阵、算法题和无 AI 练习；这些继续作为并行学习/求职任务，但不再阻塞 W2。
- 教程、agent snapshot 和 learn log 的进一步润色或互相同步。

延期不等于取消。每项只在下一个实际消费者出现前完成，例如 benchmark schema 在首次
正式 benchmark 前完成，网络/存储基线在 record/RTSP 压测前完成。

## 7. 止损规则

1. 不修改已经通过测试的 W1 模块，除非它阻止本页必做项。
2. 不因文档或历史 evidence 不完整而回补过去的执行过程。
3. 不把工具本身的完备性当作环境、设备或输入已经验证。
4. 不为让 Gate 变绿而把 `unknown` 改成 `unsupported` 或 `verified`。
5. 非 UVC 问题到达时间上限后，保存失败证据并进入 W2。
6. UVC 身份、格式、权限或短时采集失败时暂停 W2，先修复这一条真实前置。

## 8. W2 入口条件

以下六项同时成立，就停止 W1 工作并进入 W2：

- [ ] 目标板可从当前 commit 完成干净构建和测试。
- [ ] Doctor 在目标板输出合法、诚实的六项 JSON。
- [ ] Astra Pro 的稳定身份、`uvcvideo` 绑定和当前 video node 已确认。
- [ ] MJPEG 1280x720@30 枚举及短时 UVC MMAP smoke 成功。
- [ ] canonical MJPEG/NV12 fixture、最小 Frame contract 和 SHA-256 已冻结。
- [ ] closeout 明确列出 FFmpeg、GStreamer、MPP 和原完整 W1 的所有延期项。

进入 W2 后的固定顺序：

```text
UniqueFd
  -> MappedRegion
  -> QUERYCAP
  -> format / frame-size / frame-rate enumeration
  -> stable device identity
  -> camcore probe --device ... --json
```

## 9. Closeout 模板

```text
W1-short status: achieved | blocked
Original W1 status: not-achieved; scope rebaselined and deferred items listed below
Commit / dirty state:
Target environment manifest:
Doctor result:
Camera identity and target mode:
UVC smoke:
FFmpeg smoke:
GStreamer smoke:
MPP status / reason / recheck_after:
MJPEG fixture SHA-256:
NV12 fixture SHA-256:
Build / CTest / Sanitizer:
Blocking issue, if any:
Deferred items:
W2 start decision: yes | no
```
