> Historical standalone results. The [later iOS experiments](../evidence/UPSTREAM.md) demonstrated rendering and exposed further stalls.

# P30 Pro, Android 10, Mali-G76 MC10: PanVK draws correctly offscreen and an API 29 iDroid GPU host reaches device initialization at 384 threads

I tested a Huawei P30 Pro (VOG-AL10, Kirin 980, Mali-G76 MC10, Linux 4.14.116, Android API 29). The [4.14 test merge](https://github.com/tiann/iDroid/pull/1376) boots iOS 27.2.1 to the Home Screen on the CPU here. A separate, locally built GPU host can initialize a device on the same phone after API 29 compatibility changes and an opt-in change to the small workgroup profile.

**Scope.** The triangle below is a standalone Vulkan test. The iDroid host ran in a separate test package without an iOS client. No Metal frame or GPU-accelerated SpringBoard session has been demonstrated. The installed iDroid app still uses CPU rendering.

## Results

| Probe | Observation |
| --- | --- |
| Original GPU host executable, run separately | The API 29 linker reported a missing `pthread_cond_clockwait`. The Rust library also has a strong import of `memfd_create@LIBC_R`. |
| Native API 29 compatibility checks | Timed waits, signal handling and memory-backed file operations passed. |
| System Vulkan | 1.1.97, no shaderInt64. Rebuilt GPU host declined the device because Vulkan 1.3 is required. |
| [soulexit PanVK 1.0.004](https://github.com/soulexit/panvk-bifrost-soulexit/releases/tag/v1.0.004) | 1.3.368, shaderInt64, bufferDeviceAddress, synchronization2 and R32_SFLOAT color attachment blend reported. shaderOutputLayer absent. The driver warns that it is experimental and non-conformant. |
| 64×64 offscreen render on both drivers | Blue clear passed. Triangle readback returned 1,152 red and 2,944 blue pixels with zero mismatches on both drivers. |
| API 29 GPU host + PanVK + existing small profile | The runtime reported exactly three shortfalls. Invocations, X and Y each reported 384 against a minimum of 512. |
| Same binaries + diagnostic 384 profile | Device initialization returned successfully. The host reported wire version 3 and began listening. |
| Same profile + 64×64 image reader | The host also began listening with the window option. A deliberately inactive relay prevented contact with any real app. No frames were delivered. |

## Implementation

The experiment used iDroid `58d0b3e` with its pinned reims-vgpu and metal2vulkan sources. I linked local Android 10 compatibility functions at build time, used an app-private, single-driver PanVK loader for the headless probe, and compared the existing small profile to an opt-in 384 threshold in the patched runtime. Reported Vulkan limits and dispatch validation were left intact.

This complements [#730](https://github.com/tiann/iDroid/pull/730) and [#1132](https://github.com/tiann/iDroid/pull/1132). A global change to 384 would be premature. Group-dependent kernels, indirect dispatches, real presentation, image buffer sharing, and synchronization with iOS need separate tests. The Android 10 realtime wait path is an approximation under wall-clock changes.
