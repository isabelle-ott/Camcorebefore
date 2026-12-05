
# Day 2 Bug / Problem / Solution Log

本文档主要记录第二天实现录像链路时遇到的构建、帧归还和编码收尾问题，按故障列出原因、处理方法和复验结果。

> 记录 Day 2 实施期间实际遇到的问题、证据、原因、处理和复验结果。未复验的内容不标记为已解决。

## 开始记录

- 日期：2026-09-13
- 范围：[Day 2 执行清单](day2-checklist.md)，目标链路为 `V4L2 MMAP → 帧池 → 有界队列 → GStreamer appsrc → H.264 文件`。
- 工作区原则：保留已有用户/代理修改，不回退或删除既有文件。

## 问题 1：帧池测试链接阶段找不到实现

- 现象：执行 `cmake --build build-ninja --target camcore_unit_test -j2` 失败，链接器报告 `FramePool`/`FrameLease` 多个 `undefined reference`。
- 证据：测试源已经加入 `tests/CMakeLists.txt`，但根 `CMakeLists.txt` 的 `camcore` 静态库源列表尚未包含 `src/frame_pool.cpp`。
- 原因：测试目标能编译头文件和测试代码，却没有把帧池实现编入被测库。
- 处理：下一步仅将 `src/frame_pool.cpp` 接入 `camcore` 的源文件列表，并重新运行同一目标；不改动帧池行为实现。
- 状态：已解决；接入后帧池目标测试通过，后续全量回归包含该实现。

## 问题 2：主机 GStreamer 开发依赖不在系统 `pkg-config` 路径

- 现象：运行时 `gst-inspect-1.0` 能看到 `appsrc`、`x264enc`、`openh264enc` 等插件，但 `pkg-config --modversion gstreamer-1.0 gstreamer-app-1.0` 失败；系统头文件目录也缺少 GStreamer 开发头文件。
- 原因：运行库/插件已安装，开发包（头文件和 `.pc` 文件）未安装到系统路径；运行时插件存在不能证明 C++ 可编译。
- 处理：已在仓库外的 `/tmp/camcore-gst-prefix` 解压只读验证所需 `.deb`，后续 CMake/编译通过显式 `PKG_CONFIG_PATH` 使用；不把临时包或路径写入仓库。系统 `sudo apt-get install` 因本机认证策略失败，未修改系统。
- 状态：部分处理，目标板原生开发依赖仍待单独确认。

## 问题 3：队列满场景测试错误地忽略了 pop 返回值的 owner

- 现象：`BoundedFrameQueueTest.FullQueueRejectsPushAndLeavesLeaseWithCaller` 第一次运行为 5/6 通过；断言 `pool.in_use_count() == 0` 失败，实际为 1。
- 原因：`try_pop()` 已把队列中的 lease 移交给返回对象 `popped.lease`。在测试作用域结束前它仍是有效 owner，因此池中仍有一个槽位被占用。
- 处理：先断言返回对象有 lease、确认此时 in-use 为 1，再显式 `release()`，最后断言恢复为 0。没有修改队列的所有权实现。
- 状态：已解决；队列目标测试和全量回归均通过。

## 问题 4：生产者测试的 Fake poll 事件索引与配置不一致

- 现象：在设计池耗尽/队列已满测试时，生产者需要先处理一帧，再收到停止事件；Fake 的 `poll_revents` 是按数组下标返回的，若只设置一个统一事件，会让第二次等待再次看成“相机就绪”，无法稳定退出。
- 原因：真实 `poll` 同时返回相机 fd 和停止 `eventfd`（注释：通过文件描述符发送停止通知）的独立事件；测试桩必须按 fd 下标分别提供事件，不能用单一 `poll_revents` 模拟两次不同状态。
- 处理：为相关用例使用 `poll_outcomes`，第一次只置相机 `POLLIN`，第二次只置停止 fd `POLLIN`，从而验证“帧先归还驱动、再统计丢帧、停止后关闭队列”的真实路径。
- 状态：已解决；`CaptureProducerTest.*` 5/5 通过。

