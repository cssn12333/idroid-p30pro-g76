# iDroid on Kirin 980 · Huawei P30 Pro

**Experimental device report.** The iOS Home Screen rendered through PanVK on a Mali-G76 MC10 at the original 1170 × 2532. Direct presentation averaged **15.65 FPS across two completed trials**. The third trial triggered an Android input timeout. This configuration is unstable.

[中文实测记录](README.zh-CN.md) · [Full setup, failure timeline and measurement](evidence/UPSTREAM.md) · [Mali support discussion](https://github.com/tiann/iDroid/issues/28)

## What worked

Huawei VOG-AL10, Kirin 980, HarmonyOS 4 / Android API 29, Linux 4.14.116. The guest was iOS 27.2.1 on [iDroid 58d0b3e](https://github.com/tiann/iDroid/commit/58d0b3e17308f207204a75d6e46c993cb166cd6a). We used the debug app's existing external GPU interface, a rebuilt API 29 host and app-local [soulexit PanVK 1.0.004](https://github.com/soulexit/panvk-bifrost-soulexit/releases/tag/v1.0.004). No root or system driver replacement.

The stock driver reported Vulkan 1.1.97. PanVK reported 1.3.368 but only 384 workgroup invocations. An [opt-in test patch](lab/host/probe-384.patch) lowered the admission threshold in the small profile without increasing device limits. It is unsafe to assume all workloads fit. The app's normal API 29 boot skips GPU startup. A separate host processed Metal commands through reims-vgpu and metal2vulkan. [Host excerpts](evidence/host-excerpts.txt) show backboardd draws, full-size render targets and buffers reaching the app.

## Home Screen swipes

| Path | Completed | Presents / seconds | FPS | Median frame interval |
|---|---:|---:|---:|---:|
| Stock CPU | 3/3 | 129 / 11.19 | 11.53 | 82.35 ms |
| GPU + panel copy | 3/3 | 119 / 11.55 | 10.30 | 98.71 ms |
| GPU + direct display | 2/3 | 118 / 7.54 | 15.65 | 65.85 ms |

Each trial used four swipes after a warm-up. FPS counts Android SurfaceFlinger presents over the entire completed interval. We retained the [incomplete third run](evidence/g5t3.sf) separately. The tests are short and sequential. The copy path had extra tracing. The two GPU measurements excluded cameracaptured and SBRendererService from GPU use. Camera preview and wallpaper behavior are unverified.

**Failure evidence.** Two earlier configurations stalled. The [PanVK job log](evidence/panvk-jobs.txt) contains events 0x51 and 0x5b. Its two sections correspond to g2 and g3 by host PID and time. The g5 input timeout is a separate observation. No common root cause has been established.

## Check the evidence offline

Run with Python 3.9 or newer. No device or firmware is needed for these checks.

```text
python verify_archive.py
python lab/verify.py
python lab/floor/check_floor.py
python evidence/measure.py
```

The last command regenerates [results.csv](evidence/results.csv). The [standalone tests](lab/README.md) cover the earlier Vulkan probes, ELF inspection, API 29 compatibility functions, pixel readback and host initialization.

## Reproduction for developers

See [BUILD.md](BUILD.md). This repository provides source, build recipes, hashes and observations. It does not distribute the APK, firmware, keys, driver or compiled runtime. The script is limited to the tested API 29 debug build. Stop on stalls, overheating or unresponsiveness. Only offline assembly and the read-only preflight were checked for the packaged scripts. The device measurements came from the equivalent step-by-step procedure.

## Attribution and licenses

Based on [iDroid](https://github.com/tiann/iDroid), [reims-vgpu](https://github.com/steelbrain/reims-vgpu), [metal2vulkan](https://github.com/steelbrain/metal2vulkan), the [Mali integration experiment](https://github.com/tiann/iDroid/pull/730) and [PanVK for Kirin](https://github.com/soulexit/panvk-kirin990). The tests and scripts were prepared with AI assistance and checked against device output.

Original source in this repository defaults to [GPL-3.0-or-later](LICENSE) unless marked otherwise. MIT files use [the included MIT license](lab/render/LICENSE). The patch to metal2vulkan follows the [upstream dual license](https://github.com/steelbrain/metal2vulkan/tree/ea3ae5c095719234b213ec521b67e16b5dffc6d5), GPL-2.0-or-later OR LGPL-3.0-or-later. External inputs retain their own licenses.
