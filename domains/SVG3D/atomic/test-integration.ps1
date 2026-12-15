<#
.SYNOPSIS
Integration test for Atomic Block Engine

Validates:
  ✓ N-gram extraction
  ✓ Atomic block creation
  ✓ ISA compilation
  ✓ Block persistence (JSONL)
  ✓ SCXQ2 compression
#>

param(
    [string]$TestOutput = ".\test-results.json"
)

$scriptRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
. "$scriptRoot\AtomicBlockEngine.ps1"
. "$scriptRoot\AtomicBridgeWaveVm.ps1"

Write-Host ""
Write-Host "🧪 ATOMIC BLOCK INTEGRATION TEST" -ForegroundColor Cyan
Write-Host "════════════════════════════════════════════════════════" -ForegroundColor Cyan
Write-Host ""

$results = @{
    timestamp = Get-Date -Format "o"
    tests = @()
}

# TEST 1: N-GRAM EXTRACTION
Write-Host "[TEST 1] N-Gram Extraction" -ForegroundColor Yellow
try {
    $text = "inject propagate collapse"
    $ngrams = Get-NGrams -Text $text
    
    $pass = $ngrams.Count -gt 0 -and ($ngrams | Where-Object Size -eq 1 | Measure-Object).Count -eq 3
    
    if ($pass) {
        Write-Host "  ✓ PASS: Generated $($ngrams.Count) n-grams" -ForegroundColor Green
        $results.tests += @{ name = "ngram_extraction"; status = "pass"; count = $ngrams.Count }
    } else {
        Write-Host "  ✗ FAIL: Expected n-grams, got $($ngrams.Count)" -ForegroundColor Red
        $results.tests += @{ name = "ngram_extraction"; status = "fail"; error = "unexpected count" }
    }
}
catch {
    Write-Host "  ✗ ERROR: $_" -ForegroundColor Red
    $results.tests += @{ name = "ngram_extraction"; status = "error"; error = $_.ToString() }
}

# TEST 2: ATOMIC BLOCK CREATION
Write-Host "[TEST 2] Atomic Block Creation" -ForegroundColor Yellow
try {
    $block = Convert-DataToAtomicBlock -InputData "test data" -Type "TEST_BLOCK"
    
    $pass = $block.Id -and $block.Type -eq "TEST_BLOCK" -and $block.Stability -gt 0
    
    if ($pass) {
        Write-Host "  ✓ PASS: Block created ($($block.Id))" -ForegroundColor Green
        $results.tests += @{ name = "block_creation"; status = "pass"; id = $block.Id }
    } else {
        Write-Host "  ✗ FAIL: Block invalid" -ForegroundColor Red
        $results.tests += @{ name = "block_creation"; status = "fail" }
    }
}
catch {
    Write-Host "  ✗ ERROR: $_" -ForegroundColor Red
    $results.tests += @{ name = "block_creation"; status = "error"; error = $_.ToString() }
}

# TEST 3: ISA COMPILATION
Write-Host "[TEST 3] ISA Compilation" -ForegroundColor Yellow
try {
    $variables = @{
        "inject_0_1_0.5" = $null
        "propagate_3" = $null
    }
    $program = Compile-BlockToIsa -Variables $variables
    
    $pass = $program.Count -eq 4 -and $program[0].Op -eq 1 -and $program[1].Op -eq 2
    
    if ($pass) {
        Write-Host "  ✓ PASS: Compiled to $($program.Count) instructions" -ForegroundColor Green
        $results.tests += @{ name = "isa_compilation"; status = "pass"; instructions = $program.Count }
    } else {
        Write-Host "  ✗ FAIL: Unexpected program structure" -ForegroundColor Red
        $results.tests += @{ name = "isa_compilation"; status = "fail" }
    }
}
catch {
    Write-Host "  ✗ ERROR: $_" -ForegroundColor Red
    $results.tests += @{ name = "isa_compilation"; status = "error"; error = $_.ToString() }
}

