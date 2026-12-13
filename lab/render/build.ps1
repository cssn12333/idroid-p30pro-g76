# SPDX-License-Identifier: MIT
[CmdletBinding()]
param(
    [Alias('NdkRoot','Toolchain')]
    [string]$NdkPath
)

$ErrorActionPreference = 'Stop'
$tag = if ($IsWindows) { 'windows-x86_64' } elseif ($IsMacOS) { 'darwin-x86_64' } else { 'linux-x86_64' }
$compiler = if ($IsWindows) { 'clang.exe' } else { 'clang' }

# Prefer the original local checkout when no argument was supplied.
$candidates = if ($NdkPath) {
    $NdkPath
} else {
    (Join-Path $PSScriptRoot '../../vktest/toolchain')
    $env:ANDROID_NDK_ROOT
    $env:ANDROID_NDK_HOME
}
$toolchainPath = $null
foreach ($candidate in $candidates) {
    if ([string]::IsNullOrWhiteSpace($candidate)) { continue }
    foreach ($base in @((Join-Path $candidate "toolchains/llvm/prebuilt/$tag"), $candidate)) {
        if ((Test-Path -LiteralPath (Join-Path $base "bin/$compiler") -PathType Leaf) -and
            (Test-Path -LiteralPath (Join-Path $base 'sysroot/usr/include/vulkan/vulkan.h') -PathType Leaf)) {
            $toolchainPath = (Resolve-Path -LiteralPath $base).Path
            break
        }
    }
    if ($toolchainPath) { break }
}
if (!$toolchainPath) {
    throw "Pass -NdkPath pointing to an Android NDK root or its toolchains/llvm/prebuilt/$tag directory."
}

$clang = Join-Path $toolchainPath "bin/$compiler"
$sys = Join-Path $toolchainPath 'sysroot'
$options = @(
    '--target=aarch64-linux-android29', "--sysroot=$sys", '-std=c11', '-O2', '-fPIE', '-pie',
    '-fstack-protector-strong', '-Wall', '-Wextra', '-Werror',
    '-Wl,-z,relro,-z,now,-z,noexecstack,-z,max-page-size=16384', '-Wl,--build-id=sha1',
    './rendertest.c', '-ldl', '-o', './librendertest.so'
)
Push-Location -LiteralPath $PSScriptRoot
try {
    & $clang @options
    if ($LASTEXITCODE -ne 0) { throw "clang failed with exit code $LASTEXITCODE" }
    Get-FileHash -LiteralPath './librendertest.so' -Algorithm SHA256
} finally {
    Pop-Location
}
