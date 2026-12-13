# API 29 GPU host experiment

This directory describes the isolated probes. The same host later delivered frames in a [live session](../../evidence/UPSTREAM.md). It keeps the system Vulkan driver untouched. The companion ICD adapter resolves the PanVK library next to itself in one test package. It has no fallback to the vendor driver. The standalone tests below used a separate package.

## Source inputs

- [iDroid test merge 58d0b3e](https://github.com/tiann/iDroid/commit/58d0b3e17308f207204a75d6e46c993cb166cd6a), including [sources.lock](https://github.com/tiann/iDroid/blob/58d0b3e/gpu/sources.lock), the GPU host, and the Android patches. Respect the licenses and notices in the upstream source files.
- [reims-vgpu abc5591](https://github.com/steelbrain/reims-vgpu/tree/abc5591f05303feed659d4236edfdef15c03aec7) and [metal2vulkan ea3ae5c](https://github.com/steelbrain/metal2vulkan/tree/ea3ae5c095719234b213ec521b67e16b5dffc6d5).
- [PanVK 1.0.004](https://github.com/soulexit/panvk-bifrost-soulexit/releases/tag/v1.0.004), generic zip SHA-256 `71613fec59e5d2c857d88302113d467965943d7bfd822118acfb4275b1114961`. The package uses just `libvulkan_panfrost.so`, SHA-256 `1abdad410261d0d35004264e447ee20ad3409a0fe823a50adcd5ac8b493a67c9`. No proprietary system libraries, driver binaries, signing keys, or Apple firmware are included here.

## Build notes

Use separate source checkouts named `iDroid`, `reims-vgpu` and `metal2vulkan` side by side. The default upstream GPU build also builds parts not needed here. For the host-only experiment, use [the source preparation logic](https://github.com/tiann/iDroid/blob/58d0b3e/scripts/gpu-sources.sh) on the two pinned Rust workspaces. First run the reims-vgpu preparation script with LF line endings. Apply the ordered 23 reims-vgpu patches and the runtime, AIR and translation crate changes from the ordered 43 metal2vulkan patches. The validation corpus and guest bundle are not needed. The exact folder name `metal2vulkan` matters for Cargo's local dependency overrides.

In the patched metal2vulkan tree apply `probe-384.patch` using `git apply`. This test-only change takes effect solely with the experimental flag set under the existing small profile. It accepts a smaller reported workgroup size at device selection. It does not increase device limits, split group-dependent shaders, change dispatch validation, or show that all iOS kernels can run. Leave the flag unset for the 512 control. See [upstream #1132](https://github.com/tiann/iDroid/pull/1132) for the separate handling of dispatches that do not observe their workgroup layout.

The Windows build uses PowerShell 7, Rust nightly 2026-11-03 with the Android arm64 target, Android NDK r27d, Java and the Android SDK build tools. Reuse the compiler setup from [iDroid's build script](https://github.com/tiann/iDroid/blob/58d0b3e/scripts/build-gpu.sh). Target API 29 throughout. Link the local compatibility object into both the Rust cdylib and the C++ host. The helper is built for the same target. See the build commands in this directory.

## Reproduction

The script expects the prepared source layout described above. Set the local paths to your own checkouts. Run from PowerShell 7 with a toolchain matching the pinned nightly on PATH. The tested build used the Windows GNU Rust host and its self-contained host linker. Omit `-GnuHost` on an MSVC host with its own working linker.

```powershell
$tc = Join-Path $env:ANDROID_NDK_ROOT 'toolchains/llvm/prebuilt/windows-x86_64'
./compat/build.ps1 -Toolchain $tc
./render/build.ps1 -NdkPath $tc
./host/build-host.ps1 -Sources $sourceDirectory -Toolchain $tc -Output $buildDirectory -GnuHost
```

The host build emits four arm64 files and checks their dynamic symbols. The optional desktop step of stripping debug data from copies does not change the probe protocol. For an isolated test use the manifest in this directory to create a local, debug-signed, no-permission APK with extracted native libraries. Keep only the four host libraries, libcompatcheck.so, librendertest.so and libvulkan_panfrost.so in its lib/arm64-v8a directory. The two executables use a .so suffix for native library packaging. Do not replace the installed iDroid app or any system library.

The following are Android-side commands, run from the installed test package's own debug context. Set LIB to that package's absolute native library directory ending in /lib/arm64. The invocation uses the same working directory for all tests. Test one at a time. Keep the socket private to the experiment and avoid real guest connections. A nonzero result on the stock and 512 controls was expected on this device.

```sh
export HOME="$PWD/cache" TMPDIR="$PWD/cache" MESA_SHADER_CACHE_DISABLE=true
SOCKET=@dev.local.p30gpuverify.probe
timeout -k 2 23 "$LIB/libcompatcheck.so"
timeout -k 2 23 "$LIB/librendertest.so" system --clear
timeout -k 2 23 "$LIB/librendertest.so" system
timeout -k 2 23 "$LIB/librendertest.so" "$LIB/libvulkan_panfrost.so" --clear
timeout -k 2 23 "$LIB/librendertest.so" "$LIB/libvulkan_panfrost.so"
unset M2V_SMALL_FLOOR IDROID_G76_PROBE_384
timeout -k 3 14 "$LIB/libgpuhost.so" -v "$SOCKET"
export M2V_SMALL_FLOOR=1
timeout -k 3 14 "$LIB/libgpuhost.so" -v --driver "$LIB" "$SOCKET"
export IDROID_G76_PROBE_384=1
timeout -k 3 14 "$LIB/libgpuhost.so" -v --driver "$LIB" "$SOCKET"
timeout -k 3 14 "$LIB/libgpuhost.so" -v --display /system/bin/false --mode 64x64 --driver "$LIB" "$SOCKET"
```

The last command intentionally supplies an inactive relay so the image-reader initialization can be observed in isolation. The relay warning is expected. The output cannot demonstrate a working queue of presented iOS frames. The experimental adapter supplies a Vulkan ICD entry point directly. The later experiment used the iDroid hardware-buffer relay. Use [#730](https://github.com/tiann/iDroid/pull/730) as a reference before attempting a real guest session.
