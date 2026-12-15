param(
    [ValidateSet('catalog','switch')] [string]$Action = 'catalog',
    [Parameter(Mandatory)] [string]$Root,
    [string]$Model,
    [ValidateSet('','coder')] [string]$Tag = '',
    [string]$ResultLog
)
$ErrorActionPreference = 'Stop'
if ($ResultLog) { Start-Transcript -LiteralPath $ResultLog -Force | Out-Null }
$launcher = Join-Path $Root 'micronaut\models.ps1'
$python = if ($env:KUHUL_REGISTRY_PYTHON) { $env:KUHUL_REGISTRY_PYTHON } else { 'python' }
$catalogJson = & $python (Join-Path $PSScriptRoot 'read-model-registry.py') (Join-Path $Root 'micronaut/models.toml') --launcher
if ($LASTEXITCODE -ne 0) { throw 'Invalid model registry.' }
$catalog = $catalogJson | ConvertFrom-Json -AsHashtable
$models = $catalog.models
$binary = $catalog.binary
$settings = $catalog.settings
if ($Action -eq 'catalog') {
    $catalogJson
    exit 0
}
if (!$models.ContainsKey($Model)) { throw 'Model is not in the launcher catalog.' }
if (!(Test-Path -LiteralPath $models[$Model].path)) { throw 'Selected GGUF file is missing.' }
if (!(Test-Path -LiteralPath $binary)) { throw 'llama-server executable is missing.' }
$stateName = if ($Tag) { ".models-state-$Tag.json" } else { '.models-state.json' }
$statePath = Join-Path $Root $stateName
$existingState = if (Test-Path -LiteralPath $statePath) { Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json } else { $null }
function Listener-Pids($portNumber) {
    foreach ($line in (& netstat.exe -ano -p tcp)) {
        if ($line -match '^\s*TCP\s+\S+:(\d+)\s+\S+\s+LISTENING\s+(\d+)\s*$' -and [int]$Matches[1] -eq $portNumber) { [int]$Matches[2] }
    }
}
$targetPort = if ($existingState) { [int]$existingState.port } elseif ($Tag -eq 'coder') { [int]$settings.coder_port } else { [int]$settings.port }
$listeners = @(Listener-Pids $targetPort | Select-Object -Unique)
if ($listeners.Count -eq 1) {
    $existingProcess = Get-CimInstance Win32_Process -Filter "ProcessId = $($listeners[0])"
    $principal = [Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent())
    if ($existingProcess -and !$existingProcess.ExecutablePath -and !$principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
        $log = Join-Path ([IO.Path]::GetTempPath()) ('kuhul-model-switch-' + [Guid]::NewGuid().ToString('N') + '.log')
        $arguments = "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Action switch -Root `"$Root`" -Model `"$Model`" -ResultLog `"$log`""
        if ($Tag) { $arguments += " -Tag $Tag" }
        $elevated = Start-Process -FilePath (Join-Path $PSHOME 'pwsh.exe') -Verb RunAs -WindowStyle Hidden -ArgumentList $arguments -PassThru
        $elevated.WaitForExit()
        if ($elevated.ExitCode -ne 0) { throw "Administrator model switch failed or was cancelled. Details: $log" }
        exit 0
    }
}
$lock = [IO.File]::Open((Join-Path $Root ($stateName + '.lock')), 'OpenOrCreate', 'ReadWrite', 'None')
try {
    $old = if (Test-Path -LiteralPath $statePath) { Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json } else { $null }
    $port = if ($Tag -eq 'coder') { [int]$settings.coder_port } else { [int]$settings.port }
    if ($old) { $port = [int]$old.port }
    $listeners = @(Listener-Pids $port | Select-Object -Unique)
    if ($listeners.Count -gt 1) { throw 'Multiple listeners share the model port; refusing to switch.' }
    if ($listeners.Count -eq 1 -and (!$old -or [int]$old.pid -ne $listeners[0])) {
        $live = Get-CimInstance Win32_Process -Filter "ProcessId = $($listeners[0])"
        if ($live.ExecutablePath -ne $binary -or $live.CommandLine -notmatch '(?:^|\s)-m\s+(?:"([^"]+)"|(\S+))') { throw 'Unmanaged listener identity could not be verified.' }
        $livePath = if ($Matches[1]) { $Matches[1] } else { $Matches[2] }
        $known = @($models.Keys | Where-Object { $models[$_].path -eq $livePath })
        if ($known.Count -ne 1 -or $live.CommandLine -notmatch ('--port\s+' + $port + '(?:\s|$)')) { throw 'Listener model or port is not in the launcher catalog.' }
        $ctx = if ($live.CommandLine -match '--ctx-size\s+(\d+)') { [int]$Matches[1] } else { $models[$known[0]].ctx }
        $grammar = if ($live.CommandLine -match '--grammar-file\s+(?:"([^"]+)"|(\S+))') { [IO.Path]::GetFileNameWithoutExtension(($Matches[1], $Matches[2] | Where-Object { $_ } | Select-Object -First 1)) } else { '' }
        $old = [pscustomobject]@{ model = $known[0]; pid = $live.ProcessId; port = $port; ctx = $ctx; grammar = $grammar; path = $livePath; started_at = $live.CreationDate.ToUniversalTime().ToString('o') }
        if (Test-Path -LiteralPath $statePath) { Copy-Item -LiteralPath $statePath -Destination ($statePath + '.pre-switch') -Force }
        $old | ConvertTo-Json | Set-Content -LiteralPath $statePath -Encoding utf8
        Write-Host "Recovered verified model listener PID $($live.ProcessId)."
    }
    if ($old) {
        $port = [int]$old.port
        $process = Get-CimInstance Win32_Process -Filter "ProcessId = $([int]$old.pid)"
        if ($process) {
            if ($process.ExecutablePath -ne $binary -or !$process.CommandLine -or !$process.CommandLine.Contains([string]$old.path)) {
                throw 'Cannot verify the existing model process. Run the model launcher from an administrator terminal; no process was stopped.'
            }
            $started = [DateTimeOffset]::Parse($old.started_at)
            if ([Math]::Abs(($process.CreationDate.ToUniversalTime() - $started.UtcDateTime).TotalSeconds) -gt 10) { throw 'Stale model PID; refusing to stop it.' }
        }
    }
    foreach ($line in (& netstat.exe -ano -p tcp)) {
        if ($line -match '^\s*TCP\s+\S+:(\d+)\s+\S+\s+LISTENING\s+(\d+)\s*$' -and [int]$Matches[1] -eq $port) {
            if (!$old -or [int]$Matches[2] -ne [int]$old.pid) { throw "Port $port is occupied by an unmanaged process. No process was stopped." }
        }
    }
    $tagArgs = if ($Tag) { @('-Tag', $Tag) } else { @() }
    if ($old) {
        & pwsh.exe -NoProfile -ExecutionPolicy Bypass -File $launcher stop @tagArgs
        if ($LASTEXITCODE -ne 0) { throw 'Model stop failed.' }
    }
    # The canonical launcher remains responsible for arguments, paths, and state files.
    & pwsh.exe -NoProfile -ExecutionPolicy Bypass -File $launcher start $Model -Port $port @tagArgs
    if ($LASTEXITCODE -ne 0) { throw 'Model start failed.' }
    $ready = $false
    for ($attempt = 0; $attempt -lt 90; $attempt++) {
        try {
            $health = Invoke-RestMethod "http://127.0.0.1:$port/health" -TimeoutSec 1
            if ($health.status -eq 'ok') { $ready = $true; break }
        } catch { }
        Start-Sleep -Seconds 1
    }
    if (!$ready) { throw 'Model did not become ready within 90 seconds. Inspect models.ps1 status before retrying.' }
} finally { $lock.Dispose() }
