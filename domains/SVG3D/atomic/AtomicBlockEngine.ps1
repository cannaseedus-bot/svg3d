<#
.SYNOPSIS
Atomic Block Engine - K'uhul Unified Compute Substrate

.DESCRIPTION
DATA → NGRAMS → MICRO_AGENTS → ATOMIC_BLOCKS → SCXQ2 → MESH → GPU/WAVE VM

This is the semantic/coordination layer that sits between high-level operations
and the Wave VM / GPU execution layer. Atomic blocks are immutable units of
meaning that can be composed, evolved, and executed deterministically.

.ARCHITECTURE
┌─────────────────────────────────────────────────────────────────┐
│ Input Layer (REST/CLI/File/Sensor)                              │
├─────────────────────────────────────────────────────────────────┤
│ N-Gram Engine (tokenization → semantic units)                   │
├─────────────────────────────────────────────────────────────────┤
│ Micro-Agent Processors (perception, reasoning, action)          │
├─────────────────────────────────────────────────────────────────┤
│ Atomic Block Synthesis (immutable semantic units)               │
├─────────────────────────────────────────────────────────────────┤
│ Block Store (JSONL + indexed LRU)                               │
├─────────────────────────────────────────────────────────────────┤
│ SCXQ2 Compression (for transmission/storage)                    │
├─────────────────────────────────────────────────────────────────┤
│ Mesh Transport (PowerShell remoting / REST / sockets)           │
├─────────────────────────────────────────────────────────────────┤
│ K'uhul Bridge (invoke Wave VM / GPU execution)                  │
└─────────────────────────────────────────────────────────────────┘

#>

# ============================================================================
# ATOMIC BLOCK CLASS - Immutable semantic unit
# ============================================================================

class AtomicBlock {
    [string]$Id                    # Unique identifier (guid)
    [string]$Type                  # INPUT_BLOCK, PROCESSING_BLOCK, OUTPUT_BLOCK, etc.
    [string[]]$Control             # Control flow tags (@perception, @reasoning, @action)
    [hashtable]$Variable           # State variables (raw, ngrams, result, etc.)
    [hashtable]$View               # Rendering/display hints
    [hashtable]$Links              # References to other blocks
    [datetime]$CreatedAt
    [float]$Entropy                # Semantic uncertainty (0-1)
    [float]$Innovation             # Novelty score (0-1)
    [float]$Stability              # Confidence (0-1)
    
    AtomicBlock(
        [string]$type,
        [string[]]$control,
        [hashtable]$variable,
        [hashtable]$view,
        [hashtable]$links
    ) {
        $this.Id = [guid]::NewGuid().ToString().Substring(0, 8)
        $this.Type = $type
        $this.Control = $control
        $this.Variable = $variable
        $this.View = $view
        $this.Links = $links
        $this.CreatedAt = [datetime]::UtcNow
        $this.Entropy = 0.5
        $this.Innovation = 0.5
        $this.Stability = 0.8
    }
    
    [string] ToJson() {
        return @{
            id         = $this.Id
            type       = $this.Type
            control    = $this.Control
            variable   = $this.Variable
            view       = $this.View
            links      = $this.Links
            createdAt  = $this.CreatedAt.ToString("o")
            entropy    = $this.Entropy
            innovation = $this.Innovation
            stability  = $this.Stability
        } | ConvertTo-Json -Depth 10
    }
}

# ============================================================================
# MICRO-AGENT CLASS - Autonomous processor
# ============================================================================

class MicroAgent {
    [string]$Name                  # Agent identifier
    [string[]]$Control             # What this agent can control (@sense, @infer, @act)
    [scriptblock]$Process          # Execution logic
    [string]$Description
    [hashtable]$Metadata           # Tags, version, dependencies
    
    MicroAgent(
        [string]$name,
        [string[]]$control,
        [scriptblock]$process,
        [string]$description = "",
        [hashtable]$metadata = @{}
    ) {
        $this.Name = $name
        $this.Control = $control
        $this.Process = $process
        $this.Description = $description
        $this.Metadata = $metadata
    }
    
    [object] Run([object]$input) {
        try {
            return & $this.Process $input
        }
        catch {
            Write-Error "Agent $($this.Name) failed: $_"
            return $null
        }
    }
    
    [bool] CanHandle([string]$controlTag) {
        return $this.Control -contains $controlTag
    }
}

