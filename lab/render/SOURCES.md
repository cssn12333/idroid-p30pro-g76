# Reproduction notes and provenance

The C test, its two GLSL shaders, generated SPIR-V arrays and helper scripts in this directory are original work released under the [MIT license](LICENSE). The third-party drivers, Android NDK and shader compiler are separate dependencies. No driver or compiler binaries are included here.

## Existing work

- [soulexit's test notes](https://github.com/soulexit/panvk-kirin990/blob/main/docs/TESTS.md) document the direct Vulkan ICD approach on Huawei P40. The [device probe](https://github.com/soulexit/panvk-kirin990/blob/main/tests/probes/vkinfo.c) is a useful companion for enumerating capabilities.
- [PanProbe's dynamic-rendering test](https://github.com/zenithblue-oss/panvk-kbase-android/blob/917b9b3b5ff62d7f17303c13fa9cc924c0f308a3/tests/bachata/dynamic_render.c) exercises a broader Vulkan 1.3 feature set. This independent probe uses a Vulkan 1.0 render pass and a flat-color triangle so the same check can run on the original driver.
- [iDroid's experimental PanVK integration](https://github.com/tiann/iDroid/pull/730) covers the additional translation and presentation work.

## Driver tested

The experimental ARM64 driver came from [soulexit PanVK 1.0.004](https://github.com/soulexit/panvk-bifrost-soulexit/releases/tag/v1.0.004). Verify the **standard ZIP** before extracting its `libvulkan_panfrost.so`. Do not replace any system files.

```powershell
$zip = './soulexit-panvk-1.0.004.zip'
$sha = '71613fec59e5d2c857d88302113d467965943d7bfd822118acfb4275b1114961'
if ((Get-FileHash -Algorithm SHA256 $zip).Hash -ne $sha) { throw 'Driver ZIP hash mismatch' }
Expand-Archive -LiteralPath $zip -DestinationPath ./panvk-1.0.004
Copy-Item -LiteralPath ./panvk-1.0.004/libvulkan_panfrost.so -Destination ./
```

For an app-context test, package both files in a dedicated local debug APK under `lib/arm64-v8a/` with native library extraction enabled. The test app used no Java code, requested no permissions and had `android:debuggable="true"`, `android:hasCode="false"` and `android:extractNativeLibs="true"`. With your own debug APK installed on a single device, adapt the package name below. This assumes a single base APK with extracted libraries.

```powershell
$pkg = 'dev.local.p30gpuverify'
$apk = (adb shell pm path $pkg | Select-Object -First 1).Trim()
if ($apk -notmatch '^package:(/data/app/[A-Za-z0-9_=./~-]+)/base\.apk$') { throw 'Check app path' }
$lib = $Matches[1] + '/lib/arm64'
adb shell "run-as $pkg timeout 25 $lib/librendertest.so system --clear"
adb shell "run-as $pkg timeout 25 $lib/librendertest.so system"
adb shell "run-as $pkg timeout 25 $lib/librendertest.so $lib/libvulkan_panfrost.so --clear"
adb shell "run-as $pkg timeout 25 $lib/librendertest.so $lib/libvulkan_panfrost.so"
```

## Optional shader regeneration

Only shader edits require Node.js and npm. In this directory, run

```powershell
npm install --no-save --ignore-scripts --no-package-lock @webgpu/glslang@0.0.15
node ./make-shaders.cjs
Get-FileHash -Algorithm SHA256 ./shaders.h
```

The generator uses [glslang.js](https://github.com/kainino0x/glslang.js) to compile the included GLSL for SPIR-V 1.0. See the [compiler notices](https://github.com/KhronosGroup/glslang/blob/851f3da/LICENSE.txt) if redistributing the compiler. The generated header's SHA-256 with LF line endings is `103889590bce37979cac6380540a477517f5968c03e2a4c1b8341104c6730bee`. Keep local driver files and `node_modules` out of source distributions.
