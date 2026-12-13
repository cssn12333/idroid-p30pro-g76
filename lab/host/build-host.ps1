# SPDX-License-Identifier: MIT
# Build only the host diagnostics. Run from a separate PowerShell 7 process.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $Sources,
    [Parameter(Mandatory)][string] $Toolchain,
    [Parameter(Mandatory)][string] $Output,
    [switch] $GnuHost
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path -LiteralPath $Sources).Path
$tc = (Resolve-Path -LiteralPath $Toolchain).Path
$art = [IO.Directory]::CreateDirectory($Output).FullName
$cc = "$tc\bin\clang.exe"
$rv = Join-Path $repo 'reims-vgpu'
$idroid = Join-Path $repo 'iDroid'
$floor = Join-Path $repo 'metal2vulkan\crates\metal2vulkan-runtime\src\floor.rs'
if (-not (Select-String -LiteralPath $floor -SimpleMatch -Quiet -Pattern 'IDROID_G76_PROBE_384')) {
    throw 'Prepare the upstream patches first, then apply probe-384.patch.'
}
function Invoke-CheckedTool {
    param([string] $Command, [string[]] $Options)
    & $Command @Options
    if ($LASTEXITCODE -ne 0) { throw "$Command failed with exit code $LASTEXITCODE" }
}
$cflags = @('--target=aarch64-linux-android29',"--sysroot=$tc\sysroot")
$cpp = @('--driver-mode=g++') + $cflags
$compat = Join-Path $art 'api29_compat.o'
Invoke-CheckedTool $cc ($cflags + @('-std=c11','-O2','-fPIC','-c',"$PSScriptRoot\..\compat\api29_compat.c",'-o',$compat))
Invoke-CheckedTool $cc ($cflags + @('-O2','-fvisibility=hidden','-fPIC','-shared',"$PSScriptRoot\g76-icd.c",'-o',"$art\libidroid_vulkan.so",'-ldl','-Wl,-soname,libvulkan.so.1,--no-undefined,-z,relro,-z,now'))
$env:CARGO_TARGET_AARCH64_LINUX_ANDROID_LINKER = $cc
$env:CARGO_ENCODED_RUSTFLAGS = @('-C','link-arg=--target=aarch64-linux-android29','-C',"link-arg=--sysroot=$tc\sysroot") -join [char]31
$env:CARGO_PROFILE_RELEASE_LTO = 'false'
$env:CARGO_PROFILE_RELEASE_OPT_LEVEL = '1'
$env:CARGO_PROFILE_RELEASE_CODEGEN_UNITS = '24'
$env:CARGO_BUILD_JOBS = '8'
$env:CC_aarch64_linux_android = $cc
$env:CFLAGS_aarch64_linux_android = "--target=aarch64-linux-android29 --sysroot=""$tc\sysroot"""
$rustHost = @()
if ($GnuHost) {
    $rustHost = @('-Ztarget-applies-to-host','-Zhost-config','--config','host.rustflags=["-C","link-self-contained=yes"]')
}
$shared = @('--locked','--release','--target','aarch64-linux-android','-p','reims-vgpu-c','--no-default-features')
Push-Location -LiteralPath $rv
try {
    Invoke-CheckedTool 'cargo' ($rustHost + @('rustc') + $shared + @('--lib','--crate-type','cdylib','--features','vulkan','--','-C','link-arg=-Wl,-soname,libreims_vgpu.so','-C',"link-arg=$compat"))
    Invoke-CheckedTool 'cargo' ($rustHost + @('build') + $shared + @('-p','reims-vgpu-vulkan','--features','reims-vgpu-c/vulkan','--bin','reims-vgpu-compile'))
    $build = (cargo metadata --no-deps --locked --format-version 1 | ConvertFrom-Json).target_directory
    $target = Join-Path $build 'aarch64-linux-android\release'
    Copy-Item -LiteralPath "$target\libreims_vgpu_c.so" -Destination "$art\libreims_vgpu.so"
    Copy-Item -LiteralPath "$target\reims-vgpu-compile" -Destination "$art\libreims_vgpu_compile.so"
} finally { Pop-Location }
$inc = @("-I$rv\crates\reims-vgpu-c\include","-I$rv\crates\reims-vgpu-graphics\include","-I$rv\guest\kext\src","-I$idroid\kernel","-I$idroid\gpu\host")
Invoke-CheckedTool $cc ($cpp + $inc + @('-std=c++17','-O2','-g0','-Wno-unused-parameter',"$idroid\gpu\host\gpu-host.cpp",$compat,"-L$art",'-lreims_vgpu','-lmediandk','-lnativewindow','-landroid','-static-libstdc++','-Wl,-rpath,$ORIGIN','-Wl,-z,now,-z,relro,--no-undefined','-o',"$art\libgpuhost.so"))
foreach ($name in 'libgpuhost.so','libidroid_vulkan.so','libreims_vgpu.so','libreims_vgpu_compile.so') {
    $import = & "$tc\bin\llvm-readelf.exe" --dyn-syms "$art\$name"
    if ($LASTEXITCODE -ne 0 -or ($import -match 'UND.*(LIBC_R|pthread_cond_clockwait|memfd_create)')) { throw "Recheck API 29 imports for $name" }
    Write-Output "$name passed symbol check"
}

