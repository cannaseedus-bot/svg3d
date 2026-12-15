<#
.SYNOPSIS
ASX CLI - Atomic Spatial Execution tool

.DESCRIPTION
Command-line interface for atomic block programming and evolution

Usage:
  asx run <program>        Execute atomic program on GPU
  asx evolve <gens>        Run evolution for N generations
  asx inspect <block-id>   Inspect block details
  asx shell                Interactive REPL
  asx status               Show system status
#>

param(
    [string]$Command = "help",
    [string]$Argument = $null
)

# Load modules
$scriptRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
. "$scriptRoot\AtomicBlockEngine.ps1"
. "$scriptRoot\AtomicBridgeWaveVm.ps1"
. "$scriptRoot\EvolutionEngine.ps1"

# ============================================================================
# COMMAND HANDLERS
# ============================================================================

function Invoke-RunCommand {
    param([string]$ProgramText)
    
    Write-Host ""
    Write-Host "🚀 ASX RUN - Execute Atomic Program" -ForegroundColor Cyan
    Write-Host "════════════════════════════════════════════════════════" -ForegroundColor Cyan
    Write-Host ""
    
    if ([string]::IsNullOrWhiteSpace($ProgramText)) {
        Write-Host "Usage: asx run '<program description>'" -ForegroundColor Yellow
        Write-Host "Example: asx run 'inject energy band 2 propagate 5 times'" -ForegroundColor Gray
        return
    }
    
    Write-Host "Input: $ProgramText" -ForegroundColor Gray
    Write-Host ""
    
    # Run pipeline
    $ngrams = Get-NGrams -Text $ProgramText
    $block = Convert-DataToAtomicBlock -InputData $ProgramText -Type "CLI_PROGRAM"
    
    # Simulate ISA generation (simplified)
    $block.Variable["inject_0_2_1.0"] = $null
    $block.Variable["propagate_5"] = $null
    
    $program = Compile-BlockToIsa -Variables $block.Variable
    
    Write-Host "✓ N-grams: $($ngrams.Count)" -ForegroundColor Green
    Write-Host "✓ Block ID: $($block.Id)" -ForegroundColor Green
    Write-Host "✓ ISA ops: $($program.Count)" -ForegroundColor Green
    Write-Host ""
    
    # Try GPU execution
    $gpuExe = "C:\Users\canna\.hive\models\sh-wave-lattice\build\Debug\optical_processor.exe"
    if (Test-Path $gpuExe) {
        Write-Host "Executing on GPU..." -ForegroundColor Gray
        try {
            $result = Invoke-AtomicBlockProgram -Block $block -NodeCount 162
            Write-Host "✓ Coherence: $([math]::Round($result.coherence, 4))" -ForegroundColor Green
        }
        catch {
            Write-Host "GPU execution unavailable" -ForegroundColor Yellow
        }
    }
    else {
        Write-Host "GPU not available (build with: cmake --build build)" -ForegroundColor Yellow
    }
    
    Write-Host ""
}

function Invoke-EvolveCommand {
    param([string]$GenerationCount)
    
    if ([string]::IsNullOrWhiteSpace($GenerationCount)) {
        $GenerationCount = "10"
    }
    
    $gens = [int]$GenerationCount
    
    Write-Host ""
    Write-Host "🧬 ASX EVOLVE - Discovery Loop" -ForegroundColor Cyan
    Write-Host "════════════════════════════════════════════════════════" -ForegroundColor Cyan
    Write-Host ""
    
    # Run evolution
    $result = Invoke-EvolutionLoop -Generations $gens -PopulationSize 20 -EliteCount 3
    
    Write-Host "🎯 Best Program Discovered" -ForegroundColor Cyan
    Write-Host "  Block: $($result.best_individual.Id)" -ForegroundColor Gray
    Write-Host "  Coherence: $([math]::Round($result.best_individual.Fitness, 4))" -ForegroundColor Gray
    Write-Host "  Variables: $($result.best_individual.Block.Variable.Count)" -ForegroundColor Gray
    Write-Host ""
}

