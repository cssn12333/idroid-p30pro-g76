# Reproducing the API 29 experiment

This is an unstable device experiment. Two early launches stalled on GPU work. In the later direct-display configuration, Android stopped responding during the third measured trial. Do not use a phone that must stay available. No bootloader, system partition or system driver changes are needed. The original measurements were made in separate steps. The PowerShell wrapper was prepared afterwards. Its Check mode and offline packaging were tested. A full GPU run of the wrapper has not been verified.

## Inputs

1. The exact debug APK from the [iDroid test merge](https://github.com/tiann/iDroid/commit/58d0b3e17308f207204a75d6e46c993cb166cd6a) for [PR 1376](https://github.com/tiann/iDroid/pull/1376), version code 429. The [original CI run](https://github.com/tiann/iDroid/actions/runs/49118139713) may expire. A new build may differ. The wrapper deliberately rejects different hashes.
2. The arm64 library libvulkan_panfrost.so from the generic [PanVK 1.0.004 release](https://github.com/soulexit/panvk-bifrost-soulexit/releases/tag/v1.0.004). The driver reports itself as experimental and nonconformant.
3. A trusted local build of the host. Follow [the pinned dependencies and build notes](lab/host/README.md) from the lab directory. Android NDK r27d, PowerShell 7, Rust nightly 2026-11-03 and aarch64-linux-android were used. Use the pinned iDroid [source preparation](https://github.com/tiann/iDroid/blob/58d0b3e/scripts/gpu-sources.sh) and [Android patches](https://github.com/tiann/iDroid/tree/58d0b3e/gpu/patches) before applying the extra 384 admission patch. The outputs are libgpuhost.so, libreims_vgpu.so, libreims_vgpu_compile.so and libidroid_vulkan.so. Debug stripping changes the hashes. Original test inputs are listed in [tested-payload.sha256](evidence/tested-payload.sha256).
4. An already prepared and bootable iDroid phone guest on the tested API 29 device. This repository has no installer, firmware or signing credentials. The APK and PanVK library digests are pinned in package_runtime.py. The optional iDroid camera component digest is pinned in trial.ps1.

## Offline packaging

Use Python 3.9+ from the repository root. Replace the paths with those of your own local files. The packager validates the two pinned inputs and checks the format of the arm64 binaries. Use only host output you trust. A generated checksum alone cannot authenticate a local build.

```powershell
python package_runtime.py --apk ./inputs/iDroid-58d0b3e.apk --host ./build --panvk ./inputs/libvulkan_panfrost.so
```

The output directory local-runtime is excluded from Git. Its tar contains the four guest bundle files and relay from the APK, the four host files and the single ICD. Archive metadata has been normalized. Compare per-file digests instead of comparing the tar with the original ad hoc archive. The ten payloads matched the original test when rebuilt from the original stripped inputs.

## Experimental launcher

With one authorized USB device and adb.exe available, run `./trial.ps1 -Mode Check` for the read-only preflight. Other modes stop the current iDroid session. Save guest work first.

- `./trial.ps1 -Mode Panel -TracePanel` uses the copied display path tested in g4 with detailed host traces. Omit the trace flag for less logging.
- `./trial.ps1 -Mode Direct` selects the g5 hardware-buffer relay. This mode has a known input timeout.
- Keep USB attached and the terminal open. Q ends the test. After interruption reconnect and use `./trial.ps1 -Mode Restore` to stop the experiment, restore the optional camera file and move the test bundle back to private cache. Reopen iDroid normally. The script leaves cache files in place.

The tested configuration temporarily isolates iDroid's own guest camera provider during startup. This is timing-sensitive. Both GPU modes exclude cameracaptured and SBRendererService from GPU use. Stop immediately on failures. The wrapper cannot guarantee recovery if USB disconnects, if the app clears its cache or if the phone resets.

## Independent observations

- [Readback controls](lab/render/README.md) and [API 29 ABI checks](lab/compat/README.md) require no iOS guest.
- [ELF imports and exports](lab/results/elf-data.json) came from the original APK and driver. To regenerate them in a scratch directory, run lab/elf/readelf.py with --apk and --panvk pointing to those files. The companion lab/elf/verify.py uses Android 10 arm64 AOSP library symbol maps named lib*.map.txt from android-10.0.0_r1 in that directory. It reports direct imports only.
- [Device test timeline](evidence/UPSTREAM.md) records the two Android layers, exact gestures, clock windows and controls. No APK or phone is required to audit the frame counts.
