<#
.SYNOPSIS
Atomic → Wave VM Bridge

.DESCRIPTION
Converts Atomic Blocks to Wave VM ISA instructions and executes them on GPU.

Pipeline:
  Atomic Block → Extract Variables → Compile to ISA → Upload to GPU → Execute → Coherence Metric
#>

# ============================================================================
# ISA COMPILER - Atomic Block → Wave VM Instructions
# ============================================================================

class IsaInstruction {
    [uint32]$Op
    [uint32]$Flags
    [uint32]$A
    [uint32]$B
    [uint32]$C
    [float]$F0
    [float]$F1
    [float]$F2
    [float]$F3
    
    IsaInstruction([uint32]$op) {
        $this.Op = $op
        $this.Flags = 0
        $this.A = 0
        $this.B = 0
        $this.C = 0
        $this.F0 = 0.0
        $this.F1 = 0.0
        $this.F2 = 0.0
        $this.F3 = 0.0
    }
}

# Opcodes (must match C++ vm_instruction.h)
class OpCodes {
    static [uint32]$OP_NOP       = 0
    static [uint32]$OP_INJECT    = 1
    static [uint32]$OP_PROPAGATE = 2
    static [uint32]$OP_READ      = 3
    static [uint32]$OP_COMPARE   = 4
    static [uint32]$OP_ROUTE     = 5
    static [uint32]$OP_MEMORY    = 6
    static [uint32]$OP_HALT      = 7
    static [uint32]$OP_COLLAPSE  = 8
}

function Compile-BlockToIsa {
    <#
    .SYNOPSIS
    Convert atomic block variables into ISA instruction sequence
    
    .DESCRIPTION
    Maps block variable keys to ISA instructions:
    - inject_* variables → OP_INJECT
    - propagate_* variables → OP_PROPAGATE
    - route_* variables → OP_ROUTE
    - read_* variables → OP_READ
    
    Variable naming convention:
      inject_node_band_amplitude: "0_2_1.0"
      propagate_steps: "5"
      route_angle: "0.5"
    #>
    param(
        [hashtable]$Variables
    )
    
    $program = @()
    
    # Scan for inject instructions
    foreach ($key in $Variables.Keys) {
        if ($key -match '^inject_(\d+)_(\d+)_(.+)$') {
            $nodeId = [uint32]$matches[1]
            $band = [uint32]$matches[2]
            $amplitude = [float]$matches[3]
            
            $instr = [IsaInstruction]::new([OpCodes]::OP_INJECT)
            $instr.A = $nodeId
            $instr.B = $band
            $instr.F0 = $amplitude
            $instr.F1 = 0.0  # phase (default)
            $program += $instr
        }
    }
    
    # Scan for propagate instructions
    foreach ($key in $Variables.Keys) {
        if ($key -match '^propagate_(\d+)$') {
            $steps = [uint32]$matches[1]
            
            $instr = [IsaInstruction]::new([OpCodes]::OP_PROPAGATE)
            $instr.A = $steps
            $program += $instr
        }
    }
    
    # Scan for route instructions
    foreach ($key in $Variables.Keys) {
        if ($key -match '^route_(\d+)_(\d+)_(\d+)_(.+)$') {
            $nodeId = [uint32]$matches[1]
            $band = [uint32]$matches[2]
            $dirX = [float]$matches[3]
            $dirY = [float]$matches[4]
            
            $instr = [IsaInstruction]::new([OpCodes]::OP_ROUTE)
            $instr.A = $nodeId
            $instr.B = $band
            $instr.F0 = $dirX
            $instr.F1 = $dirY
            $program += $instr
        }
    }
    
    # Scan for read instructions
    foreach ($key in $Variables.Keys) {
        if ($key -match '^read_(\d+)$') {
            $nodeId = [uint32]$matches[1]
            
            $instr = [IsaInstruction]::new([OpCodes]::OP_READ)
            $instr.A = $nodeId
            $program += $instr
        }
    }
    
    # Add collapse at end
    $collapse = [IsaInstruction]::new([OpCodes]::OP_COLLAPSE)
    $collapse.A = 0
    $program += $collapse
    
    # Add halt
    $halt = [IsaInstruction]::new([OpCodes]::OP_HALT)
    $program += $halt
    
    return $program
}