# ============================================================================
# N-GRAM ENGINE - Semantic tokenization
# ============================================================================

function Get-NGrams {
    <#
    .SYNOPSIS
    Extract n-grams from text at multiple scales
    
    .PARAMETER Text
    Input text to tokenize
    
    .PARAMETER Sizes
    Array of n-gram sizes (e.g., @(1,2,3) for unigrams, bigrams, trigrams)
    
    .PARAMETER Normalize
    If true, lowercase and remove punctuation
    #>
    param(
        [string]$Text,
        [int[]]$Sizes = @(1, 2, 3),
        [bool]$Normalize = $true
    )
    
    # Normalize if requested
    if ($Normalize) {
        $Text = $Text.ToLower() -replace '[^a-z0-9\s]', ''
    }
    
    # Tokenize
    $tokens = @($Text -split '\s+' | Where-Object { $_.Trim() -ne '' })
    if ($tokens.Count -eq 0) { return @() }
    
    $out = @()
    
    foreach ($n in $Sizes) {
        if ($n -le 0 -or $n -gt $tokens.Count) { continue }
        
        for ($i = 0; $i -le $tokens.Count - $n; $i++) {
            $chunk = $tokens[$i..($i + $n - 1)]
            $out += [pscustomobject]@{
                Size   = $n
                Tokens = $chunk
                Key    = ($chunk -join ' ')
                Index  = $i
            }
        }
    }
    
    return $out
}

# ============================================================================
# ATOMIC BLOCK FACTORY - Converts data to atomic blocks
# ============================================================================

function Convert-DataToAtomicBlock {
    <#
    .SYNOPSIS
    Transform raw data into an atomic block via n-gram processing and agents
    
    .PARAMETER InputData
    Raw input (string, object, etc.)
    
    .PARAMETER Agents
    Array of MicroAgent instances to process the n-grams
    
    .PARAMETER Type
    Type of block to create (INPUT_BLOCK, PROCESSING_BLOCK, etc.)
    #>
    param(
        [object]$InputData,
        [MicroAgent[]]$Agents,
        [string]$Type = "INPUT_BLOCK"
    )
    
    $text = [string]$InputData
    $ngrams = Get-NGrams -Text $text -Sizes @(1, 2, 3)
    
    # Run all agents
    $agentResults = @{}
    foreach ($agent in $Agents) {
        $agentResults[$agent.Name] = $agent.Run($ngrams)
    }
    
    # Compute statistics
    $entropy = if ($ngrams.Count -gt 0) {
        # Shannon entropy of n-gram distribution
        $freq = $ngrams | Group-Object Key | Measure-Object
        [math]::Log($freq.Count + 1) / [math]::Log(10)
    }
    else { 0.0 }
    
    # Create atomic block
    $block = [AtomicBlock]::new(
        $Type,
        @("@perception", "@representation", "@reasoning"),
        @{
            raw            = $text
            ngrams         = $ngrams
            ngram_count    = $ngrams.Count
            unique_tokens  = ($ngrams | Select-Object -ExpandProperty Tokens | Select-Object -Unique).Count
            agent_results  = $agentResults
            entropy        = $entropy
            processing_ms  = 0
        },
        @{
            execution = "powershell_pipeline"
            rendering = "terminal"
            format    = "jsonl"
        },
        @{
            control_flows = @("DATA→NGRAMS", "NGRAMS→AGENTS", "AGENTS→BLOCK")
            state_flows   = @("raw", "ngrams", "agent_results")
            lineage       = @()
        }
    )
    
    return $block
}

# ============================================================================
# ATOMIC BLOCK STORE - Persistence layer
# ============================================================================

class AtomicBlockStore {
    [string]$StorePath
    [hashtable]$Cache              # LRU cache
    [int]$CacheSize
    [int]$AccessCount
    
    AtomicBlockStore([string]$path = ".\atomic_store", [int]$cacheSize = 100) {
        $this.StorePath = $path
        $this.Cache = @{}
        $this.CacheSize = $cacheSize
        $this.AccessCount = 0
        
        if (-not (Test-Path $path)) {
            New-Item -ItemType Directory -Path $path -Force | Out-Null
        }
    }
    