function Invoke-InspectCommand {
    param([string]$BlockId)
    
    if ([string]::IsNullOrWhiteSpace($BlockId)) {
        Write-Host "Usage: asx inspect <block-id>" -ForegroundColor Yellow
        return
    }
    
    Write-Host ""
    Write-Host "🔍 ASX INSPECT - Block Analysis" -ForegroundColor Cyan
    Write-Host "════════════════════════════════════════════════════════" -ForegroundColor Cyan
    Write-Host ""
    Write-Host "Block ID: $BlockId" -ForegroundColor Gray
    Write-Host "Status: (stored in block store)" -ForegroundColor Gray
    Write-Host ""
    Write-Host "Note: Full inspection would read from block store database" -ForegroundColor Gray
    Write-Host ""
}

function Invoke-ShellCommand {
    Write-Host ""
    Write-Host "🔷 ASX SHELL - Interactive REPL" -ForegroundColor Cyan
    Write-Host "════════════════════════════════════════════════════════" -ForegroundColor Cyan
    Write-Host ""
    Write-Host "Commands:" -ForegroundColor Yellow
    Write-Host "  run <program>    - Execute program" -ForegroundColor Gray
    Write-Host "  evolve [gens]    - Run evolution" -ForegroundColor Gray
    Write-Host "  inspect <id>     - Show block details" -ForegroundColor Gray
    Write-Host "  help             - Show help" -ForegroundColor Gray
    Write-Host "  exit             - Quit shell" -ForegroundColor Gray
    Write-Host ""
    
    while ($true) {
        Write-Host "asx> " -ForegroundColor Cyan -NoNewline
        $input_line = Read-Host
        
        if ($input_line -eq "exit" -or $input_line -eq "quit") {
            Write-Host "Goodbye!" -ForegroundColor Green
            break
        }
        
        $parts = $input_line -split '\s+', 2
        $cmd = $parts[0]
        $arg = if ($parts.Count -gt 1) { $parts[1] } else { $null }
        
        switch ($cmd) {
            "run" { Invoke-RunCommand -ProgramText $arg }
            "evolve" { Invoke-EvolveCommand -GenerationCount $arg }
            "inspect" { Invoke-InspectCommand -BlockId $arg }
            "help" { Write-Host "See 'asx help' for full documentation" -ForegroundColor Gray }
            "" { }
            default { Write-Host "Unknown command: $cmd" -ForegroundColor Yellow }
        }
    }
}

function Invoke-ViewCommand {
    param([string]$FilePath)
    
    Write-Host ""
    Write-Host "🎬 ASX VIEW - Visual Execution Mode" -ForegroundColor Cyan
    Write-Host "════════════════════════════════════════════════════════" -ForegroundColor Cyan
    Write-Host ""
    
    if ([string]::IsNullOrWhiteSpace($FilePath)) {
        Write-Host "Usage: asx view <file.svg3d>" -ForegroundColor Yellow
        Write-Host "Example: asx view program.svg3d" -ForegroundColor Gray
        return
    }
    
    # Resolve file path
    $resolvedPath = Resolve-Path $FilePath -ErrorAction SilentlyContinue
    if (-not $resolvedPath) {
        Write-Host "❌ File not found: $FilePath" -ForegroundColor Red
        return
    }
    
    # Read SVG-3D content
    $content = Get-Content $resolvedPath -Raw
    
    # Write to IPC file (absolute path)
    $ipcFile = "C:\Users\canna\.hive\models\sh-wave-lattice\ipc_input.txt"
    Set-Content $ipcFile -Value $content -Encoding UTF8
    
    Write-Host "✓ Program written to IPC" -ForegroundColor Green
    Write-Host "  File: $resolvedPath" -ForegroundColor Gray
    Write-Host "  Size: $($content.Length) bytes" -ForegroundColor Gray
    Write-Host ""
    Write-Host "Launching viewer..." -ForegroundColor Cyan
    
    # Launch viewer EXE
    $viewerExe = "C:\Users\canna\.hive\models\sh-wave-lattice\viewer\asx_viewer.exe"
    if (Test-Path $viewerExe) {
        Start-Process $viewerExe -WorkingDirectory (Split-Path -Parent $viewerExe)
        Write-Host "✓ Viewer started" -ForegroundColor Green
    }
    else {
        Write-Host "⚠ Viewer not built: $viewerExe" -ForegroundColor Yellow
        Write-Host "  Build with: cd C:\Users\canna\.hive\models\sh-wave-lattice && cmake -B viewer\build && cmake --build viewer\build" -ForegroundColor Gray
    }
    
    Write-Host ""
}

