# SPDX-License-Identifier: GPL-3.0-or-later
#Requires -Version 7.2
[CmdletBinding()]
param([ValidateSet('Check','Panel','Direct','Restore')][string]$Mode='Check', [switch]$TracePanel)
$ErrorActionPreference='Stop'
$adb=(Get-Command adb.exe -ErrorAction Stop).Source
$devices=@(& $adb devices | ForEach-Object {if($_ -match '^([A-Za-z0-9._-]+)\s+device$'){$Matches[1]}})
if($devices.Count -ne 1){throw '请只连接一台已授权 USB 调试的 P30 Pro。'}
$serial=$devices[0]
$pkg='dev.idroid.panel'
$root='/data/user/0/dev.idroid.panel'
$r="$root/cache/p30-g76-v1"
$ext='files/root/System/Library/Extensions/reims-graphics.bundle'
$isp='files/root/System/Library/MediaCapture/ISP.mediacapture'
$keep='files/p30-g76-preserved-ISP.mediacapture'
$ispHash='b40b7458c83c423b997eb5d0a71a909647c0f03b2c4fdbc328e324ffe31f8b94'
$argHash='f10811f104797cc487e2f05a9e153ae60ef80800a4f424229ef4b3f7a350b41d'
$apkHash='193c67713a63a5829a3472820a20b9f4484883f8541314642afddf85fba99ecc'

