param(
    [string]$Toolchain = (Join-Path $PSScriptRoot '../../vktest/toolchain')
)
$ErrorActionPreference = 'Stop'
$Toolchain = (Resolve-Path -LiteralPath $Toolchain).Path
$clang = Join-Path $Toolchain 'bin/clang.exe'
$readelf = Join-Path $Toolchain 'bin/llvm-readelf.exe'
$target = @('--target=aarch64-linux-android29', "--sysroot=$Toolchain/sysroot")
$flags = @('-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-fstack-protector-strong', '-ffunction-sections', '-fdata-sections')
Push-Location -LiteralPath $PSScriptRoot
try {
    & $clang @target @flags -fPIC -c api29_compat.c -o api29_compat.o
    if ($LASTEXITCODE) { throw 'api29_compat.c failed' }
    & $clang @target @flags -fPIE -c compatcheck.c -o compatcheck.o
    if ($LASTEXITCODE) { throw 'compatcheck.c failed' }
    & $clang @target -pie compatcheck.o api29_compat.o '-Wl,-z,defs,-z,relro,-z,now,--gc-sections' -o libcompatcheck.so
    if ($LASTEXITCODE) { throw 'PIE link failed' }
    & $clang --driver-mode=g++ @target -std=c++17 -O2 -fPIC -Wall -Wextra -Werror -c check_link.cpp -o check_link.o
    if ($LASTEXITCODE) { throw 'C++ ABI probe failed to compile' }
    & $clang --driver-mode=g++ @target -shared -static-libstdc++ check_link.o api29_compat.o '-Wl,-z,defs,--gc-sections' -o libcheck_link.so
    if ($LASTEXITCODE) { throw 'C++ ABI probe failed to link' }
    $cpp = & $readelf --dyn-syms --version-info -W libcheck_link.so
    if ($LASTEXITCODE -or ($cpp -match 'LIBC_R|pthread_cond_clockwait|memfd_create')) { throw 'C++ compatibility link verification failed' }
    $report = & $readelf -h -l -d --dyn-syms --version-info -W libcompatcheck.so
    if ($LASTEXITCODE) { throw 'llvm-readelf failed' }
    $report | Set-Content -LiteralPath compatcheck-elf.txt -Encoding utf8NoBOM
    if ($report -match 'LIBC_R|pthread_cond_clockwait|memfd_create') { throw 'Unexpected API 30 import or export' }
    if (!($report -match 'AArch64') -or !($report -match 'INTERP') -or !($report -match 'FLAGS_1.*PIE')) {
        throw 'Expected an arm64 PIE with interpreter'
    }
    $report | Select-String 'Machine:|Type:|Requesting program interpreter|NEEDED|FLAGS_1|pthread_cond_timedwait_monotonic_np|syscall@'
    Get-FileHash -LiteralPath libcompatcheck.so -Algorithm SHA256
} finally {
    Pop-Location
}

