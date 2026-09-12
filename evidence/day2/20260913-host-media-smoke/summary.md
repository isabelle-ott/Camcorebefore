# Day 2 host media smoke

- Scope: synthetic JPEG fixture through the Day 2 GStreamer writer; no camera or RTSP dependency.
- Result: 3 frames accepted by `appsrc`; MP4 finalized only after EOS and muxer completion. The latest rerun also includes queue-close cancellation handling.
- `ffprobe`: H.264, 1280x720, 3 frames, 0.1 seconds.
- Full FFmpeg decode: exit 0.
- This evidence does not claim target-board V4L2 capture or RTSP readiness; those remain separate gates.
- Final host regression after the published-output cleanup and EINTR wait fixes: ordinary and ASan/UBSan CTest each 237/237 (LSan disabled because of sandbox ptrace restrictions).
- The target-board gate remains blocked by SSH authentication; see `target-hil.txt`.
