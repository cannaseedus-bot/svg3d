# FIXES — svg_compiler dialect defect and resolution

## Confirmed defect (receipted)

The historical compiler accepted ONLY the sectioned `<svg3d>` dialect:

- `<graph>` wrapper required for node/edge extraction — the isa_execution files
  (`<nodes>/<links>/<operations>`) parsed as an EMPTY graph.
- `<node>` elements with child elements (`<position/>`, `<frequency/>`) were never captured
  (the scanner required self-closing `/>`).
- `<operations>`-declared programs (`<operation type="inject|propagate|collapse">`) were never
  compiled — explaining the reviewer's observed HALT-only output for test_phase5*.svg3d.
- `<link source= target= coupling=>` spellings rejected.

## Resolution (revision 2, staged in `domains/SVG3D/src-fixed/svg_compiler.cpp`)

Dialect-aware parser: whole-document node scan with paired-element handling; link spellings
unified; direct program ops compiled in DOCUMENT ORDER; `<config>` field carrier; MEASURE maps
to collapse; unknown ops remain LOUD errors (MEASURE/COMBINE/observation vocabulary is not a
VM instruction — canon preserved).

## Rebuild owed

`optical_processor.exe` and `scxq2_gpu_test` carry the OLD compiler. Rebuild (CMake) before
using the fixed path: cmake + native toolchain on this repo — binary refresh + parity receipts
are the admission steps (GPU: stage-level parity; CPU: 5-instruction + isa compile regression).

## Verification receipted

Sectioned dialect: UNCHANGED behavior (5-instruction compile, Propagate 5 executes —
optical-processor OP-3). Isa dialect: compile-to-instruction verification OWED post-rebuild.
