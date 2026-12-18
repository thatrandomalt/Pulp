# Dev loop: close all FL instances, rebuild Pulp, relaunch leader "A" and member "B", both
# auto-connected (skips the Connect button). Server must be running: default ws://localhost:8080,
# or pass -Url / -Password (e.g. -Url wss://my-pulp.fly.dev -Password ...).
#   -Minimized   start both FLs minimized (they don't take over the screen)
#   -NoLocalB    B ignores local copies of samples (PULP_SAMPLE_NOLOCAL): tests sample transfer on one PC
param([string]$Url = "localhost:8080", [string]$Password = "", [switch]$Minimized, [switch]$NoLocalB)
Stop-Process -Name FL64 -Force -ErrorAction SilentlyContinue
Start-Sleep 2
$r = cmd /c "`"$PSScriptRoot\build.bat`" 2>&1"
if ($LASTEXITCODE -ne 0) { $r; exit 1 }
Remove-Item "$env:TEMP\pulp_engine.log" -ErrorAction SilentlyContinue
$exe = "$PSScriptRoot\out\pulp.exe"
$style = if ($Minimized) { "Minimized" } else { "Normal" }
$env:PULP_AUTOCONNECT = $Url; $env:PULP_PASSWORD = $Password
# each its own shared folder and projects folder (one PC: the real shared one would be the same folder for both;
# the test songs' copies stay out of your own projects folder)
$env:PULP_SHARED_DIR = "$env:TEMP\pulp_shared_A"; $env:PULP_PROJECTS_DIR = "$env:TEMP\pulp_projects_A"
$env:PULP_NAME = "A"; Start-Process $exe -WorkingDirectory (Split-Path $exe) -WindowStyle $style
Start-Sleep 12
if ($NoLocalB) { $env:PULP_SAMPLE_NOLOCAL = "1" }
$env:PULP_SHARED_DIR = "$env:TEMP\pulp_shared_B"; $env:PULP_PROJECTS_DIR = "$env:TEMP\pulp_projects_B"
$env:PULP_NAME = "B"; Start-Process $exe -WorkingDirectory (Split-Path $exe) -WindowStyle $style
"build ok, launched A and B -> $Url"
