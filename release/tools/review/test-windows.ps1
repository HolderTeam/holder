<#
.SYNOPSIS
Build and test on Windows what join.sh put together. WINDOWS.md says what you need.
.DESCRIPTION
  ./test-windows.ps1 [PART...]   without a part: core daemon desktop

  core      Core's tests
  daemon    the daemon's and holderctl's tests
  desktop   the desktop app's tests: windows flash on your screen for a few minutes
  package   after desktop: pack the app, and start it, as GitHub does
  all       all of the above

This runs the PRs' code as you: read a PR from somebody you don't know first.
#>
param([Parameter(ValueFromRemainingArguments)][string[]]$Parts)

$known = 'core', 'daemon', 'desktop', 'package'
if (-not $Parts) { $Parts = 'core', 'daemon', 'desktop' }
if ($Parts -contains 'all') { $Parts = $known }
if ($odd = $Parts | Where-Object { $_ -notin $known }) { Write-Output "Unknown part: $odd"; exit 2 }

$cache = if ($env:XDG_CACHE_HOME) { $env:XDG_CACHE_HOME } else { "$HOME\.cache" }
$base = if ($env:HOLDER_REVIEW_DIR) { $env:HOLDER_REVIEW_DIR } else { "$cache\holder-review" }
$tree = "$base\tree"; $logs = "$base\logs"; $gtk = "$tree\apps\desktop\gtk"
$msys = if ($env:HOLDER_REVIEW_MSYS2) { $env:HOLDER_REVIEW_MSYS2 } else { 'C:\msys64' }
$jobs = if ($env:HOLDER_REVIEW_JOBS) { $env:HOLDER_REVIEW_JOBS } else { $env:NUMBER_OF_PROCESSORS }
if (-not (Test-Path "$base\joined.txt")) { Write-Output 'Run join.sh first, in Git Bash.'; exit 1 }
Get-Content "$base\joined.txt"
$null = New-Item -ItemType Directory -Force $logs
$began = Get-Date
$script:failed = $false

# What this changes in the environment would otherwise stay in your PowerShell window.
$yours = @{}; Get-ChildItem env: | ForEach-Object { $yours[$_.Name] = $_.Value }
function Reset-Environment {
  Get-ChildItem env: | Where-Object { -not $yours.ContainsKey($_.Name) } | ForEach-Object { Remove-Item "env:$($_.Name)" }
  foreach ($name in $yours.Keys) { Set-Item "env:$name" $yours[$name] }
}

# One line for each step, and everything else in its log.
function Step($Name, $Program, $Arguments, $Folder) {
  $start = Get-Date; $log = "$logs\$Name.log"
  $run = Start-Process $Program -ArgumentList $Arguments -WorkingDirectory $Folder -NoNewWindow -PassThru `
    -RedirectStandardOutput $log -RedirectStandardError "$log.err"
  $null = $run.Handle # Without this, there's no exit code.
  $run.WaitForExit()
  Get-Content "$log.err" | Add-Content $log; Remove-Item "$log.err"
  $text = Get-Content $log; $outcome = @()
  if ($found = $text | Select-String 'tests passed, (\d+) tests failed out of (\d+)' | Select-Object -Last 1) {
    $bad, $all = $found.Matches[0].Groups[1, 2].Value
    $skipped = @($text | Select-String '\(Skipped\)').Count
    $outcome += "$($all - $bad - $skipped) passed, $bad failed, $skipped skipped"
  }
  $outcome += $text | Select-String '^(Ok|Fail|Skipped|Timeout):\s+[1-9]\d*' | ForEach-Object { $_.Matches[0].Value -replace '\s+', ' ' }
  if ($warnings = @($text | Select-String 'warning C\d+').Count) { $outcome += "$warnings compiler warnings" }
  $good = $run.ExitCode -eq 0
  Write-Host "$(if ($good) { 'ok    ' } else { 'FAILED' })  $Name  $([int]((Get-Date) - $start).TotalSeconds)s  $($outcome -join ', ')"
  if (-not $good) {
    $script:failed = $true
    python "$PSScriptRoot\review.py" $log | Write-Host
    Write-Host "  Whole log: $log"
  }
  $good
}

function Use-VisualStudio {
  Reset-Environment
  $studio = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
  if (-not $studio) { throw 'No Visual Studio with the C++ tools.' }
  cmd /c "`"$studio\VC\Auxiliary\Build\vcvars64.bat`" >nul 2>&1 && set" | ForEach-Object {
    if ($_ -match '^([^=]+)=(.*)$') { Set-Item "env:$($Matches[1])" $Matches[2] }
  }
  $env:VCPKG_ROOT = if ($yours.VCPKG_ROOT) { $yours.VCPKG_ROOT } else { "$studio\VC\vcpkg" }
}

