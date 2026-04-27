# ONE-TIME SETUP on PC2.
# Enables WinRM listener and adds firewall rule. Run as administrator
# on PC2. Deploy this file via the SMB game share, then right-click ->
# Run with PowerShell (or open elevated PowerShell and run it).
#
# After this runs successfully, PC1 can use Invoke-Command / CimSession
# to manage PC2 (kill agent, start agent, kill stuck DS2).

$ErrorActionPreference = 'Stop'

$identity = [System.Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object System.Security.Principal.WindowsPrincipal($identity)
if (-not $principal.IsInRole([System.Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Write-Host '[setup_winrm_pc2] Must run as administrator. Right-click PowerShell -> Run as administrator.'
    exit 1
}

Write-Host '[setup_winrm_pc2] Enabling WinRM (this may prompt to set network to Private)...'
Enable-PSRemoting -Force -SkipNetworkProfileCheck | Out-Null

Write-Host '[setup_winrm_pc2] Allowing WinRM through firewall on Private and Domain networks...'
Set-NetFirewallRule -Name 'WINRM-HTTP-In-TCP' -RemoteAddress Any -ErrorAction SilentlyContinue

# Allow Negotiate auth from non-domain peers (NTLM over HTTP, no cert required)
Set-Item WSMan:\localhost\Service\Auth\Negotiate $true -Force
Set-Item WSMan:\localhost\Service\AllowUnencrypted $true -Force

# Allow this user to be remote-managed
Write-Host '[setup_winrm_pc2] Done. PC1 can now connect via:'
Write-Host '    New-CimSession -ComputerName <thishost> -Credential (Get-Credential)'
Write-Host ''
Write-Host 'Note: AllowUnencrypted is on, which means NTLM-auth over plain HTTP.'
Write-Host 'Acceptable for closed LAN only. Do not expose this machine externally.'
exit 0