## 问题 5：GStreamer 运行插件存在但开发编译环境缺失

- 现象：`gst-inspect-1.0` 可发现 `appsrc`、`x264enc`、`openh264enc` 等运行时元素，但系统没有 `/usr/include/gstreamer-1.0/gst/gst.h`，默认 `pkg-config` 也找不到 `gstreamer-1.0`/`gstreamer-app-1.0`。
- 原因：运行时库与开发包是两层依赖；媒体 writer 编译需要头文件和链接元数据，插件可执行不等于 C++ API 可用。
- 处理：不修改系统安装；把已下载的开发包解压到仓库外 `/tmp/camcore-gst-prefix`，用 `PKG_CONFIG_PATH` 加 `PKG_CONFIG_SYSROOT_DIR` 做本机验证。项目 CMake 将在缺包时配置阶段报错，并提示安装开发包。
- 状态：已解决（主机范围）；临时前缀构建通过，目标板原生开发包仍待确认。

## 问题 6：临时 GStreamer 开发前缀的传递依赖不完整

- 现象：用 `PKG_CONFIG_SYSROOT_DIR=/tmp/camcore-gst-prefix` 查询 `gstreamer-video-1.0` 或 `gstreamer-rtsp-server-1.0` 时，`pkg-config` 报缺少 `orc-0.4.pc`；该临时前缀也没有 GLib 头文件。
- 原因：只解压了 GStreamer 开发包，没有把所有 GLib/ORC 开发依赖一起放入临时 sysroot。
- 处理：Day 2 writer 先只依赖 `gstreamer-1.0` 与 `gstreamer-app-1.0` 的 Core/App API，不引入 `gst-video` 或 RTSP Server 头文件；编译时复用系统已有 GLib 头文件/库，并显式补 GStreamer 头文件目录。RTSP Server 依赖留到 Day 3 单独关闭生死门。
- 状态：已缩小 Day 2 编译依赖面；完整 RTSP 开发依赖仍待 Day 3 验证。

## 问题 7：CMake imported pkg-config target 保留了不存在的系统头文件路径

- 现象：配置 `build-ninja` 时虽然找到 GStreamer 1.20.3/App 1.20.1，但生成失败：`PkgConfig::GSTREAMER` 的 `INTERFACE_INCLUDE_DIRECTORIES` 包含不存在的 `/usr/include/gstreamer-1.0`。
- 原因：临时解压的 `.pc` 文件仍以 `/usr` 为安装前缀；不使用完整 sysroot 时，pkg-config 返回系统路径，而 GStreamer 头文件实际在 `/tmp/camcore-gst-prefix/usr/include/gstreamer-1.0`。
- 处理：不再直接使用不可修正的 imported target；用普通 `pkg_check_modules` 获取版本/库信息，在设置了 `CAMCORE_GSTREAMER_ROOT` 时只替换 GStreamer 自身的 include/lib 路径，系统 GLib 继续使用原生开发路径。
- 状态：已解决；自定义 `camcore_gstreamer` interface target 替换失效的 imported include 路径，配置与链接通过。

## 问题 8：临时开发包中的链接器名称是断链

- 现象：CMake 已生成 `-L/tmp/camcore-gst-prefix/usr/lib/x86_64-linux-gnu`，但链接仍报找不到 `-lgstapp-1.0`、`-lgstbase-1.0`、`-lgstreamer-1.0`。
- 原因：开发包只提供 `libgst*.so → libgst*.so.0` 链接；版本化运行库由另一个运行包提供。开发包被单独解压到 `/tmp` 后，`.so.0` 不在同目录，因此无版本链接失效。
- 处理：仅在 `/tmp` 临时前缀中补三个指向系统现有 `.so.0` 运行库的符号链接，使开发链接名可解析；不修改仓库或系统库。
- 状态：已解决（主机临时环境）；补链后普通构建、媒体 smoke 和回归通过，临时链接仅存在于 `/tmp`。

