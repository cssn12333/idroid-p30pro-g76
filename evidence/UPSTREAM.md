# iDroid on Android 10 and Kirin 980 — Metal rendering works, direct presentation can hang

Local test, not a support claim. No system driver replacement, root or firmware redistribution. See [iDroid issue 28](https://github.com/tiann/iDroid/issues/28).

## Environment and launch

- Huawei P30 Pro VOG-AL10, HarmonyOS 4, Android API 29, Linux 4.14.116, Mali-G76 MC10. iPhone14,7, iOS 27.2.1. Original guest size 1170 × 2532, host panel 1080 × 2340. GPU sessions requested 60 Hz.
- [iDroid 58d0b3e](https://github.com/tiann/iDroid/commit/58d0b3e17308f207204a75d6e46c993cb166cd6a), APK versionCode 429, SHA-256 193c67713a63a5829a3472820a20b9f4484883f8541314642afddf85fba99ecc. API 29 skips automatic GPU startup. Keep the existing app and firmware. Use the debug app's UID for an out-of-process host. The test process names p30host and p30relay avoid the normal Kernel.killAll() cleanup of stale stock executables.
- The [lab source directory](../lab/README.md) covers the API 29 compatibility build, reims-vgpu, metal2vulkan, the single-ICD adapter, and a **nonstandard** 384-thread admission experiment. [PanVK 1.0.004](https://github.com/soulexit/panvk-bifrost-soulexit/releases/tag/v1.0.004), library SHA-256 1abdad410261d0d35004264e447ee20ad3409a0fe823a50adcd5ac8b493a67c9. No change to the reported hardware limits. The floor check cannot guarantee that all translated workloads will run correctly.
- Place the APK's four files from assets/gpu/reims-graphics.bundle under the corresponding guest System/Library/Extensions/reims-graphics.bundle. Directories and the Mach-O executable used 0755, other files 0644. The external host has its sibling runtime, compiler helper, adapter and ICD in a private directory D. Set HOME, TMPDIR and MESA_SHADER_CACHE_DIR to D, M2V_SMALL_FLOOR=1 and IDROID_G76_PROBE_384=1.
- Use the host arguments below. The relay is the original APK's libidroidrelay.so. See [boot-gpu.sh](https://github.com/tiann/iDroid/blob/58d0b3e/scripts/boot-gpu.sh) and [Gpu.java](https://github.com/tiann/iDroid/blob/58d0b3e/app/src/dev/idroid/panel/Gpu.java). In both measured GPU configurations the iDroid optional camera provider was set aside for this boot, after GuestFiles installed it and before the guest camera service started. The original file was restored and SHA-256 checked afterward. Give the app files/ikernel.args exactly [gpu.args](gpu.args) and remove that temporary file as soon as launchd has started. This overrides the earlier automatic CPU environment entry. Keep the same boot parameters for both GPU modes. Camera preview and wallpaper rendering are outside these measurements.

```
g4   D/p30host -v --driver D --trace @dev.idroid.panel.gpu
g5   D/p30host -v --driver D --mode 1170x2532 --display D/p30relay @dev.idroid.panel.gpu
```

The adapter only resolves the ICD. It does not implement Android WSI. In this configuration the application demonstrably received hardware buffers via the project's display relay, independent of assumptions about which WSI functions are available. On g5 SurfaceFlinger reported an active 1170x2532 RGBA_8888 buffer with stride 1216 and a 1170x2532 source crop on iDroid panel#0.

## Observed outcomes

- g1. Host handshake and iOS Home Screen with restrictive bundle modes. Zero created pipelines at shutdown. Excluded from all GPU numbers. Bundle permissions and display options both changed on the next attempt.
- g2. Direct display, original camera provider active. Diagnostic path logging limited to backboardd and SpringBoard, which can also affect guest environment propagation. Hang. After SIGTERM, vkGetSemaphoreCounterValue reported ERROR_DEVICE_LOST. The oldest incomplete command was a compute encoder in context 2, cameracaptured, pending for over 73 seconds. This identifies a stalled workload, not the cause of device loss.
- g3. Panel copy, camera excluded, Home Screen visible. First uncompleted scheduled sequence among the observed outstanding commands was SBRendererService seq 2. No new Android SurfaceView presents in either of the two initial swipe windows, and a 5 s CPU lock warning. Stopped. Do not infer that the service alone caused the stall.
- g4. Panel copy with cameracaptured and SBRendererService excluded from the GPU. Repeated backboardd draws, R1170x2532 render passes, 75 pipelines created. Three measured rounds completed.
- g5. Same exclusions with direct presentation. Both the host relay and SurfaceFlinger reported delivered frames. The Android app briefly lost and regained its surface before warm-up. Two measured rounds completed. During the third the Android UI stopped accepting input. ActivityManager reported ANR in dev.idroid.panel with "Input dispatching timed out". Guest swaps and GPU command completions continued for part of the stall. Missing third run data is retained in g5t3.sf and excluded from throughput figures. Ended both processes and restored the ordinary CPU boot. Investigate input and display lifecycle, including the earlier surface reattachment, before assuming a graphics device loss on this run.
- The host timing is the sum of individual command-buffer end minus start timestamps over a host completion window, see [gpu-host.cpp](https://github.com/tiann/iDroid/blob/58d0b3e/gpu/host/gpu-host.cpp#L2567-L2590). One 1.02 s g5 window contained 17 backboardd completions totaling 950.6 ms. It also logged 1,585 posted draws. Neither the ratio nor that draw count measures translation overhead, total hardware utilization or displayed FPS.

## Driver diagnostics

[PanVK job log](panvk-jobs.txt) preserves both groups of failed GPU work, including the history printed by the driver. The original headers matched the host process and time of g2 and g3. Local paths and identifying headers have been removed. The driver reported PanVK-kbase soulexit 1.0.004, Mesa 27.0.0-devel (git-c99ebca8a1). g2 recorded one event 0x51. g3 recorded five 0x51 events and one 0x5b event. No such driver log was captured for the g5 input timeout.

## Measurement

On Home Screen, warm up once, then send four alternating swipes with Android input, x 884 to 186 and back twice, y 1430, 520 ms each. Sample phone /proc/uptime before each swipe and 380 ms after the fourth returns. Each .sf file starts with these five markers, followed by dumpsys SurfaceFlinger --latency for the active layer. CPU and g4 use SurfaceView - dev.idroid.panel/dev.idroid.panel.MainActivity#0. g5 uses iDroid panel#0, where the outer timestamp columns may be -1. The Android time base is compared while the display stays awake with no observed suspend during the measurement. Count distinct actual-present timestamps in column two inside the half-open interval from first to fifth marker. Divide the total presents by the sum of completed window durations. No cross-window gaps. Uptime resolution is 10 ms. These are display-layer updates, not unique pixel hashes or a measurement of touch latency.

| Mode | Completed | Presents | Seconds | FPS | Median gap | Longest within-run gap |
|---|---:|---:|---:|---:|---:|---:|
| Original CPU | 3/3 | 129 | 11.19 | 11.53 | 82.35 ms | 148.29 ms |
| PanVK panel copy | 3/3 | 119 | 11.55 | 10.30 | 98.71 ms | 230.38 ms |
| PanVK direct | 2/3 | 118 | 7.54 | 15.65 | 65.85 ms | 181.15 ms |

Run `python measure.py` to regenerate results.csv. The .frames excerpts can straddle sample boundaries and are secondary diagnostics. Compare only the Android timestamps for the FPS above. These are short, sequential trials. Trace verbosity, shader caches, optional service exclusions, launcher state and device temperature can affect comparisons. Host lines in host-excerpts.txt are grouped by test and topic. No binaries, firmware, credentials or personal screenshots are needed for this evidence folder.
