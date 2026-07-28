# Tail PC1 + PC2 Seamless logs in parallel and dump merged-by-time view.
# Reads PC2_GAME_SHARE / PC2_USER / PC2_PASS / PC1_GAME_DIR from local.env.bat.
#
# Usage:
#   .\tools\tail_logs.ps1                  # one-shot, last 40 lines per side
#   .\tools\tail_logs.ps1 -Tail 100        # last 100 lines per side
#   .\tools\tail_logs.ps1 -Watch           # poll every 2s, print only new lines
#   .\tools\tail_logs.ps1 -Watch -Filter NET   # only matching lines

param(
    [int]$Tail = 40,
    [switch]$Watch,
    [int]$IntervalSec = 2,
    [string]$Filter = ''
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$envBat = Join-Path $root 'local.env.bat'
if (-not (Test-Path $envBat)) {
    Write-Error "Missing $envBat"
    exit 1
}

$cfg = @{}
Get-Content $envBat | ForEach-Object {
    if ($_ -match '^\s*set\s+"?([A-Z0-9_]+)=([^"]*)"?\s*$') {
        $cfg[$Matches[1]] = $Matches[2]
    }
}
# Expand %VAR% references (cmd-style). Two passes is enough for our refs.
for ($pass = 0; $pass -lt 3; $pass++) {
    foreach ($key in @($cfg.Keys)) {
        $val = $cfg[$key]
        if ($val -notmatch '%[A-Z0-9_]+%') { continue }
        $cfg[$key] = [regex]::Replace($val, '%([A-Z0-9_]+)%', {
            param($m)
            $r = $m.Groups[1].Value
            if ($cfg.ContainsKey($r)) { $cfg[$r] } else { $m.Value }
        })
    }
}

$pc1Log = Join-Path $cfg.PC1_GAME_DIR 'ds2_seamless_coop.log'
$pc2Share = $cfg.PC2_GAME_SHARE
$pc2User = $cfg.PC2_USER
$pc2Pass = $cfg.PC2_PASS

# Y:, deliberately not Z:. Every deploy/sentinel script (devloop, deploypc2_joiner,
# killpc2, launchpc2, killagentpc2, restartpc2_agent, mappc2) uses Z: and each one
# begins by force-deleting it. Watching logs while cycling the loop is the whole point
# of this script, so sharing the letter meant the two sides yanked each other's mount
# mid-operation.
$pc2Drive = 'Y:'
$pc2LogPath = "$pc2Drive\ds2_seamless_coop.log"

function Mount-Pc2 {
    cmd /c "net use $pc2Drive /delete /y >nul 2>&1"
    & net use $pc2Drive $pc2Share "/user:$pc2User" $pc2Pass /persistent:no 2>&1 | Out-Null
}
function Dismount-Pc2 {
    cmd /c "net use $pc2Drive /delete /y >nul 2>&1"
}

# Alias to keep readable call sites; Dismount-Pc2 is the canonical name.
Set-Alias Unmount-Pc2 Dismount-Pc2 -Scope Script -ErrorAction SilentlyContinue

function Get-MergedLines {
    param([int]$NLines)
    $pc1Lines = @()
    $pc2Lines = @()
    if (Test-Path $pc1Log) {
        $pc1Lines = Get-Content $pc1Log -Tail $NLines | ForEach-Object { "PC1 | $_" }
    }
    Mount-Pc2
    try {
        $pc2Path = $pc2LogPath
        if (Test-Path $pc2Path) {
            $pc2Lines = Get-Content $pc2Path -Tail $NLines | ForEach-Object { "PC2 | $_" }
        }
    } finally {
        Dismount-Pc2
    }
    $merged = @($pc1Lines + $pc2Lines) | Sort-Object {
        if ($_ -match '\[(\d{2}:\d{2}:\d{2})\]') { $Matches[1] } else { '00:00:00' }
    }
    if ($Filter) {
        $merged = $merged | Where-Object { $_ -match $Filter }
    }
    return $merged
}

if (-not $Watch) {
    Get-MergedLines -NLines $Tail
    exit 0
}

Write-Host "[tail_logs] watching PC1+PC2, interval=${IntervalSec}s, filter='$Filter' (Ctrl+C to stop)"
$lastPc1Size = 0
$lastPc2Size = 0
while ($true) {
    try {
        $newLines = @()
        if (Test-Path $pc1Log) {
            $size = (Get-Item $pc1Log).Length
            # devloop truncates both logs each cycle; without this reset the saved offset
            # stays past EOF and new output is silently dropped until the log regrows.
            if ($size -lt $lastPc1Size) { $lastPc1Size = 0 }
            if ($size -gt $lastPc1Size) {
                $stream = [System.IO.File]::Open($pc1Log, 'Open', 'Read', 'ReadWrite')
                try {
                    $stream.Seek($lastPc1Size, 'Begin') | Out-Null
                    $reader = New-Object System.IO.StreamReader($stream)
                    while (-not $reader.EndOfStream) {
                        $line = $reader.ReadLine()
                        if ($line) { $newLines += "PC1 | $line" }
                    }
                } finally { $stream.Close() }
                $lastPc1Size = $size
            }
        }
        Mount-Pc2
        try {
            $pc2Path = $pc2LogPath
            if (Test-Path $pc2Path) {
                $size = (Get-Item $pc2Path).Length
                if ($size -lt $lastPc2Size) { $lastPc2Size = 0 }
                if ($size -gt $lastPc2Size) {
                    $bytes = [System.IO.File]::ReadAllBytes($pc2Path)
                    $newSlice = $bytes[$lastPc2Size..($size - 1)]
                    $newText = [System.Text.Encoding]::UTF8.GetString($newSlice)
                    foreach ($line in ($newText -split "`r?`n")) {
                        if ($line) { $newLines += "PC2 | $line" }
                    }
                    $lastPc2Size = $size
                }
            }
        } finally { Dismount-Pc2 }

        if ($newLines.Count -gt 0) {
            $sorted = $newLines | Sort-Object {
                if ($_ -match '\[(\d{2}:\d{2}:\d{2})\]') { $Matches[1] } else { '99:99:99' }
            }
            foreach ($line in $sorted) {
                if (-not $Filter -or $line -match $Filter) {
                    Write-Output $line
                }
            }
        }
    } catch {
        Write-Warning "tail_logs error: $($_.Exception.Message)"
    }
    Start-Sleep -Seconds $IntervalSec
}
