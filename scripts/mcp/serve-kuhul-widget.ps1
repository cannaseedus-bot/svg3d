param(
    [int]$Port = 8791
)

$widgetRoot = 'C:\Users\canna\.kuhul_V3\Kuhul-3D\sh-wave-lattice\viewer'
if (-not (Test-Path -LiteralPath $widgetRoot)) {
    throw "Widget directory not found: $widgetRoot"
}

Set-Location -LiteralPath $widgetRoot
Write-Host "Kuhul widget: http://127.0.0.1:$Port/index.html"
python "$PSScriptRoot/widget_host.py" --port $Port
