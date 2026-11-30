# K10 H1: the game's flows under the Direct3D 12 debug layer with GPU-based validation, every message of the layer listed (the stand-in for the AMD and Intel drivers this PC cannot run).
#
#   powershell -File scripts\debug_layer_flow.ps1 [-Exe <kamata-console.exe>] [-Out <folder>] [-Cases menus-taa,menus-rt-fsr,...] [-TimeoutSeconds 900]
#
# Needs the disc (KAMATA_DISC_FOLDER or KAMATA_DISC_CHD; no default, the script ends with 2 without one) and the Windows optional feature Graphics Tools (the debug layer). The DLAA cases need the DLSS files in KAMATA_DLSS_FOLDER (a developer's own copy;
# nothing of NVIDIA's is in the repository); without them they are skipped and said so. One game process at a time: the cases run one after the other.
#
# Each case runs hidden (no flip on the display) with --gpu-validation (the layer's validation on the GPU timeline: several times slower than --debug) and --debug-report (the layer's errors do not end the run:
# every message is listed when it ends), and prints the distinct messages with how often each came. Exit code 0 when no case has an error, 1 otherwise (a case that did not run to its end counts as one).
param(
  [string]$Exe = (Join-Path $PSScriptRoot '..\local\build\msvc-release\src\host\kamata-console.exe'),
  [string]$Out = (Join-Path $PSScriptRoot '..\local\debug_layer_flow'),
  [string[]]$Cases = @('menus-taa', 'menus-rt-taa', 'menus-rt-fsr', 'menus-rt-dlaa', 'race-rt-fsr', 'race-rt-dlaa'),
  [int]$TimeoutSeconds = 900
)

$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path $Exe).Path
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path
if (-not $env:KAMATA_DISC_FOLDER -and -not $env:KAMATA_DISC_CHD) {
  [Console]::Error.WriteLine('debug_layer_flow: set KAMATA_DISC_FOLDER (the folder of the game disc files) or KAMATA_DISC_CHD (the CHD image); there is no default path.')
  exit 2
}
$dlss = $env:KAMATA_DLSS_FOLDER

# The presses of the scripted walk from the logo through the menus into a race, its pause and its retire (tests/menus_flow_presses.cmake, the same numbers).
function MenusPresses {
  $first = 506
  $p = @('--press', 'start@340', '--press', 'start@380', '--press', 'start@420')
  foreach ($t in 30..1590) { if ($t % 30 -eq 0) { $p += @('--press', "start@$($t + $first)") } }
  $p += @('--press', "right@$(435 + $first)", '--press', 'start@2489', '--press', 'down@2600', '--press', 'down@2620', '--press', 'confirm@2650')
  return $p
}

function ArgumentsOf([string]$case) {
  $common = @('--hidden', '--rate', '240', '--size', '1280x720', '--no-sound', '--no-rumble', '--gpu-validation', '--debug-report')
  $ray = @('--ray-shadows', '--ray-reflections')
  $parts = $case.Split('-')   # <flow>-[rt-]<anti-aliasing>
  $flow = $parts[0]
  $aa = $parts[-1]
  $a = @()
  if ($flow -eq 'menus') { $a += MenusPresses; $a += @('--ticks', '700') } else { $a += @('--race', '--ticks', '300') }
  $a += $common
  if ($parts -contains 'rt') { $a += $ray }
  if ($aa -ne 'taa') { $a += @('--anti-aliasing', $aa, '--dev-anti-aliasing') }
  return $a
}

$failed = $false
foreach ($case in $Cases) {
  if ($case -match 'dlaa$' -and -not ($dlss -and (Test-Path $dlss))) { "$case : SKIPPED (set KAMATA_DLSS_FOLDER to a folder with the DLSS files)"; continue }
  $log = Join-Path $Out "$case.log"
  $sw = [Diagnostics.Stopwatch]::StartNew()
  $proc = Start-Process -FilePath $Exe -ArgumentList (ArgumentsOf $case) -PassThru -NoNewWindow -RedirectStandardOutput "$log.out" -RedirectStandardError "$log.err"
  $finished = $proc.WaitForExit($TimeoutSeconds * 1000)
  if (-not $finished) { $proc.Kill(); "$case : HUNG, killed after $TimeoutSeconds s"; $failed = $true; continue }
  $lines = @(Get-Content "$log.out", "$log.err" -ErrorAction SilentlyContinue)
  Set-Content $log $lines
  $layer = @($lines | Where-Object { $_ -like 'debug layer:*' })
  $summary = $layer | Where-Object { $_ -match '^debug layer: \d+ error\(s\)' } | Select-Object -Last 1
  "{0} : exit {1} in {2} s; {3}" -f $case, $proc.ExitCode, [int]$sw.Elapsed.TotalSeconds, $(if ($summary) { $summary } else { 'no layer summary (the run did not reach its end, or the layer is not installed)' })
  $layer | Where-Object { $_ -notmatch '^debug layer: \d+ error\(s\)' } | Group-Object | Sort-Object Count -Descending | ForEach-Object { "    x{0}  {1}" -f $_.Count, $_.Name.Substring(13) }
  if ($proc.ExitCode -ne 0 -or -not $summary -or $summary -notmatch ' 0 error\(s\)') { $failed = $true }
}
if ($failed) { exit 1 }
