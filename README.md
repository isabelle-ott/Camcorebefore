# CamCore

CamCore is a C++17 project for building and validating a bounded Linux camera
capture and multimedia runtime.

## Build And Test

The first configuration downloads GoogleTest through CMake `FetchContent`.
Run the following commands from the repository root:

```bash
cmake -S . -B build-ninja -G Ninja -DBUILD_TESTING=ON
cmake --build build-ninja
ctest --test-dir build-ninja --output-on-failure
```

The root `Makefile` provides shortcuts for the same workflow:

- `make` configures and builds the project.
- `make test` configures, builds, and runs the tests.
- `make clean` removes compiled targets from `build-ninja`.
- `make help` lists the available shortcuts.

## Doctor Contract

The versioned JSON fields and probe status semantics are documented in
[`docs/doctor_contract.md`](docs/doctor_contract.md). Tests enforce the required
field names, field types, and allowed probe status values.

## Day 2 H.264 Recording (MVP)

The Day 2 path is a fixed-format, single-consumer recording command:

```text
camcore record-h264 --device /dev/video0 --output out.mp4 --frames 90 --json
```

It captures `MJPG 1280x720@30` through the fixed frame pool and bounded queue,
then sends JPEG payloads to a programmatic GStreamer pipeline ending in
`x264enc ! h264parse ! mp4mux ! filesink`. `--frames` counts successful
`appsrc` pushes. The output is written to a same-directory temporary file and
published without overwriting an existing destination only after EOS/muxer
finalization succeeds.

The build requires GStreamer Core/App development headers and metadata, plus
the runtime elements `appsrc`, `jpegparse`, `jpegdec`, `videoconvert`,
`x264enc`, `h264parse`, `mp4mux`, and `filesink`. If they are installed under a
non-system prefix, pass that prefix explicitly:

```text
cmake -S . -B build-ninja -G Ninja -DBUILD_TESTING=ON \
  -DCAMCORE_GSTREAMER_ROOT=/path/to/prefix
```

The Day 2 host evidence uses a temporary prefix outside the repository; it is
not a substitute for installing and verifying native dependencies on the
Orange Pi target. RTSP server support is intentionally deferred to Day 3.