## 媒体消费者 TDD 证据

- RED：加入 writer 合同和“缺编码器清理/3 帧生成 MP4”测试后，测试代码及 GStreamer 头文件均编译成功，最终只因 `write_h264_mp4(...)` 未实现而链接失败。这是目标行为缺失导致的有效 RED。
- GREEN：已加入程序化 GStreamer pipeline；正常、缺编码器、非法选项、容量边界和提前停止共 5 个 writer 测试通过。

## 问题 9：`SystemError` 的 const 字段使 `optional` 不能赋值

- 现象：首次编译 writer 实现时，`cleanup_error = ...` 报 `std::optional<SystemError>::operator=` 被删除。
- 原因：项目的 `SystemError` 字段全部为 `const`，因此该类型不可赋值构造；`std::optional<SystemError>` 也不能通过赋值替换已有值。
- 处理：用 `optional.emplace(...)` 在空 optional 中直接构造，或从已有 optional 取值后再 `emplace`，不改变项目既有不可变错误对象合同。
- 状态：已解决；改用 `optional.emplace(...)` 后 writer、普通 CTest 和 ASan/UBSan 均通过。

## 问题 10：`--frames` 不能以生产者入队数代替 appsrc 成功数

- 风险：若生产者按“入队 N 帧”停止，消费者可能因队列背压/丢帧或媒体错误实际只成功 push 更少帧，违反清单对 `--frames` 的定义。
- 处理：在 `H264WriterOptions` 增加 `target_frames`；每次 `GST_FLOW_OK` 后递增 `pushed`，达到目标立即请求停止、关闭并排空队列，再发送 EOS。CLI 的生产者改为运行到停止信号，不再以入队数作为用户目标。
- 状态：已解决；writer 3 帧测试、提前停止测试和 CLI 结构化错误测试通过。

## 问题 11：writer 早期校验失败可能让生产线程继续等待

- 现象/风险：输出路径或 writer 参数在创建 GStreamer pipeline 前就无效时，writer 原先只关闭队列；并发生产者若正在 `poll`（等待 I/O 事件），没有收到停止通知，可能继续采集甚至无法及时退出。
- 原因：早期返回路径遗漏了与 pipeline 构建失败路径相同的停止回调。
- 处理：参数校验和临时文件冲突现在也先调用 `request_stop`，再关闭/排空队列；CLI 会把该回调绑定到共享 `eventfd`。
- 状态：已解决；writer 单测和完整 CTest 验证早期失败会排空队列并触发停止回调。

## 问题 12：严格 `-Werror` 暴露未使用的编排辅助函数

- 现象：首次编译 `h264_record_command.cpp` 失败，`first_error(...)` 被 `-Werror=unused-function` 拒绝。
- 原因：实现过程中改用显式首错合并逻辑后，旧辅助函数仍留在匿名命名空间。
- 处理：删除未使用函数，保留现有首错优先顺序；没有降低警告级别。
- 状态：已解决；严格 `-Werror` 构建通过。

## 问题 13：独立 ASan/UBSan 构建的 FetchContent 下载受 DNS 阻塞

- 现象：`cmake -S . -B build-asan-day2 ...` 在下载 nlohmann/json 时重试后失败，报 `Could not resolve host: github.com`，构建未开始。
- 原因：新构建目录没有本地 FetchContent 缓存；当前执行环境网络/DNS 不可用。
- 处理：复用已通过普通构建验证的本地源目录 `build-ninja/_deps/nlohmann_json-src` 和 `build-ninja/_deps/googletest-src`，通过 `FETCHCONTENT_SOURCE_DIR_*` 显式指定，不下载网络资源。
- 状态：已解决；复用本地依赖源后 ASan/UBSan 构建与测试通过。

## 问题 14：ASan 的 LeakSanitizer 在 CMake 测试发现阶段受 ptrace 限制