    [void] Write([AtomicBlock]$block) {
        $filename = "$($this.StorePath)\block_$($block.Id)_$(Get-Date -Format 'yyyyMMdd_HHmmss').jsonl"
        $block.ToJson() | Add-Content -Path $filename -Encoding UTF8
        $this.Cache[$block.Id] = $block
        $this.AccessCount++
        
        # Evict oldest if cache full
        if ($this.Cache.Count -gt $this.CacheSize) {
            $oldest = $this.Cache.Keys | Select-Object -First 1
            $this.Cache.Remove($oldest)
        }
    }
    
    [AtomicBlock] Read([string]$blockId) {
        if ($this.Cache.ContainsKey($blockId)) {
            return $this.Cache[$blockId]
        }
        
        $files = Get-ChildItem -Path $this.StorePath -Filter "block_$blockId*.jsonl"
        if ($files.Count -gt 0) {
            $latest = $files | Sort-Object LastWriteTime -Descending | Select-Object -First 1
            $json = Get-Content -Path $latest.FullName -Raw | ConvertFrom-Json
            return $json
        }
        
        return $null
    }
    
    [object] Query([scriptblock]$predicate) {
        $files = Get-ChildItem -Path $this.StorePath -Filter "block_*.jsonl"
        $results = @()
        
        foreach ($file in $files) {
            $json = Get-Content -Path $file.FullName -Raw | ConvertFrom-Json
            if (& $predicate $json) {
                $results += $json
            }
        }
        
        return $results
    }
}

# ============================================================================
# SCXQ2 COMPRESSION - Compact block representation
# ============================================================================

function Compress-AtomicBlock {
    <#
    .SYNOPSIS
    Compress atomic block to SCXQ2 format (4-bit quantized lanes)
    
    .DESCRIPTION
    Converts block variable map to quantized representation:
    - String values → token indices (0-15)
    - Numeric values → 4-bit fixed point
    - Array values → lane-packed bytes
    #>
    param(
        [AtomicBlock]$Block
    )
    
    $compressed = @{
        id   = $Block.Id
        type = $Block.Type
        data = @()
    }
    
    # Quantize variable values
    foreach ($key in $Block.Variable.Keys) {
        $val = $Block.Variable[$key]
        $quantized = switch ($val.GetType().Name) {
            "String" {
                # String → token indices
                $chars = $val.ToCharArray()
                $bytes = @()
                for ($i = 0; $i -lt $chars.Count; $i += 2) {
                    $a = [int]$chars[$i] % 16
                    $b = if ($i + 1 -lt $chars.Count) { [int]$chars[$i + 1] % 16 } else { 0 }
                    $bytes += ($a -bor ($b -shl 4))
                }
                $bytes
            }
            "Int32" {
                # Numeric → 4-bit lanes
                [byte]($val % 256)
            }
            default { 0 }
        }
        
        $compressed.data += @{
            key = $key
            val = $quantized
        }
    }
    
    return $compressed
}

function Expand-AtomicBlock {
    <#
    .SYNOPSIS
    Decompress SCXQ2-format block back to atomic block
    #>
    param(
        [hashtable]$Compressed
    )
    
    $variables = @{}
    foreach ($item in $Compressed.data) {
        # Simple reconstruction (production version would need schema)
        if ($item.val -is [array]) {
            $variables[$item.key] = [System.Text.Encoding]::ASCII.GetString($item.val)
        }
        else {
            $variables[$item.key] = $item.val
        }
    }
    
    return @{
        id   = $Compressed.id
        type = $Compressed.type
        vars = $variables
    }
}

# ============================================================================
# STORE HELPER FUNCTIONS
# ============================================================================

function New-AtomicBlockStore {
    param(
        [string]$StorePath = ".\atomic_store",
        [int]$CacheSize = 100
    )
    return [AtomicBlockStore]::new($StorePath, $CacheSize)
}

function Add-AtomicBlock {
    param(
        [AtomicBlockStore]$Store,
        [AtomicBlock]$Block
    )
    $Store.Write($Block)
}

function Get-AtomicBlock {
    param(
        [AtomicBlockStore]$Store,
        [string]$Id
    )
    return $Store.Read($Id)
}

function Invoke-AtomicBlockStore {
    param(
        [AtomicBlockStore]$Store,
        [string]$Command,
        [object]$Data
    )
    switch ($Command) {
        "write" { $Store.Write($Data) }
        "read" { return $Store.Read($Data) }
        "stats" { return @{ cached = $Store.Cache.Count; total_accesses = $Store.AccessCount } }
    }
}

# ============================================================================
# EXPORTS
# ============================================================================

# Classes and functions are auto-exported when script is dot-sourced
