# DIAGRAM.md (engine/graphics/sh-wave-lattice/demo)

**You are here:** `/engine/graphics/sh-wave-lattice/demo/` (Inference, Pipeline, and Training Demo Artifacts)

---
## Stack
```
sh-wave-lattice/
   └── demo/            <--- ★ YOU ARE HERE ★
        └── intermediate/
```

## What is this for?
- End-to-end scripts for test pipeline runs, output logs, `.safetensors` training output, and pipeline results for lattice VM experiments.
- Run test cases, see model traces, quality check scripts.

## Main Launch/Use
- `pipeline.ps1`, `quality_check.ps1` -- run these to process/test demo flows
- Artifacts: `pipeline.log`, `trained_model.safetensors`, etc.

## Subfolders
- `intermediate/` - Transient artifacts (tokens, bytecode, traces)

## Up
- sh-wave-lattice/DIAGRAM.md
