# Android 10 (arm64) GPU compatibility

These sources target **API 29 only**. They supply two local C ABI definitions
when rebuilding the GPU programs from source. They do not change an APK,
install a driver or relax the Vulkan feature checks.

## Build and verify on Windows

Use PowerShell 7 from this directory with an Android NDK clang toolchain.
The optional parameter names the directory containing `bin` and `sysroot`.

```powershell
./build.ps1 -Toolchain "$env:ANDROID_NDK_HOME/toolchains/llvm/prebuilt/windows-x86_64"
```

With the local test layout, `./build.ps1` finds the toolchain automatically.
It builds a PIC object `api29_compat.o`, a standalone PIE executable
`libcompatcheck.so`, and an optional C++17 link check `libcheck_link.so`.
Keep the latter out of the app. Inspect `compatcheck-elf.txt` for the PIE,
the arm64 interpreter, and the absence of the two Android 11 imports.
The executable takes no arguments. Its 12-second alarm limits a hung test.
Success requires exit status 0 and `PASS api29_compat` on an actual arm64
Android device. Cross-compilation alone provides no runtime result.

## Integrate in a source build

1. Copy `api29_compat.c` and `api29_compat.h` into the GPU source tree.
   For Android 10 builds, select the API 29 C and C++ NDK drivers and use the
   API 29 linker also for the Rust target `aarch64-linux-android`. In iDroid
   [gpu/env.sh](https://github.com/tiann/iDroid/blob/58d0b3e/gpu/env.sh#L20-L30)
   the original driver names contain `android33`. Leave other builds alone.
2. Compile the C translation unit with the API 29 compiler and `-fPIC`
   before either final link. Use the absolute path of the object below.
   Link the object directly into each consuming ELF so that no archive
   extraction or dynamic interposition is needed.
3. In [build_host](https://github.com/tiann/iDroid/blob/58d0b3e/scripts/build-gpu.sh#L139-L149)
   add `"$COMPAT_OBJ"` after `gpu-host.cpp` in the C++ link command.
   Include the header only when source code calls a missing API directly.
   The API 29 libc++ headers already avoid `pthread_cond_clockwait` in
   `std::condition_variable`. An unused definition can be removed by
   `-ffunction-sections -Wl,--gc-sections`.
4. In the [Rust cdylib build](https://github.com/tiann/iDroid/blob/58d0b3e/scripts/build-gpu.sh#L41-L47)
   append `-C "link-arg=$COMPAT_OBJ"` after the existing `-- -C link-arg=-Wl,-soname,libreims_vgpu.so`
   and before the shell's `&&`. A crate-local Cargo build script can instead
   print `cargo:rustc-link-arg-cdylib=<absolute object path>` for just that
   cdylib and target. The unversioned C ABI name `memfd_create` resolves locally.
   The compiler helper in 58d0b3e has no such imports. Do not add this object
   to host-side build scripts, unrelated crates or API 30+ artifacts.
5. With `llvm-readelf -d -W --dyn-syms --version-info`, check each final ELF
   for missing API 29 imports. These definitions have hidden visibility.
   A prelinked shared library with versioned imports must be rebuilt at
   its own final link. An object linked only into the host cannot fix that
   library. Separately test the GPU host, driver and guest before changing
   feature gating for Android 10.

## Clock and syscall semantics

Android 11 [Bionic clockwait](https://android.googlesource.com/platform/bionic/+/android-11.0.0_r1/libc/bionic/pthread_cond.cpp#218)
takes an absolute deadline on an explicit clock, independently of the
condition variable's attributes. Invalid clocks and nanoseconds return
`EINVAL`, negative seconds return `ETIMEDOUT`, and a null timeout waits
indefinitely. Like Bionic, callers must hold the mutex and recheck the
predicate after every successful wakeup.

* The GPU host's steady-clock waits use the public
  [monotonic wait](https://android.googlesource.com/platform/bionic/+/android-10.0.0_r1/libc/bionic/pthread_cond.cpp#212)
  directly. This is the same path Bionic uses on Android 11. It works
  regardless of the clock chosen when the condition variable was created.
* For `CLOCK_REALTIME`, API 29 has no public explicit realtime override.
  The fallback projects the remaining wall time onto a monotonic deadline
  for at most one second. It rechecks wall time before returning a timeout.
  A longer deadline or a backwards clock adjustment can yield a spurious
  success. A forward clock step can be observed up to one active second
  late, plus scheduling or suspend latency. This is a documented difference
  from a native realtime futex. No private pthread layout is accessed.
* `memfd_create` calls `syscall(SYS_memfd_create, ...)` directly and preserves
  flags, the descriptor result and the kernel's failure via `-1` and `errno`.
  No retry or file fallback changes errors such as `ENOSYS` or `EPERM`.

The test exercises four combinations of condition and wait clocks, timeout,
signaling, a null timeout, invalid arguments, mutex ownership, memfd contents,
close-on-exec and invalid flags. A successful run verifies only these APIs.

