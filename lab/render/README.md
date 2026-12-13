# ARM64 Vulkan offscreen check

This standalone Android executable checks a 64×64 RGBA8 image entirely in memory. It uses Vulkan 1.0, submits one command buffer, waits up to 10 seconds for its fence, and compares all 4,096 pixels with a CPU reference. It opens no window and writes no image. Drivers can maintain their own caches.

## Build

Use PowerShell 7 and an [Android NDK](https://developer.android.com/ndk/guides/other_build_systems) with Clang and Vulkan headers. In this directory, run

```powershell
./build.ps1 -NdkPath $env:ANDROID_NDK_ROOT
```

The argument accepts an NDK root or its `toolchains/llvm/prebuilt/<host>` directory. With no argument the script tries `../../vktest/toolchain`, then `ANDROID_NDK_ROOT` and `ANDROID_NDK_HOME`. The output `librendertest.so` is an ARM64 Android API 29 PIE executable named for APK native-library packaging. The checked-in `shaders.h` is enough to build.

## Run

Connect one authorized ARM64 test device with USB debugging enabled. Start with the system driver. Use a new temporary directory for this invocation.

```powershell
$d = (adb shell 'mktemp -d /data/local/tmp/vk-offscreen.XXXXXX').Trim()
if ($d -notmatch '^/data/local/tmp/vk-offscreen\.[A-Za-z0-9]+$') { throw 'No test directory' }
adb push ./librendertest.so "$d/"
adb shell "chmod 700 $d/librendertest.so"
adb shell "timeout 25 $d/librendertest.so system --clear"
adb shell "timeout 25 $d/librendertest.so system"
```

For an optional second run, put a compatible ARM64 `libvulkan_panfrost.so` beside the executable on your **computer**. See [driver provenance and app-context testing](SOURCES.md). Use a test device because an experimental driver can hang or reset the GPU. Stop on an unexpected error or timeout.

```powershell
adb push ./libvulkan_panfrost.so "$d/"
adb shell "timeout 25 $d/librendertest.so $d/libvulkan_panfrost.so --clear"
adb shell "timeout 25 $d/librendertest.so $d/libvulkan_panfrost.so"
```

The `system` mode uses Android's Vulkan loader. The absolute-path mode directly loads the supplied driver through `vk_icdGetInstanceProcAddr` for this process only. Android permissions can differ between the shell and a debug app. The P30 Pro results below were obtained in an app context.

## Interpret the result

| Mode | Red | Blue | Mismatches |
|---|---:|---:|---:|
| `--clear` | 0 | 4096 | 0 |
| Triangle | 1152 | 2944 | 0 |

Require `RESULT PASS` and exit code 0. A fence timeout exits with 3. The external timeout also covers driver initialization and shader compilation.

On a Huawei P30 Pro (VOG-AL10, Android API 29, Kirin 980) both paths passed both checks. The stock Mali-G76 reported Vulkan 1.1.97 and PanVK reported 1.3.368. PanVK prints a non-conformance warning. This checks a single Vulkan render and readback. iDroid's Metal translation, display buffers, frame rate and long-term stability require separate tests.

[MIT license](LICENSE) · [Sources and shader regeneration](SOURCES.md)