# Git also looks in HOMEDRIVE and HOMEPATH, so without those the tests would still see your settings.
function Use-EmptyHome {
  $empty = "$base\home"
  if (Test-Path $empty) { Remove-Item -Recurse -Force $empty }
  $null = New-Item -ItemType Directory $empty
  $env:HOME = $env:USERPROFILE = $empty
  $env:HOMEDRIVE = Split-Path -Qualifier $empty; $env:HOMEPATH = Split-Path -NoQualifier $empty
  Remove-Item env:XDG_* -ErrorAction SilentlyContinue
}

function Test-CMake($Name, $Preset) {
  Use-VisualStudio
  $build = "$tree\build-$Name"
  if (-not (Test-Path "$build\build.ninja")) {
    # vcpkg builds the libraries here, which can take an hour the first time.
    if (-not (Step "$Name-configure" cmake "--preset $Preset -B `"$build`"" "$tree\$Name")) { return }
  }
  if (-not (Step "$Name-build" cmake "--build `"$build`" --parallel $jobs" $tree)) { return }
  Use-EmptyHome
  $null = Step $Name ctest "--test-dir `"$build`" --output-on-failure --no-tests=error --parallel 8 --timeout 120" $tree
}

function Use-Msys2 {
  Reset-Environment
  $env:MSYSTEM = 'UCRT64'; $env:CHERE_INVOKING = '1'; $env:MESON_BUILD_TYPE = 'debug'
  Use-EmptyHome
}

# A step of GitHub's Windows desktop job, so that this always does the same.
function Get-DesktopStep($Name) {
  $lines = @(Get-Content "$tree\.github\workflows\desktop-ci.yml")
  $at = ($lines | Select-String -SimpleMatch "- name: $Name" | Select-Object -Last 1).LineNumber
  if (-not $at) { throw "desktop-ci.yml has no step '$Name' any more." }
  while ($lines[$at] -notmatch '^(\s*)run: (.*)$') { $at++ }
  $indent = $Matches[1].Length; $command = $Matches[2]
  if ($command -ne '|') { return $command }
  $script = while (++$at -lt $lines.Count -and ($lines[$at] -notmatch '\S' -or $lines[$at] -match "^\s{$($indent + 1),}")) {
    $lines[$at] -replace "^\s{$($indent + 2)}"
  }
  $script -join "`n"
}

# A computer that goes to sleep makes tests time out. This asks Windows not to, until the script ends.
Add-Type -Namespace Holder -Name Power -MemberDefinition '[DllImport("kernel32.dll")] public static extern uint SetThreadExecutionState(uint flags);'
$null = [Holder.Power]::SetThreadExecutionState([uint32]2147483651)
try {
  if ($Parts -contains 'core') { Test-CMake core windows-vcpkg-debug }
  if ($Parts -contains 'daemon') { Test-CMake daemon windows-vcpkg-tests-debug }
  if ($Parts -contains 'desktop') {
    Use-Msys2
    if (Step desktop-build "$msys\usr\bin\bash.exe" '-lc "./make-win.sh build"' $gtk) {
      $null = Step desktop "$msys\usr\bin\bash.exe" '-lc "./make-win.sh test"' $gtk
    }
  }
  if ($Parts -contains 'package') {
    Use-Msys2
    foreach ($step in @('package', 'Stage desktop artifact'), @('package-smoke', 'Smoke-test staged desktop artifact'),
      @('package-twice', 'Start the packaged app twice')) {
      $name, $title = $step
      $file = "$base\$name.sh"
      [IO.File]::WriteAllText($file, "set -euo pipefail`n$(Get-DesktopStep $title)`n")
      $env:STEP = $file -replace '\\', '/'
      if (-not (Step $name "$msys\usr\bin\bash.exe" '-lc "bash \"$(cygpath -u \"$STEP\")\""' $gtk)) { break }
    }
  }
} finally {
  Reset-Environment
  $null = [Holder.Power]::SetThreadExecutionState([uint32]2147483648)
}
$slept = Get-WinEvent -ErrorAction SilentlyContinue -FilterHashtable @{
  LogName = 'System'; ProviderName = 'Microsoft-Windows-Kernel-Power'; Id = 42, 506; StartTime = $began
}
if ($slept) { "The computer went to sleep at $(($slept.TimeCreated | Sort-Object | ForEach-Object { $_.ToString('HH:mm') }) -join ', '). Run what failed then once more." }
exit [int]$script:failed
