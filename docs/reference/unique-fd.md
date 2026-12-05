# UniqueFd API

本文档主要说明 UniqueFd 如何接管、转移和释放一个 Linux 文件描述符，以及重置或析构时如何记录关闭失败。

`camcore::detail::UniqueFd` is the W2 move-only owner for one POSIX file
descriptor. Constructing it with a non-negative descriptor transfers ownership
to the object; it does not call `dup()` and does not create shared ownership.

## States and ownership

- The default state and every negative descriptor are invalid.
- `get()` observes the descriptor without transferring ownership.
- `release()` returns the descriptor and immediately makes the owner invalid.
  The caller must then close it or transfer it to another owner.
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
