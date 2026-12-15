# DIAGRAM.md (engine/graphics/sh-wave-lattice/viewer)

**You are here:** `/engine/graphics/sh-wave-lattice/viewer/` (HTML/JS/C++ SH Lattice Visualizer)

---
## Stack
```
sh-wave-lattice/
   └── viewer/           <--- ★ YOU ARE HERE ★
        └── build/
```

## What lives here?
- All visual tooling: web, C++, WASM for inspecting/stepping .svg3d/ISA and model results
- Docs, reference guides, and integration test tools for overlays, ISAs.

## Key Files
- `README_PHASE6A.md`, `PHASE6A_DELIVERY.md`, `integration_test.js`, etc.
- `index.html`, `isa_executor.js`, `isa_to_xvm_mapper.cpp`—full rendering stack
- `build/` - CMake and build artifacts for viewer binaries

## Up
- sh-wave-lattice/DIAGRAM.md
