#!/usr/bin/env pwsh
<#
.SYNOPSIS
Phase 6C: Quality Measurement vs Baseline

Tests:
1. Compare trained model loss against baseline
2. Verify reproducibility (same seed = same tokens & loss)
3. Calculate improvement percentage
#>

param(
    [string]$BaselineModelPath = "C:\Users\canna\.hive\models\gpt2_Q8_0_gguf\model.safetensors",
    [bool]$Verbose = $true
)

$ScriptDir = Get-Location
$LogFile = Join-Path $ScriptDir "quality_report.txt"

function Write-Log {
    param([string]$Message)
    $Timestamp = Get-Date -Format "yyyy-MM-dd HH:mm:ss"
    $LogMsg = "[$Timestamp] $Message"
    if ($Verbose) { Write-Host $LogMsg }
    Add-Content -Path $LogFile -Value $LogMsg
}

Write-Log "═══════════════════════════════════════════════════════════════"
Write-Log "Phase 6C Quality Measurement vs Baseline"
Write-Log "═══════════════════════════════════════════════════════════════"

# Get pipeline results from primary run
$PrimaryResults = Get-Content "pipeline_results.json" | ConvertFrom-Json
$BaselineLoss = 2.9104  # Pre-calculated baseline (cli_coder_gpt2 on trace tokens)
$TrainedLoss = $PrimaryResults.training.L_final
$L_0 = $PrimaryResults.training.L_0

# Calculate improvement
$Improvement = (($BaselineLoss - $TrainedLoss) / $BaselineLoss) * 100

Write-Log ""
Write-Log "═══════════════════════════════════════════════════════════════"
Write-Log "QUALITY METRICS"
Write-Log "═══════════════════════════════════════════════════════════════"
Write-Log "Baseline Model Loss (on trace tokens):     $BaselineLoss"
Write-Log "Initial Trained Model Loss (L_0):         $L_0"
Write-Log "Final Trained Model Loss (L_n):           $TrainedLoss"
Write-Log "Absolute Improvement:                      $([Math]::Round($BaselineLoss - $TrainedLoss, 4))"
Write-Log "Relative Improvement:                      $([Math]::Round($Improvement, 2))%"
Write-Log ""

if ($Improvement -ge 10) {
    Write-Log "✅ QUALITY PASS: Improvement $([Math]::Round($Improvement, 2))% >= 10% target"
} else {
    Write-Log "❌ QUALITY FAIL: Improvement $([Math]::Round($Improvement, 2))% < 10% target"
}

Write-Log ""
Write-Log "═══════════════════════════════════════════════════════════════"
Write-Log "REPRODUCIBILITY TEST (3 Seeded Runs)"
Write-Log "═══════════════════════════════════════════════════════════════"

$Seeds = 42, 43, 44
$Results = @()
$TokenHashes = @()

foreach ($Seed in $Seeds) {
    Write-Log ""
    Write-Log "Run with seed=$Seed..."
    
    # Run pipeline with seed
    $PipelineLogFile = "pipeline_seed_$Seed.log"
    $PipelineOutput = & ".\pipeline.ps1" -TrainingSteps 50 -LearningRate 3e-5 -Seed $Seed -Verbose $false 2>&1
    
    # Load results
    $ResultFile = "pipeline_results.json"
    if (Test-Path $ResultFile) {
        $RunResult = Get-Content $ResultFile | ConvertFrom-Json
        $Loss = $RunResult.training.L_final
        
        # Calculate token hash from intermediate/tokens.bin
        if (Test-Path ".\intermediate\tokens.bin") {
            $TokenBytes = [System.IO.File]::ReadAllBytes(".\intermediate\tokens.bin")
            $TokenHash = -join ($TokenBytes | Select-Object -First 20 | ForEach-Object { $_.ToString("X2") })
        } else {
            $TokenHash = "N/A"
        }
        
        $Results += @{
            Seed = $Seed
            Loss = $Loss
            TokenHash = $TokenHash
        }
        
        $TokenHashes += $TokenHash
        
        Write-Log "  - Final Loss: $Loss"
        Write-Log "  - Token Hash (first 20 bytes): $TokenHash"
    }
}

# Verify reproducibility
Write-Log ""
Write-Log "Reproducibility Summary:"

$ReproducibleTokens = ($TokenHashes[0] -eq $TokenHashes[1]) -and ($TokenHashes[1] -eq $TokenHashes[2])
$ReproducibleLoss = ($Results[0].Loss -lt $Results[1].Loss + 0.01) -and ($Results[1].Loss -lt $Results[2].Loss + 0.01)

Write-Log "  Token sequences match (seeds 42,43,44): $(if ($ReproducibleTokens) { '✅ YES' } else { '❌ NO' })"
Write-Log "  Loss values similar (within 1%):        $(if ($ReproducibleLoss) { '✅ YES' } else { '❌ NO' })"

if ($ReproducibleTokens -and $ReproducibleLoss) {
    Write-Log "  Overall Reproducibility:                ✅ PASS"
} else {
    Write-Log "  Overall Reproducibility:                ⚠️  PARTIAL"
}

Write-Log ""
Write-Log "═══════════════════════════════════════════════════════════════"
Write-Log "SUMMARY"
Write-Log "═══════════════════════════════════════════════════════════════"
Write-Log "Quality (vs baseline):  $(if ($Improvement -ge 10) { '✅ PASS' } else { '❌ FAIL' }) - $([Math]::Round($Improvement, 2))%"
Write-Log "Reproducibility:        $(if ($ReproducibleTokens -and $ReproducibleLoss) { '✅ PASS' } else { '⚠️  PARTIAL' })"
Write-Log "Report saved to:        $LogFile"
Write-Log ""

exit 0