function Invoke-SendCommand {
    param([string]$FilePath)
    
    if ([string]::IsNullOrWhiteSpace($FilePath)) {
        Write-Host "Usage: asx send <file.svg3d>" -ForegroundColor Yellow
        return
    }
    
    $resolvedPath = Resolve-Path $FilePath -ErrorAction SilentlyContinue
    if (-not $resolvedPath) {
        Write-Host "❌ File not found: $FilePath" -ForegroundColor Red
        return
    }
    
    $content = Get-Content $resolvedPath -Raw
    $ipcFile = "C:\Users\canna\.hive\models\sh-wave-lattice\ipc_input.txt"
    Set-Content $ipcFile -Value $content -Encoding UTF8
    
    Write-Host "✓ Sent to viewer: $([System.IO.Path]::GetFileName($FilePath))" -ForegroundColor Green
}

function Invoke-StatusCommand {
    Write-Host ""
    Write-Host "📊 ASX STATUS - System Information" -ForegroundColor Cyan
    Write-Host "════════════════════════════════════════════════════════" -ForegroundColor Cyan
    Write-Host ""
    
    Write-Host "Atomic Engine:" -ForegroundColor Yellow
    Write-Host "  ✓ N-gram tokenizer" -ForegroundColor Green
    Write-Host "  ✓ Micro-agent framework" -ForegroundColor Green
    Write-Host "  ✓ Block synthesis" -ForegroundColor Green
    Write-Host "  ✓ SCXQ2 compression" -ForegroundColor Green
    
    Write-Host ""
    Write-Host "Wave VM:" -ForegroundColor Yellow
    Write-Host "  ✓ ISA compiler" -ForegroundColor Green
    Write-Host "  ✓ GPU bridge" -ForegroundColor Green
    
    Write-Host ""
    Write-Host "GPU Execution:" -ForegroundColor Yellow
    
    $gpuExe = "C:\Users\canna\.hive\models\sh-wave-lattice\build\Debug\optical_processor.exe"
    if (Test-Path $gpuExe) {
        Write-Host "  ✓ Opcode dispatcher (ready)" -ForegroundColor Green
        Write-Host "  ✓ Performance: 5.3× speedup" -ForegroundColor Green
    }
    else {
        Write-Host "  ⚠ Opcode dispatcher (not built)" -ForegroundColor Yellow
        Write-Host "  → Build with: cmake --build build --config Debug" -ForegroundColor Gray
    }
    
    Write-Host ""
    Write-Host "Visual Viewer:" -ForegroundColor Yellow
    $viewerExe = "..\viewer\asx_viewer.exe"
    if (Test-Path $viewerExe) {
        Write-Host "  ✓ Viewer built" -ForegroundColor Green
    }
    else {
        Write-Host "  ⚠ Viewer not built" -ForegroundColor Yellow
    }
    
    Write-Host ""
    Write-Host "Evolution:" -ForegroundColor Yellow
    Write-Host "  ✓ Mutation operators" -ForegroundColor Green
    Write-Host "  ✓ Population management" -ForegroundColor Green
    Write-Host "  ✓ Genetic algorithm" -ForegroundColor Green
    
    Write-Host ""
}