- 现象：复用本地依赖后编译到链接阶段，`gtest_discover_tests()` 启动 ASan 测试二进制时失败：`LeakSanitizer has encountered a fatal error ... does not work under ptrace`。
- 原因：当前沙箱对 LeakSanitizer 的 ptrace 机制有限制；不是 AddressSanitizer/UndefinedBehaviorSanitizer 的代码诊断。
- 处理：按 Day 1 既有验证约定，用 `ASAN_OPTIONS=detect_leaks=0` 完成构建和 CTest；ASan/UBSan 仍启用，LSan 限制单独标注。
- 状态：已解决（环境限制保留）；`ASAN_OPTIONS=detect_leaks=0` 下 ASan/UBSan 全量通过，LSan 仍受 ptrace 限制。

## 问题 15：覆盖率构建残留 `.gcda` 导致 CLI 测试误失败

- 现象：覆盖率构建重新链接后直接运行 CTest，`DoctorCliTest.ValidJsonUsesStdoutAndReturnsZero` 因 stderr 出现 `libgcov profiling error ... overwriting an existing profile data with a different timestamp` 失败；其余测试通过。
- 原因：同一独立覆盖率目录保留了旧源时间戳对应的 `.gcda`，新增/重编译对象与旧 profile 不匹配；不是产品 CLI 的 stderr 输出。
- 处理：清理 `build-coverage-day2` 的构建产物后重建，并在测试前删除该目录下旧 `.gcda`；随后 CTest 229/229 通过。生成覆盖率前先清空 profile，避免把工具警告混入业务断言。
- 状态：已解决；规则和命令已写入本次证据说明。

## 问题 16：部分停止的 MP4 被误判为错误并删除

- 现象/风险：消费者在收到停止后可以用已推送帧发送 EOS 并生成可解码的部分 MP4；旧编排逻辑只把 `pushed == requested_frames` 视为成功，否则在 writer 已完成时按错误删除输出。
- 原因：状态判断只覆盖“达到目标帧”路径，没有覆盖“用户停止且 writer 正常收尾”的路径。
- 处理：当 writer 已完成、生产者状态为 `Stopped` 且 push 数小于目标时，报告 `status=stopped`、退出码 7，保留已封装文件；新增 `FinalizesPartialQueueWhenProducerStopsEarly` 测试验证 lease 归还和非空输出。
- 状态：已解决；writer 目标测试、普通/ASan CTest 均通过。

## 问题 17：消费者空等时无法及时看到异步 GStreamer 错误

- 现象/风险：writer 原先阻塞在队列 `wait_pop()`；如果 pipeline 已在 bus 上发出 ERROR，而摄像头又暂时没有新帧且生产者没有关闭队列，消费者可能永久睡眠，无法反向停止生产者。
- 原因：GStreamer bus 只在成功 push 一帧后检查，队列等待没有超时。
- 处理：给有界队列增加 `wait_pop_for()`；writer 每 100 ms 从空等待返回并检查 bus ERROR。增加定时等待返回 Empty 的队列测试。
- 状态：已解决；最终普通 CTest 237/237 通过。

## 问题 18：资源分配异常可能绕过 CLI 的结构化 JSON

- 现象/风险：capture 初始化、固定帧池和队列会分配内存；`std::bad_alloc` 或其他标准异常原先可能直接越过 `record_h264_report`，让进程没有 JSON 就终止。
- 原因：仅工作线程内部有异常边界，命令最外层没有统一异常转换。
- 处理：拆出内部实现，在公开 `record_h264_report` 边界捕获标准/未知异常，转换为 `record_unhandled_exception` JSON 和稳定错误退出码；栈展开仍先释放已构造的 RAII 资源。
- 状态：已解决（命令边界）；极端 OOM 连错误 JSON 本身都无法分配是标准库进程无法完全保证的最终边界。

## 问题 19：输出文件的“检查后 rename”存在并发覆盖窗口

