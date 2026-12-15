[CmdletBinding()]
param([ValidateSet('start','restart','stop','status','list')][string]$Action='status')
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$uriRuntimeRoot=Join-Path (Split-Path $root -Parent) '.URI-RUNTIME'
$micronautRoot=Join-Path (Split-Path $root -Parent) '.micronaut_daemon'
$stateDir=Join-Path $root '.runtime\daemons'
$statePath=Join-Path $stateDir 'json-runtime.json'
$micronautStatePath=Join-Path $stateDir 'micronaut-aiml.json'
$runtimeExe=Join-Path $uriRuntimeRoot 'build\Debug\json-runtime.exe'
$runtimeManifest=Join-Path $uriRuntimeRoot 'manifest.json'
$micronautExe=Join-Path $micronautRoot 'bin\ai-mu\eliza-µ.exe'
$micronautCorpus=Join-Path $micronautRoot 'build\alice.aiml.gguf'
$daemonRegistry=Get-Content -LiteralPath (Join-Path $root 'daemons\registry.json') -Raw | ConvertFrom-Json
try { $micronautEndpoint=[Uri]$daemonRegistry.daemons.'micronaut-aiml'.rest_base } catch { throw 'daemons/registry.json must declare a valid Micronaut rest_base.' }
if ($micronautEndpoint.Scheme -ne 'http' -or $micronautEndpoint.Host -notin @('127.0.0.1','localhost') -or $micronautEndpoint.Port -lt 1 -or $micronautEndpoint.Port -gt 65535) { throw 'Micronaut rest_base must be a valid loopback HTTP endpoint.' }
$micronautHost=$micronautEndpoint.Host
$micronautPort=$micronautEndpoint.Port
$micronautUrl=$micronautEndpoint.GetLeftPart([System.UriPartial]::Authority)
$runtimeConfig=Get-Content -LiteralPath $runtimeManifest -Raw | ConvertFrom-Json
$runtimeHost=[string]$runtimeConfig.'@server'.host
if (!$runtimeHost) { $runtimeHost='127.0.0.1' }
$runtimePort=[int]$runtimeConfig.'@server'.port
if ($runtimeHost -notin @('127.0.0.1','localhost') -or $runtimePort -lt 1 -or $runtimePort -gt 65535) { throw 'URI-RUNTIME manifest must declare a valid loopback host and port.' }
$runtimeUrl="http://${runtimeHost}:${runtimePort}"
$hostScript=Join-Path $root 'scripts\runtime.ps1'
New-Item -ItemType Directory -Path $stateDir -Force | Out-Null

function Get-ManagedRuntime {
    if (!(Test-Path -LiteralPath $statePath)) { return $null }
    $saved=Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
    $proc=Get-Process -Id ([int]$saved.pid) -ErrorAction SilentlyContinue
    if (!$proc) { return $null }
    if ($proc.StartTime.ToUniversalTime().Ticks.ToString() -ne [string]$saved.started) { return $null }
    $info=Get-CimInstance Win32_Process -Filter "ProcessId = $($saved.pid)"
    if (!$info -or !$info.ExecutablePath -or !$info.CommandLine -or
        $info.ExecutablePath -ne $runtimeExe -or !$info.CommandLine.Contains($runtimeManifest)) {
        throw 'Saved runtime PID does not match bin/json-runtime.exe and its manifest; refusing to control it.'
    }
    return $proc
}

function Test-RuntimeHealth {
    try { $health=Invoke-RestMethod -Uri "$runtimeUrl/api/health" -TimeoutSec 2; return $true }
    catch { return $false }
}

function Test-RuntimePort {
    $client=[System.Net.Sockets.TcpClient]::new()
    try {
        $connect=$client.ConnectAsync($runtimeHost,$runtimePort)
        return $connect.Wait(500) -and $client.Connected
    } catch { return $false }
    finally { $client.Dispose() }
}

function Get-ManagedMicronaut {
    if (!(Test-Path -LiteralPath $micronautStatePath)) { return $null }
    $saved=Get-Content -LiteralPath $micronautStatePath -Raw | ConvertFrom-Json
    $proc=Get-Process -Id ([int]$saved.pid) -ErrorAction SilentlyContinue
    if (!$proc) { return $null }
    if ($proc.StartTime.ToUniversalTime().Ticks.ToString() -ne [string]$saved.started) { return $null }
    $info=Get-CimInstance Win32_Process -Filter "ProcessId = $($saved.pid)"
    if (!$info -or $info.ExecutablePath -ne $micronautExe -or
        !$info.CommandLine.Contains('--http 9879') -or !$info.CommandLine.Contains($micronautCorpus)) {
        throw 'Saved Micronaut PID does not match the configured executable and corpus; refusing to control it.'
    }
    return $proc
}

function Test-MicronautHealth {
    try { $null=Invoke-RestMethod -Uri "$micronautUrl/health" -TimeoutSec 2; return $true }
    catch { return $false }
}

function Test-MicronautPort {
    $client=[System.Net.Sockets.TcpClient]::new()
    try { $connect=$client.ConnectAsync($micronautHost,$micronautPort); return $connect.Wait(500) -and $client.Connected }
    catch { return $false }
    finally { $client.Dispose() }
}