$archive=Join-Path $PSScriptRoot 'local-runtime\stage.tar'
$boot=Join-Path $PSScriptRoot 'evidence\gpu.args'
function Invoke-Phone([string]$Command) {
  $result=& $adb -s $serial shell $Command
  if ($LASTEXITCODE) {throw "手机命令未成功 ($LASTEXITCODE) $Command"}
  return ($result -join "`n").Trim()
}
function Test-PrivateFile([string]$Path){
  return (Invoke-Phone "run-as $pkg sh -c 'if test -e $Path; then echo yes; else echo no; fi'") -eq 'yes'
}
function Get-PrivateHash([string]$Path){
  return ((Invoke-Phone "run-as $pkg sha256sum $Path") -split ' ')[0]
}
function Restore-Arguments {
  if((Test-PrivateFile 'files/ikernel.args') -and (Get-PrivateHash 'files/ikernel.args') -eq $argHash){
    Invoke-Phone "run-as $pkg mv files/ikernel.args $r/boot.last"
  }
}
function Restore-CameraFile {
  if(Test-PrivateFile $keep){
    if((Get-PrivateHash $keep) -ne $ispHash){throw '保留的相机文件哈希不符，停止自动操作。'}
    if(!(Test-PrivateFile $isp)){Invoke-Phone "run-as $pkg mv $keep $isp"}
    elseif((Get-PrivateHash $isp) -eq $ispHash){Invoke-Phone "run-as $pkg mv $keep $r/ISP.same"}
    else{throw '相机文件已有更新，已保留原件。'}
  }
  if((Get-PrivateHash $isp) -ne $ispHash){throw '原相机文件校验失败。'}
}
function Stop-Experiment {
  $old=Invoke-Phone 'pidof p30host || true'
  if($old -match '^\d+$' -and (Invoke-Phone "run-as $pkg readlink /proc/$old/exe") -match '/cache/p30-g76-v1/p30host$'){
    Invoke-Phone "run-as $pkg kill -TERM $old || true"
    Start-Sleep -Milliseconds 900
  }
  Invoke-Phone "am force-stop $pkg"
  Restore-Arguments
  Restore-CameraFile
  if((Test-PrivateFile $ext) -and (Test-PrivateFile "$r/owned-bundle")){
    if((Get-PrivateHash "$ext/reims-graphics") -eq (Get-PrivateHash "$r/assets/gpu/reims-graphics.bundle/reims-graphics")){
      Invoke-Phone "run-as $pkg mv $ext $r/bundle-$(Get-Date -Format yyyyMMddHHmmssfff)"
      Invoke-Phone "run-as $pkg mv $r/owned-bundle $r/last-test-ended"
    }
  }
}
function Test-Condition {
  $health=(Invoke-Phone 'cat /proc/uptime; dumpsys battery|grep temperature;grep ^MemAvailable /proc/meminfo') -split "`n"
  if ($health.Count -lt 3 -or $health[1] -notmatch 'temperature:\s*(\d+)'){throw '无法读取电池温度。'}
  $temperature=[int]$Matches[1]
  $mem=[int](($health[2] -split '\s+')[1])
  if ($temperature -ge 395 -or $mem -lt 530000){throw '温度或可用内存达到实验停止条件。'}
  if ((Invoke-Phone 'dumpsys window displays | grep mCurrentFocus || true') -match 'Not Responding'){throw '前台应用无响应。'}
}
if((Invoke-Phone 'getprop ro.product.model') -ne 'VOG-AL10' -or (Invoke-Phone 'getprop ro.build.version.sdk') -ne '29'){throw '机型或系统不符。'}
$apk=Invoke-Phone "pm path $pkg"
if($apk -notmatch '^package:(/data/app/dev\.idroid\.panel-[A-Za-z0-9_=.~-]+/base.apk)$'){throw '找不到目标 APK。'}
if((Invoke-Phone "sha256sum $($Matches[1])") -notmatch "^$apkHash "){throw 'iDroid 不是本次测试的构建，停止。'}
if(!(Test-PrivateFile 'files/root/sbin/launchd')){throw 'iOS 尚未准备好。'}
if($Mode -eq 'Restore'){Stop-Experiment;Write-Host '实验已关闭。再次从手机打开 iDroid 即为原启动方式。';return}
$tarHash=(Get-Content -Raw -LiteralPath "$PSScriptRoot\local-runtime\stage.sha256").Trim()
if($tarHash -notmatch '^[0-9a-f]{64}$'){throw '运行包校验清单不符。'}
$payload=@(Get-Content -LiteralPath "$PSScriptRoot\local-runtime\payload.sha256")
if($payload.Count -ne 10 -or @($payload | Where-Object {$_ -notmatch '^[0-9a-f]{64}  [a-zA-Z0-9_.-]+(/[a-zA-Z0-9_.-]+)*$' -or $_.Contains('..')}).Count){throw '模块清单不符。'}
if((Get-FileHash $archive).Hash -ne $tarHash -or (Get-FileHash $boot).Hash -ne $argHash){throw '本地模块或参数已变化。'}
if((Test-PrivateFile 'files/ikernel.args') -or (Test-PrivateFile $ext) -or (Test-PrivateFile $keep) -or (Invoke-Phone 'pidof p30host || true')){throw '已有自定义配置或未结束的实验。请先检查，未覆盖。'}
if((Get-PrivateHash $isp) -ne $ispHash){throw '相机文件版本不符。'}
Test-Condition
if($Mode -eq 'Check'){Write-Host '预检通过。机型、系统、已安装 APK、模块、相机文件和启动选项均匹配。未修改手机。'; return}
$tmp="$r/stage.input"
function Send-Verified([string]$File,[string]$Digest){
  $psi=[Diagnostics.ProcessStartInfo]::new($adb)
  $psi.UseShellExecute=$false
  $psi.RedirectStandardInput=$true
  $psi.CreateNoWindow=$true
  foreach($s in @('-s',$serial,'shell','-T',"run-as $pkg sh -c 'cat > $tmp'")){ $psi.ArgumentList.Add($s) }
  $stream=[IO.File]::OpenRead($File)
  try{
    $writer=[Diagnostics.Process]::Start($psi)
    try{$stream.CopyTo($writer.StandardInput.BaseStream)} finally {$writer.StandardInput.Close()}
    $writer.WaitForExit()
    if($writer.ExitCode -ne 0 -or (Get-PrivateHash $tmp) -ne $Digest){throw 'USB 传输校验失败。'}
  }finally{$stream.Dispose()}
}
Write-Host '本次启动只用于实验。请保持 USB 连接，按 Q 结束。'
if($Mode -eq 'Direct'){Write-Warning '直显曾触发输入超时，本次仅供故障复现。'}
try {
  Invoke-Phone "run-as $pkg mkdir -p $r"
  Invoke-Phone "run-as $pkg chmod 700 $r"
  Send-Verified $archive $tarHash
  # Android 10 tar may warn about the archive uid. Check each payload against the local manifest.
  Invoke-Phone "run-as $pkg tar -xf $tmp -C $r 2>/dev/null || true"
  foreach($line in $payload){
    if($line -notmatch '^([0-9a-f]{64})  ([-a-zA-Z0-9._/]+)$'){throw '模块清单不符。'}
    $sha=$Matches[1];$name=$Matches[2]
    if((Get-PrivateHash "$r/$name") -ne $sha){throw "手机端模块校验失败 $name"}
  }
  Invoke-Phone "run-as $pkg chmod 700 $r/p30host $r/p30relay $r/libreims_vgpu_compile.so"
  Invoke-Phone "run-as $pkg chmod 600 $r/libreims_vgpu.so $r/libidroid_vulkan.so $r/libvulkan_panfrost.so"
  Send-Verified $boot $argHash
  Invoke-Phone "am force-stop $pkg"
  Start-Sleep -Seconds 1
  $started=$true
  Invoke-Phone "run-as $pkg touch $r/owned-bundle"
  Invoke-Phone "run-as $pkg cp -R $r/assets/gpu/reims-graphics.bundle $ext"
  Invoke-Phone "run-as $pkg chmod 755 $ext $ext/_CodeSignature $ext/reims-graphics"
  Invoke-Phone "run-as $pkg chmod 644 $ext/Info.plist $ext/_CodeSignature/CodeResources $ext/wire-version-3"
  $extra=if($Mode -eq 'Direct'){"--mode 1170x2532 --display $r/p30relay"}elseif($TracePanel){"--trace"}else{''}
  $hostCommand="run-as $pkg env HOME=$r TMPDIR=$r MESA_SHADER_CACHE_DIR=$r M2V_SMALL_FLOOR=1 IDROID_G76_PROBE_384=1 $r/p30host -v --driver $r $extra @dev.idroid.panel.gpu"
  $log=Join-Path $PSScriptRoot 'latest-host'
  $child=Start-Process -FilePath $adb -ArgumentList "-s $serial shell -T $hostCommand" -PassThru -WindowStyle Hidden -RedirectStandardOutput "$log.out" -RedirectStandardError "$log.err"
  for ($i=0;$i -lt 40;$i++) {
    Start-Sleep -Milliseconds 300
    if($child.HasExited){throw 'GPU 主机提前结束。'}
    if(Invoke-Phone 'grep "@dev.idroid.panel.gpu" /proc/net/unix || true'){break}
  }
  if($i -ge 40){throw 'GPU 主机启动超时。'}
  Invoke-Phone "run-as $pkg sh -c 'set -C;cat $tmp > files/ikernel.args'"
  if ((Get-PrivateHash 'files/ikernel.args') -ne $argHash){throw '启动参数校验失败。'}
  Invoke-Phone "am start -W -n $pkg/.MainActivity;for i in `$(seq 1 55);do if pidof libikernel.so >/dev/null;then run-as $pkg mv $isp $keep;break;fi;sleep 0.06;done"
  if(!(Test-PrivateFile $keep)){throw '未隔离实验相机组件。'}
  Restore-Arguments
  Write-Host '已启动。按 Q 结束实验并恢复原启动方式。'
  while(!$child.HasExited){
    Start-Sleep -Seconds 2
    if([Console]::KeyAvailable -and [Console]::ReadKey($true).Key -eq 'Q'){break}
    Test-Condition
    if(!(Invoke-Phone 'pidof libikernel.so || true')){break}
    if(Select-String -Path "$log.err","$log.out" -Pattern 'ERROR_DEVICE_LOST|CPU lock goes on with a command buffer|panic' -Quiet){throw '图形任务异常，结束实验。'}
  }
} finally {
  if($started){Stop-Experiment}
}
