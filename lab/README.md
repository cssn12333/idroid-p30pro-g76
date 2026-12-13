# Huawei P30 Pro GPU experiments

The standalone result was a correctly rendered offscreen Vulkan triangle plus successful initialization of a separately compiled iDroid GPU host. These checks cover different stages. No iOS client was connected to the test host.

See the [subsequent live iOS tests](../evidence/UPSTREAM.md) and [initial lab report](UPSTREAM.md). The original iDroid app remained installed with its default display settings. The temporary probe packages were removed after use.

| Evidence | Files |
| --- | --- |
| Driver capabilities | [System](results/stock.txt) · [PanVK](results/panvk.txt) · [offline subset check](results/offline.json) |
| Original Android 10 loader problem | [Device output](results/gpu-probe-p30.txt) · [static ELF inspection](results/elf-summary.txt) |
| API 29 compatibility functions | [Source and limitations](compat/README.md) · [test result](results/01-compat.txt) |
| Native Vulkan controls | [Build notes](render/README.md) · [stock clear](results/02-stock-clear.txt) · [stock triangle](results/03-stock-triangle.txt) · [PanVK clear](results/04-panvk-clear.txt) · [PanVK triangle](results/05-panvk-triangle.txt) |
| Rebuilt iDroid GPU host | [Build and reproduction](host/README.md) · [stock](results/host-stock.txt) · [PanVK 512](results/host-panvk512.txt) · [PanVK 384](results/host-panvk384.txt) · [384 image reader](results/host-panvk384-window.txt) |

Run `python floor/check_floor.py` for the offline subset comparison. That script only sees the saved capability fields. Its incomplete verdict on the 384 profile refers to the offline data. The GPU host logs are separate direct observations. The earlier ELF inspection used the stock libraries and predates all live tests. Paths to installed libraries in device logs were normalized to `<app-lib>`.

The successful hosts were deliberately stopped by SIGTERM after 14 seconds. Both returned exit status 0. The line `quiesced (not clean)` is consistent with a live device at exit. The return value of [rvg_quiesce_for_exit](https://github.com/steelbrain/reims-vgpu/blob/abc5591f05303feed659d4236edfdef15c03aec7/crates/reims-vgpu-c/src/graphics.rs) describes whether a regular exit is permissible. The [host](https://github.com/tiann/iDroid/blob/58d0b3e/gpu/host/gpu-host.cpp#L3357-L3362) uses immediate exit. No timeout warning, crash, or leftover host process was observed.

This folder is a source and evidence package. It contains no runnable APK, iOS image, third-party driver or signing key. Use the exact upstream licenses for the corresponding code and patches. The independent offscreen check has its own [MIT license](render/LICENSE).


Run **python verify.py** from this folder to recheck the supplied logs without connecting a phone. SHA256SUMS.txt covers all other files.