- 现象/风险：初始 `exists()` 检查以后，另一个进程可能创建同名输出；POSIX `rename` 会覆盖该文件，违背“不覆盖用户文件”的合同。临时路径也曾是检查后再创建。
- 原因：两处都是 TOCTOU（检查时与使用时之间状态变化）模式。
- 处理：临时文件用 `open(O_CREAT|O_EXCL, 0600)` 独占保留；最终提交改用 Linux `renameat2(RENAME_NOREPLACE)` 的原子“不覆盖”语义。若目标已并发出现，提交失败并清理临时文件。
- 状态：已解决；3 帧 MP4 smoke 和完整 CTest 通过。

## 问题 20：pipeline 第一次切 NULL 失败后会被误记为已停止

- 现象/风险：`Pipeline::shutdown()` 原先在调用 `gst_element_set_state(NULL)` 前先设置 stopped 标志；若切换失败，后续清理调用反而直接返回成功，可能吞掉 cleanup failure。
- 原因：把“已尝试”和“已成功”混成同一个布尔状态。
- 处理：只在状态切换不返回 FAILURE 时设置 `shutdown_succeeded_`，失败时允许后续清理重试并保留错误。
- 状态：已解决；严格构建与最终普通 CTest 通过。

## 问题 21：非法帧被归还但统计不可观测

- 现象：生产者计算了 corrupt/empty/oversize 的局部 code 后直接丢弃，JSON 中无法区分正常背压丢帧和驱动给出的非法帧。
- 原因：该局部变量没有进入错误或统计合同，最终成为 `(void)code` 死逻辑。
- 处理：增加 `dropped_invalid` 计数和 JSON 字段；添加零长度帧“QBUF 后计数、随后停止”的单测。
- 状态：已解决；最终普通 CTest 237/237 通过。

## 问题 22：`appsrc block=true` 的 push 没有原生超时

- 现象/风险：为限制 appsrc 内部积压启用了 `block=true`；如果 encoder/filesink 永久停滞，`gst_app_src_push_buffer` 本身可能一直阻塞。此时 SIGINT 能唤醒 producer，但 writer 和 main 的 join 仍可能无法及时完成。
- 原因：GStreamer 1.20 的同步 `gst_app_src_push_buffer` 没有 timeout 参数；单纯轮询 bus 不能中断一个已经进入的阻塞调用。
- 处理：将 appsrc 改为 `block=false`，但没有放弃有界背压：writer 在每次 push 前检查 `current-level-buffers/bytes`，只有低于 3 帧且加入本帧后不超过 16 MiB 才 push；每 10 ms 检查 bus 和 `queue.close()`，最多等待 5 秒，超时返回 `gstreamer_push_timeout` 并反向停止采集。若生产者先关闭队列，则立即释放当前 lease、保留已推送帧并走 EOS；超过单帧字节上限直接结构化失败并归还 lease。
- 状态：实现层已解决同步 push 无限阻塞和停止后的无谓等待；新增“单帧超过 appsrc 上限”测试，writer 5/5 通过。容量超时和目标板真实下游停滞的故障注入仍待验收，不能仅凭实现宣称硬件停止场景已经通过。

## 问题 23：并发错误的“首个”语义不是真实时序

- 现象/风险：CLI 当前按固定优先级合并 producer thread、writer thread、producer result、writer result；这会稳定给出一个主错误，但不能证明它是墙钟时间上最先发生的错误。
- 原因：两个线程没有共享带序号/时间戳的 first-error slot。
- 处理：将清单表述改为“固定优先级主错误”，不再误称真实首错；清理错误仍单独保留。
- 状态：已如实记录，后续若诊断需要真实时序，再用互斥 first-error slot 在错误发生点登记。

## 问题 24：非阻塞 DQBUF 的瞬时 `EAGAIN` 被误判为致命错误