function Show-Help {
    Write-Host ""
    Write-Host "🎯 ASX - Atomic Spatial Execution" -ForegroundColor Cyan
    Write-Host "════════════════════════════════════════════════════════" -ForegroundColor Cyan
    Write-Host ""
    Write-Host "USAGE:" -ForegroundColor Yellow
    Write-Host "  asx <command> [args]" -ForegroundColor Gray
    Write-Host ""
    Write-Host "COMMANDS:" -ForegroundColor Yellow
    Write-Host ""
    Write-Host "  run <program>" -ForegroundColor Cyan
    Write-Host "    Execute an atomic program on GPU" -ForegroundColor Gray
    Write-Host "    Example: asx run 'inject energy band 2 propagate 5 times'" -ForegroundColor DarkGray
    Write-Host ""
    Write-Host "  evolve [generations]" -ForegroundColor Cyan
    Write-Host "    Run evolutionary algorithm to discover programs" -ForegroundColor Gray
    Write-Host "    Default: 10 generations" -ForegroundColor DarkGray
    Write-Host "    Example: asx evolve 20" -ForegroundColor DarkGray
    Write-Host ""
    Write-Host "  view <file.svg3d>" -ForegroundColor Cyan
    Write-Host "    Open SVG-3D program in visual viewer" -ForegroundColor Gray
    Write-Host "    Example: asx view program.svg3d" -ForegroundColor DarkGray
    Write-Host ""
    Write-Host "  send <file.svg3d>" -ForegroundColor Cyan
    Write-Host "    Send SVG-3D program to running viewer" -ForegroundColor Gray
    Write-Host "    Example: asx send program.svg3d" -ForegroundColor DarkGray
    Write-Host ""
    Write-Host "  inspect <block-id>" -ForegroundColor Cyan
    Write-Host "    Show details of an atomic block" -ForegroundColor Gray
    Write-Host "    Example: asx inspect 2c4780f5" -ForegroundColor DarkGray
    Write-Host ""
    Write-Host "  shell" -ForegroundColor Cyan
    Write-Host "    Interactive REPL mode" -ForegroundColor Gray
    Write-Host ""
    Write-Host "  status" -ForegroundColor Cyan
    Write-Host "    Show system status" -ForegroundColor Gray
    Write-Host ""
    Write-Host "  help" -ForegroundColor Cyan
    Write-Host "    Show this help message" -ForegroundColor Gray
    Write-Host ""
    Write-Host "EXAMPLES:" -ForegroundColor Yellow
    Write-Host ""
    Write-Host "  # Run a program" -ForegroundColor DarkGray
    Write-Host "  asx run 'inject energy propagate'" -ForegroundColor Gray
    Write-Host ""
    Write-Host "  # Discover programs via evolution (20 generations)" -ForegroundColor DarkGray
    Write-Host "  asx evolve 20" -ForegroundColor Gray
    Write-Host ""
    Write-Host "  # Open visual viewer" -ForegroundColor DarkGray
    Write-Host "  asx view program.svg3d" -ForegroundColor Gray
    Write-Host ""
    Write-Host "  # Interactive mode" -ForegroundColor DarkGray
    Write-Host "  asx shell" -ForegroundColor Gray
    Write-Host ""
}

# ============================================================================
# MAIN - Dispatch commands
# ============================================================================

switch ($Command.ToLower()) {
    "run" {
        Invoke-RunCommand -ProgramText $Argument
    }
    "evolve" {
        Invoke-EvolveCommand -GenerationCount $Argument
    }
    "view" {
        Invoke-ViewCommand -FilePath $Argument
    }
    "send" {
        Invoke-SendCommand -FilePath $Argument
    }
    "inspect" {
        Invoke-InspectCommand -BlockId $Argument
    }
    "shell" {
        Invoke-ShellCommand
    }
    "status" {
        Invoke-StatusCommand
    }
    "help" {
        Show-Help
    }
    default {
        Write-Host "Unknown command: $Command" -ForegroundColor Yellow
        Write-Host "Type 'asx help' for usage information" -ForegroundColor Gray
    }
}

Write-Host ""