# ============================================================================
# WAVE VM RUNNER - Execute ISA on GPU
# ============================================================================

function Invoke-WaveVmProgram {
    <#
    .SYNOPSIS
    Execute Wave VM program via C++ GPU dispatcher
    
    .PARAMETER Program
    Array of ISA instructions
    
    .PARAMETER NodeCount
    Number of nodes in the wave field (default 162 for test)
    
    .PARAMETER GpuExe
    Path to optical_processor.exe (GPU runner)
    #>
    param(
        [IsaInstruction[]]$Program,
        [uint32]$NodeCount = 162,
        [string]$GpuExe = "C:\Users\canna\.hive\models\sh-wave-lattice\build\Debug\optical_processor.exe"
    )
    
    if (-not (Test-Path $GpuExe)) {
        throw "GPU executable not found: $GpuExe"
    }
    
    if (-not $Program -or $Program.Count -eq 0) {
        throw "Program is empty or null"
    }
    
    # Serialize program to JSON
    $programJson = @()
    foreach ($instr in $Program) {
        $programJson += @{
            op    = $instr.Op
            flags = $instr.Flags
            a     = $instr.A
            b     = $instr.B
            c     = $instr.C
            f0    = $instr.F0
            f1    = $instr.F1
            f2    = $instr.F2
            f3    = $instr.F3
        }
    }
    
    # Write to temp file
    $progFile = [System.IO.Path]::GetTempFileName()
    $programJson | ConvertTo-Json | Set-Content -Path $progFile -Encoding UTF8
    
    # Execute GPU runner
    $result = & $GpuExe 2>&1 | Tee-Object -Variable output
    
    # Parse output for coherence metric
    $coherence = 0.0
    if ($output -match "Coherence:\s+([\d.]+)") {
        $coherence = [float]$matches[1]
    }
    
    Remove-Item -Path $progFile -Force -ErrorAction SilentlyContinue
    
    return @{
        output    = $result -join "`n"
        coherence = $coherence
        success   = $coherence -gt 0.5
    }
}

# ============================================================================
# PIPELINE - Atomic Block → Execution → Result
# ============================================================================

function Invoke-AtomicBlockProgram {
    <#
    .SYNOPSIS
    Full pipeline: Atomic Block → ISA → GPU Execution
    
    .PARAMETER Block
    AtomicBlock instance
    
    .PARAMETER NodeCount
    Number of nodes
    #>
    param(
        [object]$Block,
        [uint32]$NodeCount = 162
    )
    
    Write-Host "🔄 Executing atomic block: $($Block.Id)" -ForegroundColor Cyan
    
    # Step 1: Compile block variables to ISA
    Write-Host "   [1/3] Compiling to ISA..." -ForegroundColor Gray
    $program = Compile-BlockToIsa -Variables $Block.Variable
    Write-Host "   Generated $($program.Count) instructions" -ForegroundColor Gray
    
    # Step 2: Execute on GPU
    Write-Host "   [2/3] Executing on GPU..." -ForegroundColor Gray
    $result = Invoke-WaveVmProgram -Program $program -NodeCount $NodeCount
    
    # Step 3: Parse results
    Write-Host "   [3/3] Analyzing results..." -ForegroundColor Gray
    $result.block_id = $Block.Id
    $result.node_count = $NodeCount
    $result.timestamp = Get-Date -Format "o"
    
    Write-Host "✓ Coherence: $([math]::Round($result.coherence, 4))" -ForegroundColor Green
    
    return $result
}

# ============================================================================
# EXPORTS
# ============================================================================

# Classes and functions are auto-exported when script is dot-sourced
