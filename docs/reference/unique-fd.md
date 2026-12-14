# UniqueFd API

本文档主要说明 UniqueFd 如何接管、转移和释放一个 Linux 文件描述符，以及重置或析构时如何记录关闭失败。

`camcore::detail::UniqueFd` is the move-only owner of one POSIX file
descriptor. Construction with a non-negative descriptor transfers ownership
without duplicating or sharing the descriptor.

## 采集资源的归属

```text
物理摄像头 → 内核驱动 → /dev/videoN 设备节点
                            ↓ 打开设备
                      V4l2CaptureSession
                        ├─ UniqueFd      → 进程持有的文件描述符
                        └─ MappedRegion[] → 各缓冲区的映射地址和长度
```

正常退出时，等工作线程停止使用驱动缓冲区后，由采集会话停止视频流、逆序解除映射、关闭文件描述符。关闭描述符不会删除设备节点。归还帧池槽位与归还驱动缓冲区各有自己的时机，见[采集生产者](../../src/capture/capture_producer.cpp)和[会话清理](../../src/capture/v4l2_capture.cpp)。

## States and ownership

- The default state and every negative descriptor are invalid.
- `get()` observes the descriptor without transferring ownership.
- `release()` returns the descriptor and immediately makes the owner invalid.
  The caller must then close it or transfer it to another owner.
- `close_with_error()` drops ownership and reports a close failure to the caller.
- `reset(new_fd)` attempts to close the current descriptor once before taking
  ownership of `new_fd`. `reset()` closes the current descriptor and becomes
  invalid. Resetting to the currently owned descriptor is a no-op.
- Move construction and move assignment transfer ownership and leave the source
  invalid. Copy construction and copy assignment are disabled.

## Cleanup failures

The destructor, move operations, and `reset()` are `noexcept`. Cleanup marks the
owner invalid before calling the close function, so a failed close is never
retried by the same owner. The injectable `CleanupFailureSink` receives the
descriptor and the `errno` captured immediately after a failed close. Passing no
sink selects a no-op sink; probe code that needs structured errors must inject a
sink that records the failure.

`CloseFunction` and `CleanupFailureSink` are an injection seam for deterministic
unit tests and later V4L2 probe diagnostics. Normal construction uses the real
POSIX `close()` implementation.