function Start-Micronaut {
    if (!(Test-Path -LiteralPath $micronautExe)) { throw "Micronaut daemon executable not found: $micronautExe" }
    if (!(Test-Path -LiteralPath $micronautCorpus)) { throw "Micronaut AIML corpus not found: $micronautCorpus" }
    if (Get-ManagedMicronaut) { if (Test-MicronautHealth) { Write-Host 'Micronaut AIML daemon already healthy.'; return }; throw 'Managed Micronaut daemon is unhealthy; restart it.' }
    if (Test-MicronautPort) { throw "Port $micronautPort is occupied; refusing to adopt or stop an unmanaged Micronaut daemon." }
    $stdout=Join-Path $stateDir 'micronaut-aiml.stdout.log'
    $stderr=Join-Path $stateDir 'micronaut-aiml.stderr.log'
    $proc=Start-Process -FilePath $micronautExe -ArgumentList @('--aiml-corpus', $micronautCorpus, '--http', [string]$micronautPort) -WorkingDirectory (Join-Path $micronautRoot 'bin\ai-mu') -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    @{pid=$proc.Id;started=$proc.StartTime.ToUniversalTime().Ticks.ToString();executable=$micronautExe;corpus=$micronautCorpus;port=$micronautPort;endpoint=$micronautUrl} | ConvertTo-Json | Set-Content -LiteralPath $micronautStatePath
    for ($i=0;$i -lt 20;$i++) {
        if ($proc.HasExited) { throw "Micronaut daemon exited; see $stderr" }
        if (Test-MicronautHealth) { Write-Host "Micronaut AIML daemon ready (PID $($proc.Id), $micronautUrl)."; return }
        Start-Sleep -Milliseconds 500
    }
    throw "Micronaut daemon health timed out; see $stderr."
}

function Stop-Micronaut {
    $proc=Get-ManagedMicronaut
    if (!$proc) { Write-Host 'No managed Micronaut AIML daemon is running.'; return }
    Stop-Process -Id $proc.Id
    Wait-Process -Id $proc.Id -Timeout 10 -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $micronautStatePath -Force -ErrorAction SilentlyContinue
    Write-Host 'Stopped managed Micronaut AIML daemon.'
}

function Start-Runtime {
    if (Get-ManagedRuntime) { if (Test-RuntimeHealth) { Write-Host 'json-runtime.exe already healthy.'; return }; throw 'Managed JSON runtime is unhealthy; restart it.' }
    if (Test-RuntimePort) { throw "Port $runtimePort is already occupied; refusing to adopt or stop an unmanaged runtime." }
    $proc=Start-Process -FilePath $runtimeExe -ArgumentList @('--manifest', $runtimeManifest) -WorkingDirectory $uriRuntimeRoot -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $stateDir 'json-runtime.stdout.log') -RedirectStandardError (Join-Path $stateDir 'json-runtime.stderr.log')
    @{pid=$proc.Id;started=$proc.StartTime.ToUniversalTime().Ticks.ToString();executable=$runtimeExe;manifest=$runtimeManifest;port=$runtimePort;endpoint=$runtimeUrl} | ConvertTo-Json | Set-Content -LiteralPath $statePath
    for ($i=0;$i -lt 20;$i++) {
        if ($proc.HasExited) { throw "JSON runtime exited; see $(Join-Path $stateDir 'json-runtime.stderr.log')" }
        if (Test-RuntimeHealth) { Write-Host "json-runtime.exe ready (PID $($proc.Id), $runtimeUrl)."; return }
        Start-Sleep -Milliseconds 500
    }
    throw "JSON runtime health timed out; see $stateDir logs."
}

function Stop-Runtime {
    $proc=Get-ManagedRuntime
    if (!$proc) { Write-Host 'No managed json-runtime.exe is running.'; return }
    Stop-Process -Id $proc.Id
    Wait-Process -Id $proc.Id -Timeout 10 -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $statePath -Force -ErrorAction SilentlyContinue
    Write-Host 'Stopped managed json-runtime.exe.'
}

function Show-Status {
    $hostState='unavailable'
    try { $hostHealth=Invoke-RestMethod -Uri 'http://127.0.0.1:8789/health' -TimeoutSec 2; $hostState=$hostHealth.status } catch {}
    $runtimeState=if ((Get-ManagedRuntime) -and (Test-RuntimeHealth)) {'healthy'} else {'unavailable'}
    $micronautState=if ((Get-ManagedMicronaut) -and (Test-MicronautHealth)) {'healthy'} else {'unavailable'}
    Write-Host "json-runtime.exe: $runtimeState ($runtimeUrl)"
    Write-Host "Micronaut AIML daemon: $micronautState ($micronautUrl)"
    Write-Host "KuhulAgents MCP host: $hostState (http://127.0.0.1:8789)"
    Write-Host 'Logical daemons: sandbox, typescript-compiler, python-compiler, csharp-compiler (routes hosted by the MCP host)'
}

try {
    switch ($Action) {
        'list' { Get-Content -LiteralPath (Join-Path $root 'daemons\registry.json') -Raw; break }
        'status' { Show-Status; break }
        'stop' { Stop-Runtime; Stop-Micronaut; & $hostScript -Action stop; break }
        'start' { & $hostScript -Action start; if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }; Start-Runtime; Start-Micronaut; Show-Status; break }
        'restart' { Stop-Runtime; Stop-Micronaut; & $hostScript -Action restart; if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }; Start-Runtime; Start-Micronaut; Show-Status; break }
    }
} catch { Write-Error $_; exit 1 }