# TEST 4: BLOCK SERIALIZATION
Write-Host "[TEST 4] Block Serialization (ToJson)" -ForegroundColor Yellow
try {
    $block = Convert-DataToAtomicBlock -InputData "serialize test" -Type "SERIALIZE_BLOCK"
    $json = $block.ToJson()
    
    $parsed = $json | ConvertFrom-Json
    $pass = $parsed.id -eq $block.Id -and $parsed.type -eq "SERIALIZE_BLOCK"
    
    if ($pass) {
        Write-Host "  ✓ PASS: Block serialized and round-tripped" -ForegroundColor Green
        $results.tests += @{ name = "serialization"; status = "pass"; json_length = $json.Length }
    } else {
        Write-Host "  ✗ FAIL: Round-trip failed" -ForegroundColor Red
        $results.tests += @{ name = "serialization"; status = "fail" }
    }
}
catch {
    Write-Host "  ✗ ERROR: $_" -ForegroundColor Red
    $results.tests += @{ name = "serialization"; status = "error"; error = $_.ToString() }
}

# TEST 5: SCXQ2 COMPRESSION
Write-Host "[TEST 5] SCXQ2 Compression" -ForegroundColor Yellow
try {
    $block = Convert-DataToAtomicBlock -InputData "compress test" -Type "COMPRESS_BLOCK"
    $compressed = Compress-AtomicBlock -Block $block
    $expanded = Expand-AtomicBlock -Compressed $compressed
    
    $pass = $expanded.Id -eq $block.Id -and $expanded.Type -eq $block.Type
    
    if ($pass) {
        Write-Host "  ✓ PASS: Compression cycle successful ($($compressed.Length) bytes)" -ForegroundColor Green
        $results.tests += @{ name = "compression"; status = "pass"; compressed_bytes = $compressed.Length }
    } else {
        Write-Host "  ✗ FAIL: Round-trip mismatch" -ForegroundColor Red
        $results.tests += @{ name = "compression"; status = "fail" }
    }
}
catch {
    Write-Host "  ✗ ERROR: $_" -ForegroundColor Red
    $results.tests += @{ name = "compression"; status = "error"; error = $_.ToString() }
}

# TEST 6: BLOCK STORE
Write-Host "[TEST 6] Block Store Persistence" -ForegroundColor Yellow
try {
    $store = New-AtomicBlockStore -CacheSize 10 -StorePath $env:TEMP
    
    $block1 = Convert-DataToAtomicBlock -InputData "store test 1" -Type "STORE_BLOCK"
    Add-AtomicBlock -Store $store -Block $block1
    
    $retrieved = Get-AtomicBlock -Store $store -Id $block1.Id
    $pass = $retrieved -and $retrieved.Id -eq $block1.Id
    
    if ($pass) {
        Write-Host "  ✓ PASS: Block stored and retrieved" -ForegroundColor Green
        $results.tests += @{ name = "block_store"; status = "pass" }
    } else {
        Write-Host "  ✗ FAIL: Retrieval failed" -ForegroundColor Red
        $results.tests += @{ name = "block_store"; status = "fail" }
    }
}
catch {
    Write-Host "  ✗ ERROR: $_" -ForegroundColor Red
    $results.tests += @{ name = "block_store"; status = "error"; error = $_.ToString() }
}

# ============================================================================
# RESULTS SUMMARY
# ============================================================================

$passed = ($results.tests | Where-Object status -eq "pass" | Measure-Object).Count
$failed = ($results.tests | Where-Object status -eq "fail" | Measure-Object).Count
$errored = ($results.tests | Where-Object status -eq "error" | Measure-Object).Count
$total = $results.tests.Count

Write-Host ""
Write-Host "════════════════════════════════════════════════════════" -ForegroundColor Cyan
Write-Host "📊 TEST RESULTS" -ForegroundColor Cyan
Write-Host ""
Write-Host "  Passed:  $passed/$total" -ForegroundColor Green
Write-Host "  Failed:  $failed/$total" -ForegroundColor $(if ($failed -eq 0) { "Green" } else { "Red" })
Write-Host "  Errored: $errored/$total" -ForegroundColor $(if ($errored -eq 0) { "Green" } else { "Yellow" })
Write-Host ""

if ($passed -eq $total) {
    Write-Host "✅ ALL TESTS PASSED" -ForegroundColor Green
    $results.status = "all_pass"
} else {
    Write-Host "⚠️  SOME TESTS FAILED" -ForegroundColor Yellow
    $results.status = "partial_pass"
}

Write-Host ""

# Save results
$results | ConvertTo-Json | Set-Content -Path $TestOutput -Encoding UTF8
Write-Host "📁 Results saved to: $TestOutput" -ForegroundColor Gray

exit $(if ($passed -eq $total) { 0 } else { 1 })
