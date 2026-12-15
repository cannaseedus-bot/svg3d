# KUHUL-3D v1.0.0 — Versioned Distribution

A **receipted estate snapshot**: every file copied from its original project (originals untouched)
with per-entry provenance — origin path, bytes, SHA-256, domain, implementation status. 946 entries,
925 unique digests (20 duplicates identified — digest collisions are the deliberate first step of
duplicate/conflict detection).

## Structure

| Directory | Contents | Entries |
|-----------|----------|---------|
| `architecture/contracts/` | binding-semantics-v1.gml (11 pinned contracts) · attention-fold.gml (proposed) · semantic-field.gml | 2–3 |
| `grammar/aiml/` | v1 functional family (13: phases + svg3d + trace + extension) | 13 |
| `grammar/mml/` | mathematical family (7 incl. svg3d rev 3) | 7 |
| `grammar/ebnf/` | structural grammars (frozen pairs where applicable) | 2 |
| `grammar/gbnf/` | constrained-generation grammars | 1 |
| `grammar/gml/` | domain contracts + the bin/gml structural corpus | 100 |
| `domains/SVG3D/` | native wave-lattice sources + svg3d corpus examples | 47 |
| `domains/SCXQ2/` | compiler/runtime binaries + probe fixtures + codec wiring | 7 |
| `runtime/native/` | json_runtime · jsonml_rpc · gml_to_buffers · daemon/binaries · OpenCL CPU stack | 23 |
| `runtime/gpu/` | D3D11 CS 5.0 — scorer/phase_route/message_pass (kernels.json registry) | 13 |
| `runtime/mcp/` | C# KuhulAgents host source (Program, Models, Tools) | 25 |
| `runtime/micronauts/` | SCO agent registry (17 aliases) + sidecars | 23 |
| `conformance/` | 55 receipt sets · ledger · fixtures · E2E probes · tests (43/43+19/19) | 192 |
| `fixtures/` | authored conformance data (manifest, program, min-lattice.gml, scxq2 probes) | 6 |
| `schemas/` | every schema-bearing JSON the runtimes consume (examples, digested) | 7 |
| `OPCODES.md` | all opcode tables (SCXQ2 ISA · Wave VM ISA + 24B record · GPU kernels · SCO aliases) | 1 |
| `BINFORMAT.md` | magic binary containers at byte level (SCXQ2 · .xvmb · tokens.bin · .npy · traces.json · pair schema · CSOs) | 1 |
| `documentation/` | PLAN · API · SCXQ2 · SVG3D · MCP · CI-CL · DAEMON · JSONML · WCR · HUB · GPU · history | 12 |

`MANIFEST.json` — schema `kuhul.distribution.v1` — the authoritative entry list.

## Verification states (recorded per entry)

VERIFIED (live receipts this session) · PROPOSED/DECLARED (grammar candidates, conceptual_only) ·
RECOVERY CANDIDATE (historical, e.g. simulated pipeline stages) · ARTIFACT ONLY (compiled, unwired) ·
HISTORICAL DOC. Presence in this distribution is NOT admission.

## Standing gates at snapshot time

GPU wave parity **OPEN** (162/162 nodes, deviation 4.692908 — stage-level parity is the admissible
form) · SCXQ2 round-trip **OPEN** (XCFE op-vocabulary mapping owed) · message passing **ARTIFACT_ONLY** ·
grammar-application review **PENDING** · semantic ratification **PENDING** · **production authority NOT
GRANTED** · `implicit.promotion = false` throughout.

## Governing invariants (receipted this session)

1. `H(K_{t+1}) = H(K_t)` — kernel preservation, RECEIPT-PROVEN (11/11 matches)
2. `F_{t+1} = F_t ⊕ ΔE_t` — field development, RECEIPTED
3. `A(Review(v)) ⊆ A_granted` — authority non-escalation, PROPOSED formalization

## Reading order

`VERSION` → `MANIFEST.json` (per-entry provenance) → `documentation/API.md` (tool surface) →
`documentation/SCXQ2.md` + `documentation/SVG3D.md` (domain references) → `conformance/receipts/`
(the evidence). The distribution contains no executables' runtime state; binaries are cold copies.
