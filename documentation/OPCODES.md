# OPCODES — Opcode Tables of the KUHUL Runtime Estate

Consolidated reference for every opcode table in the verified estate. Sources are cited per
table; nothing here is invented. Statuses: which opcodes run today vs which are registry-known.

## 01 — SCXQ2 ISA (live: `scxq2_runtime.exe --list-ops`)

Group/subop encoding observed: `[group] subop=N` — numeric groups are sparse (0x0, 0x4, 0x8, 0xC, 0x10).

| Group | subops | Opcodes |
|-------|--------|---------|
| **MEMORY** (g0x0) | 0–7 | READ · WRITE · DELETE · APPEND · MOVE · COPY · EXISTS · SIZE |
| **STRUCT** (g0x4) | 0–8 | MERGE · DIFF · PATCH · KEYS · VALUES · SLICE · INDEX · FLATTEN · EXPAND |
| **CONTROL** (g0x8) | 0–9 | IF · SWITCH · LOOP · **MAP** · **FILTER** · **REDUCE** · PARALLEL · SYNC · WAIT · SIGNAL |
| **MATH** (g0xC) | 0–12 | ADD · SUB · MUL · DIV · MOD · POW · MIN · MAX · **CLAMP** · ABS · FLOOR · CEIL · SQRT |
| **LOGIC** (g0x10) | 0+ | EQ · … (tail-truncated in the receipted capture; full table owed from a longer `--list-ops` dump — the response bound truncates at 1,600 chars) |

**Composition note:** `MAP`/`FILTER`/`REDUCE`/`CLAMP` exist as ISA instructions — the KUHUL
composition vocabulary has a native lowering target here, pending operand-type/identity/ordering
comparison before equivalence. **Execution status:** registry-known; the SCXQ2 compile path has
not yet accepted any probed program shape (0-instruction drop — see BINFORMAT §02).

## 02 — SVG3D Wave VM ISA (source: `src/vm_instruction.h`, canonical enum)

| Opcode | Value order | Function | VM handler | SVG element → dispatch (svg_compiler.cpp) |
|--------|------------|----------|-----------|--------------------------------------------|
| `OP_INJECT` | 0 | Add complex coefficient: `ψ_{n,b} += A·e^{iφ}` | `op_inject` (guards: node_id < \|field\|, band < 9) | `inject` node/`<inject>` |
| `OP_PROPAGATE` | 1 | Run N wave steps (composed P = D∘B∘N∘R∘C) | `op_propagate` (steps ≥ 1 clamp) | `propagate` |
| `OP_COLLAPSE` | 2 | Measure coherence → `last_result` | `op_collapse` → `compute_coherence(field)` | `collapse` |
| `OP_COMPARE` | 3 | Pattern distance → `last_result` (sentinel **1e6** out-of-range) | `op_compare` → `pattern_distance` | `compare` |
| `OP_ROUTE` | 4 | Conditional branch: `if last_result < f0 then ip ← a` (**no ip increment**) | `op_route` | `route` |
| `OP_MEMORY` | 5 | Store pattern (a=1; bounded **MAX_PATTERNS 256**) / retrieve | `op_memory` → `extract_current_pattern` | `memory` |
| `OP_HALT` | 6 | Stop execution (exec termination — **not** an implied KUHUL `Xul` receipt) | — | — |

**The Instruction record** (`#pragma pack(push,1)`):

| Offset | Field | Type | Meaning |
|--------|-------|------|---------|
| 0 | `op` | u8 | the opcode |
| 1 | `flags` | u8 | reserved |
| 2 | `pad0` | u16 | alignment pad |
| 4 | `a` | u32 | arg1 (node_id / pattern_id / **route jump target**) |
| 8 | `b` | u32 | arg2 (band / node_id) |
| 12 | `c` | u32 | arg3 (jump target) |
| 16 | `f0` | f32 | amplitude / **route threshold** |
| 20 | `f1` | f32 | phase |
| — | **total** | **24 B** | packed |

**Size discrepancy table (three documented sizes — a receipted inconsistency):**

| Claim/observance | Size | Where |
|------------------|------|-------|
| docstring claim | 32 B | `vm_instruction.h` comment "VM Instruction (32 bytes)" — contradicts its own struct |
| struct actual | **24 B** | the packed fields above |
| historical XVM bytecode | **14 B/instruction** | `test_demo.xvmb` = 42 B for 3 instructions (Phase-6 header format differs from the VM struct) |

A canonical binary-format decision must reconcile which record the .xvmb/SCXQ2 encoders emit.

## 03 — Historical extras (demo/overlay layer only — **not** in the canonical enum)

| Opcode | Where observed | Reading |
|--------|----------------|---------|
| `MEASURE` | PHASE5_DEBUG_OVERLAY trace `[STEP 3] MEASURE(band=3)` · PHASE5_USAGE_EXAMPLE JS `case 'MEASURE':` | observation vocabulary of the demo layer |
| `COMBINE` | overlay trace `[STEP 4] COMBINE(mode=sum)` · usage JS | demo-layer aggregation |

The compiled registry is decisive: these were the observation pipeline's vocabulary, not VM
instructions. Recovery path: as analytics ops, not execution ops.

## 04 — GPU kernel registry (`gpu-runtime/kernels.json`, schema `jsonml.gpu-kernel-manifest.v1`)

| Kernel | Shader | Status | Inputs |
|--------|--------|--------|--------|
| `triangle_score` | `bin/triangle_score.cso` | **api — PARITY PASSED (99,524 rows)** | query_triangle [3,256] + active corpus lanes |
| `phase_route` | `shaders/phase_route.hlsl` → `bin/phase_route.cso` | **api — live** | relation_scores [3] (is_a, a_b, as_is) + oracle_triangle [3,3]; orders phases @Pop/@Yax/@Sek |
| `message_pass_msg` | `shaders/message_pass.hlsl` → `bin/message_pass_msg.cso` | **artifact only** | per-edge messages: `w_e × h_{src}` |
| `message_pass_node` | same source | **artifact only** | per-node CSR aggregation + bias + **ReLU clamp `max(acc+bias,0)`** |

**Message-pass math (recovered):** `m_{e,d} = w_e · h_{s(e),d}`; `a_{v,d} = Σ_{e∈Incoming(v)} m_{e,d}`;
`h'_{v,d} = max(a_{v,d} + b_d, 0)`. **Wave-adapter caveat (receipted):** the ReLU clamp destroys
negative real/imaginary phasors — the SVG3D wave extension must reuse the aggregation
infrastructure while **bypassing the activation**, preserving complex arithmetic, synchronous
update order, and the coupling topology. Directed-incoming semantics documented in-source (v0.3).

## 05 — SCO alias registry (not opcodes, but the dispatch vocabulary)

`bin/sco/registry.json` — 17 aliases across types `api` (OLLAMA_API, OPENAI_API, OPENAI_COMPATIBLE,
json-runtime @:8787…) and `agent` (DOTNET_COMPATIBLE, CLINE_JAVA, JAVA_MICRONAUT, QUANTUM_BOT_ENGINE,
DOLPHIN_CHATML with program refs, math/tensor/pipeline/cluster/market/evolution agents). Loaded by
`json_runtime.exe` at boot; aliases resolve program/sidecar/endpoint references.
