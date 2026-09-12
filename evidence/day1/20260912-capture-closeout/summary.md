# Day 1 capture closeout - 2026-09-12

## Result

Day 1 implementation, host validation, and the target-board normal capture gate are complete. The remaining target-board HIL is the waiting-time stop signal check. Previous FFmpeg/GStreamer hardware evidence was not reused as proof for the current CamCore `capture-one` binary.

## Implemented boundary

- Fixed `MJPG 1280x720` V4L2 initialization through S_FMT, REQBUFS, QUERYBUF, MMAP, QBUF and STREAMON.
- Move-only session ownership for the device fd and all mapped buffers.
- `poll` camera readiness plus `eventfd` stop notification, including EINTR retry.
- DQBUF metadata, index/length/driver-error validation, owned frame copy before QBUF, and one-frame MJPEG output.
- Reverse shutdown through STREAMOFF, reverse munmap and close, with the first cleanup error reported while later cleanup continues.
- `camcore capture-one --device PATH --output PATH --json` with stable exit codes and JSON metadata.

## Verification

| Scope | Command | Result |
| --- | --- | --- |
| Capture lifecycle | `./build-ninja/tests/camcore_unit_test --gtest_filter=V4l2CaptureLifecycleTest.*` | 17/17 passed |
| Normal regression | `ctest --test-dir build-ninja --output-on-failure` | 204/204 passed |
| ASan/UBSan | `ASAN_OPTIONS=detect_leaks=0 ctest --test-dir build-asan-day1 --output-on-failure` | 204/204 passed |
| Coverage regression | `ctest --test-dir build-coverage-day1 --output-on-failure` | 204/204 passed after removing stale generated gcda files |
| Source coverage | `lcov --extract ... '/home/luka/Documents/camcore/src/*.cpp'` | lines 84.7% (1806/2133), functions 95.5% (189/198) |
| Capture implementation | `lcov --list /tmp/camcore-day1-20260912-src.info` | `v4l2_capture.cpp` lines 81.0%, functions 96.9% |
| Review | read-only final review after fixes | no remaining CRITICAL/HIGH/MEDIUM findings |
| Target capture | current CamCore `capture-one` on Orange Pi `/dev/video0` | exit 0, `status=captured`, 20992-byte 1280x720 MJPG frame |
| Target decode | `ffprobe -v error -f mjpeg ...` | codec `mjpeg`, 1280x720, `yuvj422p` |
| Target release | `fuser -v /dev/video0` after command | no process reported |

LeakSanitizer was disabled because this sandbox blocks its ptrace-based leak check. AddressSanitizer and UndefinedBehaviorSanitizer remained enabled. Branch coverage was not collected.

## Target remaining check

- The user has now run the current binary on the Orange Pi and authenticated successfully in the target shell.
- Still required: send SIGINT/SIGTERM while the command is waiting, expect the stopped result, and confirm no process or `fd`（注释：文件描述符） retains the device.

## Files

- `capture-lifecycle-test.txt`: grouped lifecycle result.
- `normal-build.txt`, `normal-ctest.txt`: normal build and regression.
- `asan-ubsan-build.txt`, `asan-ubsan-ctest.txt`: sanitizer build and regression.
- `coverage-build.txt`, `coverage-ctest.txt`, `coverage-summary.txt`, `coverage-files.txt`: coverage evidence.
- `red-green.txt`: focused RED/GREEN evidence.
- `target-network.txt`, `target-auth.txt`: current target access evidence.
- `target-capture-user.txt`: user-provided target capture, ffprobe, and fuser transcript.

Learning state: `M1/mastery=unverified`. AI completed the remaining core implementation in delivery mode; host test success is not user mastery evidence.
