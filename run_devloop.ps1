# run_devloop.ps1 — invoke devloop.bat in a new console window.
# Claude Code calls this via PowerShell tool to trigger kill+deploy+launch.
# Args are forwarded to devloop.bat (e.g. "build", "nolaunch").

param([string[]]$DevArgs = @())

$root    = "E:\Seamless"
$batArgs = ($DevArgs -join " ").Trim()
$cmd     = if ($batArgs) { "/K `"$root\devloop.bat`" $batArgs" } else { "/K `"$root\devloop.bat`"" }

# Start-Process opens a new visible cmd window. No elevation needed for devloop.
Start-Process -FilePath "cmd.exe" -ArgumentList $cmd -WorkingDirectory $root
Write-Host "[run_devloop] devloop.bat launched in new window."