- 现象：设备 fd 以 `O_NONBLOCK` 打开；`poll` 表示可读后，`VIDIOC_DQBUF`（注释：取出已采集缓冲区）仍允许因瞬时竞争/过期就绪返回 `EAGAIN`。旧生产者会立即 shutdown session。
- RED：新增 `RetriesTransientEagainFromNonblockingDqbuf`，第一次实际运行时 producer 只 poll 一次、`dequeued/enqueued=0`、状态为 Error，目标用例失败。
- 原因：把“本次没有可取缓冲区”与永久 ioctl 故障使用了同一路径。
- 处理：仅对 `EAGAIN`/`EWOULDBLOCK`/`EINTR` 回到 poll；此时 DQBUF 没有转移任何 buffer owner，因此不执行 QBUF 或资源清理。其他错误仍按致命路径停止。
- GREEN：同一目标用例重跑通过，观察到 poll 两次、只成功 dequeued/enqueued 一帧并最终归还 lease。
- 状态：已解决；最终集中回归为普通与 ASan/UBSan 各 237/237。

## 问题 25：目标板网络可达但 SSH 认证失败

- 现象：`ping -c 1 -W 1 10.42.0.2` 退出 0，往返约 0.351 ms；随后 `ssh -o BatchMode=yes -o ConnectTimeout=5 ubuntu@10.42.0.2 ...` 返回 `Permission denied (publickey,password)`。
- 原因：本会话没有可用的目标板 SSH key，BatchMode 不能交互输入密码。
- 处理：没有猜测密码、安装软件或绕过认证；保留主机验证并把目标板 `record-h264`、编码器和 SIGINT HIL 维持为待验收。
- 状态：外部阻塞；用户提供可用认证或在板端执行证据命令后可继续。

## 问题 26：停止通知写失败时生产者可能仍在等待

- 现象/风险：writer 关闭队列后用 `eventfd` 通知 producer；旧 callback 丢弃 `request_stop()` 错误，而 producer 只观察 stop fd。若 write 失败且相机静默，线程 join 可能卡住。
- RED：新增 `ClosedConsumerQueueStopsBeforePollingCamera` 后首次运行停在该用例，测试进程被外层 30 秒工具期限终止，证明 producer 已对关闭队列无响应。
- 处理：producer 每次进入 poll 前检查 `queue.closed()`，将其作为第二取消源；MediaStopRequest 改为返回 `optional<SystemError>`，writer 保留 eventfd 写失败为 cleanup error。
- GREEN：同一目标用例立即通过，`poll_calls=0`；即便 queue 在 poll 期间关闭，现有 1000 ms poll timeout 后也会再次观察，形成有界退出。
- 状态：已解决；目标板停止 HIL 仍需补。

## 问题 27：历史 hard-link 提交后删除临时名失败会留下“错误但正式文件存在”

- 现象/风险：历史方案中原子 hard-link 成功后若临时名 unlink 失败，writer 会报告 Error，但正式输出已经可见；CLI 又只在 writer Completed 时按成功处理，状态与文件不一致。
- 原因：最终发布被拆成“link 成功”和“unlink 临时名”两个可能独立失败的步骤。
- 处理：实现已改为 Linux 单次 `renameat2(RENAME_NOREPLACE)`；既原子拒绝覆盖，又不会产生中间双文件名。缺少该 Linux syscall 时明确报告不支持，不降级为会覆盖的 rename。
- 状态：已解决；最终媒体 smoke 与普通/ASan/UBSan 回归均通过。

## 问题 28：QBUF 被信号中断会误报 owner 不确定

- RED：新增 `QueueBufferRetriesInterruptedIoctl`，第一次运行只调用一次 ioctl 并返回错误，3 个断言失败。
- 原因：`VIDIOC_QBUF`（注释：把缓冲区放回驱动队列）没有处理 `EINTR`；SIGINT 恰好发生在该窗口会把可重试中断当作永久失败。
- 处理：最多重试 3 次 `EINTR`，其他 errno 立即返回；重试仍使用同一 buffer index/type/memory，不改变 owner。
- GREEN：同一测试观察第一次 `EINTR`、第二次成功，ioctl 2 次、成功 QBUF 1 次且不 close 借用 fd。
- 状态：已解决；最终集中回归为普通与 ASan/UBSan 各 237/237。

