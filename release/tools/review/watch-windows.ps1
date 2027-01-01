<#
.SYNOPSIS
Say which programs start and end, and which windows open and close, while you try something.
.DESCRIPTION
  ./watch-windows.ps1 [-Seconds 60] [-Name ollama,llama,holder]

Start this first, then the program you're trying. It shows a console that flashes up for a moment, and what
is still running after Holder has closed or was killed. It only looks.
-Name keeps only programs whose name has one of these in it. Windows are always shown.
#>
param([int]$Seconds = 60, [string[]]$Name)

Add-Type @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
public static class HolderWindows {
  delegate bool Each(IntPtr window, IntPtr unused);
  [DllImport("user32.dll")] static extern bool EnumWindows(Each each, IntPtr unused);
  [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr window);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowText(IntPtr window, StringBuilder text, int length);
  public static Dictionary<string, string> Visible() {
    var found = new Dictionary<string, string>();
    EnumWindows((window, unused) => {
      var text = new StringBuilder(300);
      if (IsWindowVisible(window) && GetWindowText(window, text, 300) > 0) found[window.ToString()] = text.ToString();
      return true;
    }, IntPtr.Zero);
    return found;
  }
}
'@
$Name = $Name -split ',' # With powershell -File, they come as one.
function Get-Programs {
  $found = @{}
  foreach ($process in [Diagnostics.Process]::GetProcesses()) {
    $called = $process.ProcessName
    if (-not $Name -or ($Name | Where-Object { $called -like "*$_*" })) { $found["$($process.Id)"] = $called }
    $process.Dispose()
  }
  $found
}
function Say($What) { "$(Get-Date -Format 'HH:mm:ss.ff')  $What" }

$programs = Get-Programs; $windows = [HolderWindows]::Visible()
$new = @{}
$until = (Get-Date).AddSeconds($Seconds)
Say "Watching for $Seconds seconds."
while ((Get-Date) -lt $until) {
  $now = Get-Programs
  foreach ($id in $now.Keys) { if (-not $programs.ContainsKey($id)) { $new[$id] = $now[$id]; Say "started  $($now[$id]) $id" } }
  foreach ($id in $programs.Keys) { if (-not $now.ContainsKey($id)) { $new.Remove($id); Say "ended    $($programs[$id]) $id" } }
  $open = [HolderWindows]::Visible()
  foreach ($id in $open.Keys) { if (-not $windows.ContainsKey($id)) { Say "opened   `"$($open[$id])`"" } }
  foreach ($id in $windows.Keys) { if (-not $open.ContainsKey($id)) { Say "closed   `"$($windows[$id])`"" } }
  $programs = $now; $windows = $open
  Start-Sleep -Milliseconds 20
}
Say "Started since then, and still running: $(if ($new.Count) { ($new.Keys | ForEach-Object { "$($new[$_]) $_" }) -join ', ' } else { 'nothing' })"
