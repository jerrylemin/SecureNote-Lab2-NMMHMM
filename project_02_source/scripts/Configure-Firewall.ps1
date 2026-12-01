param(
    [Parameter(Mandatory = $true)] [string] $Executable,
    [ValidateRange(1024, 65535)] [int] $Port = 8443
)

$ErrorActionPreference = 'Stop'
$program = Get-Item -LiteralPath $Executable
if ($program.PSIsContainer -or $program.Name -ne 'SecureNote.exe') {
    throw 'Select the SecureNote.exe used by this host.'
}
$principal = [Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent())
if (!$principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Run this script from an elevated PowerShell after approving the firewall change.'
}

foreach ($rule in @(
    @{ Kind = 'HTTPS'; Protocol = 'TCP'; Port = $Port },
    @{ Kind = 'Discovery'; Protocol = 'UDP'; Port = 45542 }
)) {
    $name = 'SecureNote-{0}-{1}' -f $rule.Kind, $rule.Port
    $existing = Get-NetFirewallRule -Name $name -ErrorAction SilentlyContinue
    if ($existing) {
        $path = ($existing | Get-NetFirewallApplicationFilter).Program
        $ports = $existing | Get-NetFirewallPortFilter
        $address = ($existing | Get-NetFirewallAddressFilter).RemoteAddress
        if ($existing.Profile -ne 'Private' -or $existing.Direction -ne 'Inbound' -or
             $existing.Action -ne 'Allow' -or $path -ne $program.FullName -or
             $ports.Protocol -ne $rule.Protocol -or $ports.LocalPort -ne $rule.Port -or
             $address -ne 'LocalSubnet') {
            throw "An existing rule named $name has different settings."
        }
        continue
    }
    $properties = @{
        Name = $name; DisplayName = $name; Direction = 'Inbound'; Action = 'Allow'
        Profile = 'Private'; RemoteAddress = 'LocalSubnet'; Program = $program.FullName
        Protocol = $rule.Protocol; LocalPort = $rule.Port
    }
    New-NetFirewallRule @properties | Out-Null
}