## 问题 29：采集失败后的路径删除可能误删并发替换的文件

- 现象/风险：writer 已经用 `renameat2(RENAME_NOREPLACE)` 发布一个可解码的部分 MP4 后，编排层若因生产者错误进入 `status=error`，旧代码会按输出路径无条件 `remove`。发布与删除之间若有其他进程替换同名路径，清理动作可能删除不属于本次录制的文件。
- 原因：只保存路径，没有保存发布对象的不可变身份；路径删除本身不是“仍是我发布的 inode”的原子证明。
- 处理：移除编排层的无条件路径删除。已发布的 MP4 保留为证据，JSON 用 `status=error` 和主错误表示采集未完成；发布前的失败仍由 writer 删除同目录临时文件，目标路径不会被覆盖或主动清除。
- 状态：已解决；普通/ASan/UBSan 237/237 及 writer 5/5 聚焦测试通过。保留部分文件是有意的安全策略。

## 问题 30：无停止 fd 的通用采集等待把 poll EINTR 当成致命错误

- 现象/风险：`run_capture_producer()` 允许调用方不提供停止 fd；该分支调用普通 `wait_v4l2_capture()`。若信号在 `poll()`（等待 I/O 事件）期间到达，瞬时 `EINTR` 会被误报成 `capture_wait_failed`，即使设备和资源仍然有效。
- 原因：带停止 fd 的 `poll` 封装已有 EINTR 重试，单 fd 封装遗漏了同样的系统调用语义。
- RED：新增 `WaitRetriesInterruptedPoll`，Fake 首次返回 `-1/EINTR`、随后返回 `POLLIN`；修复前会立即返回 Error，目标 Ready 断言失败。
- 处理：普通等待封装现在清零 `revents` 并在 `EINTR` 时重新调用 `poll()`，保持与 stop-aware 路径一致；不会在没有成功就绪前取帧或释放资源。
- GREEN：同一用例通过，观察到 poll 2 次、最终 Ready；普通/ASan/UBSan 全量回归随后通过。

## Day 2 集中回归结果

- 普通构建（最终源码）：`ctest --test-dir build-ninja --output-on-failure`，237/237 通过。
- ASan/UBSan（最终源码）：`ASAN_OPTIONS=detect_leaks=0 ctest --test-dir build-asan-day2 --output-on-failure`，237/237 通过。
- 覆盖率构建：审查前版本清理旧 `.gcda` 后 CTest 229/229 通过；当时自有 `src/` 行覆盖率 76.2%（新 Day2 五个实现文件合计 55.0%，`h264_record_command.cpp` 16.4%），未达到 80% 门槛，作为待补测试债务记录。
- LSan 仅因当前沙箱 ptrace 限制关闭；这不改变 ASan/UBSan 结果，仍保留为环境学习债务。

## 尚未关闭的验证/设计债务

- 目标板尚未完成 `record-h264` 3/30 帧、SIGINT/SIGTERM、EOS 解码和 `fuser` 验收；SSH 认证是外部阻塞，不能用主机合成 smoke 代替。
- 自有源码覆盖率仍低于 80%；GStreamer bus ERROR、push flow、容量/EOS 超时、磁盘故障和真实双线程编排缺少专门注入测试。
- `wait_for_appsrc_capacity()` 在下游停滞时最多等待 5 秒，尚未直接接入可取消 stop predicate；容量超时故障注入仍待补。
- `record-h264` 的输出目录/目标冲突仍由 writer 在相机初始化后校验；worker 异常分支对 `request_stop()` 返回错误只依赖 `queue.close()` 兜底，诊断细节未完全合并。
- `BoundedFrameQueue` 析构依赖调用方先 join 所有等待者；当前 CLI 遵守该合同。停止信号 fd 使用进程级 handler，暂不支持同一进程并发运行多个录制命令。
- Day 3 尚未暴露 encoded H.264 access-unit API；需要先拆出 AU→sink 边界，再接 RTP/RTSP。
