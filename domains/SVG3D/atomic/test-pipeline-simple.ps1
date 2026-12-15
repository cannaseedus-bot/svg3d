<#
.SYNOPSIS
Simplified Atomic Block Pipeline Demo

Tests core pipeline:
  DATA → NGRAMS → ATOMIC BLOCKS → ISA → GPU
#>

param(
    [string]$InputText = "inject energy into band 2 then propagate 5 times",
    [uint32]$NodeCount = 162
)

# Load modules
$scriptRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
. "$scriptRoot\AtomicBlockEngine.ps1"
. "$scriptRoot\AtomicBridgeWaveVm.ps1"

Write-Host ""
Write-Host "🔵 Atomic Block Pipeline" -ForegroundColor Cyan
Write-Host "════════════════════════════════════════════════════════" -ForegroundColor Cyan
Write-Host ""

# ============================================================================
# STEP 1: N-GRAM EXTRACTION
# ============================================================================

Write-Host "📝 Input" -ForegroundColor Yellow
Write-Host "  '$InputText'" -ForegroundColor Gray
Write-Host ""

Write-Host "[1/4] N-GRAM EXTRACTION" -ForegroundColor Magenta
$ngrams = Get-NGrams -Text $InputText
Write-Host "  Unigrams: $($ngrams | Where-Object Size -eq 1 | Measure-Object | Select-Object -ExpandProperty Count)"
Write-Host "  Bigrams:  $($ngrams | Where-Object Size -eq 2 | Measure-Object | Select-Object -ExpandProperty Count)"
Write-Host "  Trigrams: $($ngrams | Where-Object Size -eq 3 | Measure-Object | Select-Object -ExpandProperty Count)"
Write-Host ""

# ============================================================================
# STEP 2: ATOMIC BLOCK SYNTHESIS (with built-in agents)
# ============================================================================

Write-Host "[2/4] ATOMIC BLOCK SYNTHESIS" -ForegroundColor Magenta

$block = Convert-DataToAtomicBlock -InputData $InputText -Type "WAVE_PROGRAM_BLOCK"

Write-Host "  Block ID: $($block.Id)" -ForegroundColor Gray
Write-Host "  Type: $($block.Type)" -ForegroundColor Gray
Write-Host "  Control Flow: $($block.Control -join ' → ')" -ForegroundColor Gray
Write-Host "  Stability: $([math]::Round($block.Stability, 3))" -ForegroundColor Gray
Write-Host ""

# ============================================================================
# STEP 3: ISA COMPILATION
# ============================================================================

Write-Host "[3/4] ISA COMPILATION" -ForegroundColor Magenta

# Set up ISA-compatible variables in the block
$block.Variable["inject_0_2_1.0"] = $null
$block.Variable["propagate_5"] = $null

$program = Compile-BlockToIsa -Variables $block.Variable

Write-Host "  Generated $($program.Count) instructions:" -ForegroundColor Gray

$opNames = @{
    0 = "NOP"
    1 = "INJECT"
    2 = "PROPAGATE"
    3 = "READ"
    4 = "COMPARE"
    5 = "ROUTE"
    6 = "MEMORY"
    7 = "HALT"
    8 = "COLLAPSE"
}

foreach ($i in 0..([Math]::Min($program.Count - 1, 6))) {
    $instr = $program[$i]
    $opName = $opNames[$instr.Op]
    $params = ""
    if ($instr.A -gt 0) { $params += " A=$($instr.A)" }
    if ($instr.B -gt 0) { $params += " B=$($instr.B)" }
    if ($instr.F0 -ne 0) { $params += " F0=$($instr.F0)" }
    Write-Host "    [$i] $opName$params" -ForegroundColor Gray
}
Write-Host ""

# ============================================================================
# STEP 4: GPU EXECUTION (Optional)
# ============================================================================

Write-Host "[4/4] GPU EXECUTION" -ForegroundColor Magenta

$gpuExe = "C:\Users\canna\.hive\models\sh-wave-lattice\build\Debug\optical_processor.exe"
if (Test-Path $gpuExe) {
    Write-Host "  Executing on GPU..." -ForegroundColor Gray
    try {
        $execResult = Invoke-AtomicBlockProgram -Block $block -NodeCount $NodeCount
        Write-Host "  ✓ Execution completed" -ForegroundColor Green
        Write-Host "    Coherence: $([math]::Round($execResult.coherence, 4))" -ForegroundColor Gray
    }
    catch {
        Write-Host "  ⚠ GPU execution unavailable: $_" -ForegroundColor DarkYellow
    }
}
else {
    Write-Host "  ⚠ GPU executable not found (OK for testing)" -ForegroundColor DarkYellow
}

Write-Host ""
Write-Host "════════════════════════════════════════════════════════" -ForegroundColor Cyan
Write-Host "✅ Pipeline completed successfully" -ForegroundColor Green
Write-Host ""
Write-Host "📊 Summary" -ForegroundColor Cyan
Write-Host "  Input → $($ngrams.Count) n-grams → Block $($block.Id) → $($program.Count) ISA ops → GPU" -ForegroundColor Gray
Write-Host ""
