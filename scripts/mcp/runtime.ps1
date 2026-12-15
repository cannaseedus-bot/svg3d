[CmdletBinding()]
param(
    [ValidateSet('start','restart','stop','status','install-autostart','uninstall-autostart','run')]
    [string]$Action = 'restart',
    [int]$Port = 8789,
    [string]$ElevationLog,
    [switch]$OpenBrowser
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$stateDir = Join-Path $root '.runtime'
$dll = Join-Path $root 'artifacts\bin\KuhulAgents\Release\net9.0\KuhulAgents.dll'
$statePath = Join-Path $stateDir 'host.json'
$taskName = 'KNUMATIC-Local-MCP'
if ($env:KUHUL_AGENTS_PORT) { $port = [int]$env:KUHUL_AGENTS_PORT }
$url = "http://127.0.0.1:$port"
New-Item -ItemType Directory -Path $stateDir -Force | Out-Null
if ($ElevationLog) { Start-Transcript -LiteralPath $ElevationLog -Force | Out-Null }

function Test-Administrator {
    $windowsUser = [Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent())
    return $windowsUser.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

function Open-Dashboard {
    $saved = Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
    Start-Process "http://127.0.0.1:$([int]$saved.port)/"
}

function Invoke-ElevatedAction {
    $logPath = Join-Path $stateDir ('elevation-' + [Guid]::NewGuid().ToString('N') + '.log')
    Write-Host "Windows administrator access is needed for '$Action'. Accept the UAC prompt to continue."
    $elevated = Start-Process -FilePath "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -Verb RunAs -WindowStyle Hidden -WorkingDirectory $root -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Action $Action -Port $port -ElevationLog `"$logPath`"" -PassThru
    # Start-Process -Wait also waits for descendants, including the long-lived host.
    $elevated.WaitForExit()
    if ($elevated.ExitCode -eq 0) {
        Write-Host "Completed '$Action'. Details: $logPath"
        if ($OpenBrowser) { Open-Dashboard }
    }
    else { Write-Host "Elevated '$Action' failed. Details: $logPath" }
    return $elevated.ExitCode
}

if ($Action -in @('install-autostart','uninstall-autostart') -and !(Test-Administrator)) {
    exit (Invoke-ElevatedAction)
}

function Test-HostIdentity($info) {
    foreach ($configuration in @('Release','Debug')) {
        $output = Join-Path $root "artifacts\bin\KuhulAgents\$configuration\net9.0"
        if ($info.ExecutablePath -eq (Join-Path $output 'KuhulAgents.exe')) { return $true }
        if ($info.ExecutablePath -and [IO.Path]::GetFileName($info.ExecutablePath) -eq 'dotnet.exe' -and $info.CommandLine -and $info.CommandLine.Contains('"' + (Join-Path $output 'KuhulAgents.dll') + '"')) { return $true }
    }
    return $false
}

function Get-OwnedHost {
    if (!(Test-Path -LiteralPath $statePath)) { return $null }
    $saved = Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
    $process = Get-Process -Id $saved.pid -ErrorAction SilentlyContinue
    if (!$process) { return $null }
    try { $started = $process.StartTime.ToUniversalTime().Ticks.ToString() }
    catch [System.ComponentModel.Win32Exception] { throw [UnauthorizedAccessException]::new('Cannot inspect the managed process start time.', $_.Exception) }
    if ($started -ne $saved.started) { return $null }
    $info = Get-CimInstance Win32_Process -Filter "ProcessId = $($process.Id)"
    if ($info -and (!$info.ExecutablePath -or !$info.CommandLine)) {
        throw [UnauthorizedAccessException]::new('Windows hid the managed process identity; administrator inspection is required.')
    }
    if (!(Test-HostIdentity $info)) {
        throw 'PID identity could not be verified; refusing to control this process.'
    }
    return $process
}

function Test-Health {
    try {
        if (!$hostProcess -or $hostProcess.HasExited -or (Get-ListenerPids) -notcontains $hostProcess.Id) { return $false }
        return (Invoke-RestMethod "$url/health" -TimeoutSec 2).status -eq 'ok'
    }
    catch { return $false }
}

function Get-ListenerPids {
    # netstat remains available when the NetTCPIP CIM provider is inaccessible.
    foreach ($line in (& netstat.exe -ano -p tcp)) {
        if ($line -match '^\s*TCP\s+\S+:(\d+)\s+\S+\s+LISTENING\s+(\d+)\s*$' -and [int]$Matches[1] -eq $port) {
            [int]$Matches[2]
        }
    }
}

try {
    # File locking also serializes boot and interactive launches across Windows sessions.
    $lock = [IO.File]::Open((Join-Path $stateDir 'host.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
    if ($Action -eq 'uninstall-autostart') {
        Unregister-ScheduledTask -TaskName $taskName -Confirm:$false
        Write-Host 'Boot startup removed. The running host is unchanged.'
        exit 0
    }
    if ($Action -eq 'install-autostart') {
        if (!(Test-Path -LiteralPath $dll)) { throw 'Run start.bat start first to build the host.' }
        $identity = [Security.Principal.WindowsIdentity]::GetCurrent().Name
        $principal = New-ScheduledTaskPrincipal -UserId $identity -LogonType S4U -RunLevel Limited
        $trigger = New-ScheduledTaskTrigger -AtStartup
        $trigger.Delay = 'PT30S'
        $taskAction = New-ScheduledTaskAction -Execute "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -Argument "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Action run -Port $port" -WorkingDirectory $root
        $settings = New-ScheduledTaskSettingsSet -StartWhenAvailable -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit ([TimeSpan]::Zero) -RestartCount 3 -RestartInterval (New-TimeSpan -Minutes 1) -MultipleInstances IgnoreNew
        Register-ScheduledTask -TaskName $taskName -Action $taskAction -Trigger $trigger -Principal $principal -Settings $settings -Description 'Local MCP and REST host; starts at boot without interactive sign-in.' -Force | Out-Null
        Write-Host "Installed boot task $taskName for $identity (30 second delay)."
        exit 0
    }
    $hostProcess = Get-OwnedHost
    if (!$hostProcess -and $Action -eq 'restart') {
        $existing = @(Get-ListenerPids | Select-Object -Unique)
        if ($existing.Count -eq 1) {
            $info = Get-CimInstance Win32_Process -Filter "ProcessId = $($existing[0])"
            if (Test-HostIdentity $info) {
                $hostProcess = Get-Process -Id $existing[0]
                @{ pid = $hostProcess.Id; started = $hostProcess.StartTime.ToUniversalTime().Ticks.ToString(); port = $port } | ConvertTo-Json | Set-Content -LiteralPath $statePath
                Write-Host "Adopted verified repository host PID $($hostProcess.Id)."
            }
        }
    }
    if ($hostProcess) {
        $saved = Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
        $port = [int]$saved.port
        $url = "http://127.0.0.1:$port"
    }
    if ($Action -eq 'status') {
        if (!$hostProcess) { Write-Host 'Host stopped (no verified managed PID).'; exit 1 }
        Write-Host "Host PID $($hostProcess.Id); healthy: $(Test-Health); $url"
        if (!(Test-Health)) { exit 1 }
        exit 0
    }
    if ($Action -in @('restart','stop') -and $hostProcess) {
        # Kill only the verified host and its on-demand GPU subprocesses.
        & taskkill.exe /PID $hostProcess.Id /T /F | Out-Null
        if ($LASTEXITCODE -ne 0) { throw 'Unable to stop the managed host.' }
        $hostProcess.WaitForExit()
        $hostProcess = $null
    }
    if ($Action -eq 'stop') {
        Remove-Item -LiteralPath $statePath -Force -ErrorAction SilentlyContinue
        Write-Host 'Host stopped.'
        exit 0
    }
    if (!$hostProcess) {
        $listener = @(Get-ListenerPids)
        if ($listener) { throw "Port $port is occupied by an unmanaged process. Stop that launcher first." }
        $dotnet = (Get-Command dotnet.exe -ErrorAction Stop).Source
        if (!(Test-Path -LiteralPath $dll)) {
            & $dotnet build (Join-Path $root 'samples\KuhulAgents\KuhulAgents.csproj') -c Release --nologo
            if ($LASTEXITCODE -ne 0) { throw 'Host build failed.' }
        }
        $env:MCP_HOME = $root
        $env:KUHUL_AGENTS_PORT = "$port"
        $hostProcess = Start-Process -FilePath $dotnet -ArgumentList ('"' + $dll + '"') -WorkingDirectory $root -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $stateDir 'host.stdout.log') -RedirectStandardError (Join-Path $stateDir 'host.stderr.log')
        @{ pid = $hostProcess.Id; started = $hostProcess.StartTime.ToUniversalTime().Ticks.ToString(); port = $port } | ConvertTo-Json | Set-Content -LiteralPath $statePath
        $ready = $false
        for ($attempt = 0; $attempt -lt 30; $attempt++) {
            if ($hostProcess.HasExited) { throw "Host exited. See $stateDir\host.stderr.log" }
            if (Test-Health) { $ready = $true; break }
            Start-Sleep -Seconds 1
        }
        if (!$ready) { throw "Host health check timed out. See $stateDir logs; PID retained for stop/restart." }
    }
    if (!(Test-Health)) { throw 'Managed host is unhealthy; use start.bat restart.' }
    Write-Host "Host ready: PID $($hostProcess.Id); REST $url/api; MCP $url/mcp"
    $lock.Dispose()
    $lock = $null
    if ($OpenBrowser) { Open-Dashboard }
    if ($Action -eq 'run') {
        # Keep the boot task active. Explicit stop/restart must not respawn it.
        $hostProcess.WaitForExit()
    }
} catch {
    if ($_.Exception -is [UnauthorizedAccessException] -and !(Test-Administrator) -and $Action -ne 'run') {
        # Release the lock before retrying. The elevated invocation verifies identity again.
        if ($lock) { $lock.Dispose(); $lock = $null }
        try { exit (Invoke-ElevatedAction) }
        catch { Write-Error "Administrator approval failed or was cancelled: $_" -ErrorAction Continue; exit 1 }
    }
    Write-Error $_ -ErrorAction Continue
    exit 1
} finally {
    if ($lock) { $lock.Dispose() }
}
