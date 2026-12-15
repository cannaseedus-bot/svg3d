# BINFORMAT — Magic Binary Formats of the Estate

Every binary container in the verified estate, decoded at byte level from observed artifacts
and source reads. Field maps marked **(derived)** are reconstructed from observation; no source
disassembly beyond the shipped headers was performed.

## 01 — SCXQ2 binary container (`.scxq2`)

**Provenance:** live `--compile` output, decoded from `scxq2-cand-A.scxq2` (12 bytes):
`53 43 58 51 02 00 00 00 00 00 00 00`

| Offset | Bytes | Field | Observed |
|--------|-------|-------|----------|
| 0 | 4 | **magic** `"SCXQ"` | `53 43 58 51` — every artifact starts here (`--info` refuses others: "bad magic bytes") |
| 4 | 2 | **version** u16 LE | `02 00` → 2 (`--info` prints version: 2) |
| 6 | 4 | **flags/dict block** | `00 00 00 00` — `--info` prints flags: 0x0 and dict: 0 entries (exact widths derived) |
| 10 | 2 | **instruction count / stream** | 0 instructions in the observed artifact; each instruction = the compiled op encoding |

**The instruction stream:** registry-known opcodes (OPCODES §01) with dict-managed strings
(the 12-byte empty-program artifact shows `dict: 0 entries` — a string table). Historical size
evidence: 42-byte .xvmb = 3 instructions + header → **14 B/instruction** in the Phase-6 XVM
container. **(derived)** header exact widths owed — no source shipped.

**Observed behavior:** all probed op shapes compile to the empty 12-byte artifact (0 instructions)
— a **silent drop** whose loud counterpart is the roundtrip verifier (`roundtrip: FAIL` exit 1 +
original/restored diff). Gate: the XCFE op-vocabulary.

## 02 — XVM bytecode container (`.xvmb`, Phase-6)

`test_demo.xvmb` — 42 bytes = 3 instructions × 14 B (+ header). The compiler (svg_compiler) was
verified reading `steps` for the sectioned `<svg3d>` dialect (L309–313) and this artifact
decodes to the `INJECT 0x05 0x02 0xFF / PROPAGATE 0x05 0x0A 0x01 / COLLAPSE …` text ISA of
`test_demo.isa`. The 14-byte record's exact field layout **(derived — owed)** plausibly:
op(1) + args — smaller than the 24-byte VM struct; the runtime that consumed it was the
demo-layer interpreter, not the packed `Instruction` struct.

**Receipted inconsistency:** comment says 32 B; struct is 24 B; historical XVM is 14 B/instr.
Three sizes, three layers — the canonical format decision is unmade and receipted as such.

## 03 — tokens.bin (Phase-6 tokenizer)

**Observed:** decimal **text** encoding — space-separated token integers 0–255
(head: `101 102 205 222 255 102 …`), 202 bytes = **202 tokens** (20 trace snapshots).

| Token range | Semantics (verified against the actual byte corpus) |
|---|---|
| 50 | measurement |
| 60–90 | quantized coherence (observed: 62, 63, 64, 65, 68) |
| 101 / 102 / 103 | header / trace separator / footer |
| 200–207 | node identity (observed: 200, 201, 204–206) |
| 220–222 | frequency band |
| 250–255 | quantized energy (full contiguous run) |

**Encoding disagreement (receipted):** `trainer/tokenizer.py` docstring declares
`[u32 n_sequences][u32 seq_len][u32 tokens…]` (binary u32) — the artifact is decimal text.
Same semantics, two serialization contracts. 8-bit space = 256 IDs (not buckets per metric).

## 04 — .npy container (corpus lanes)

`pattern/category/template_vectors.f32.npy` (99,524 × 256 f32, L2-normalized):
standard NumPy `.npy` — magic `\x93NUMPY`, major/minor version bytes, header-length u16, JSON
header dict (`descr: float32`, `fortran_order: false`, `shape: [99524, 256]`), then 4-byte
little-endian payload. Lanes verified row-equal (99,524) with row 0 L2-norm 1.0 measured.

`relational_phase_prior.f32.npy` = `(99524,)` — **measured uniformly 1.000000** (std 0): the
per-row prior channel exists, is row-aligned to everything, and is empty by design — the ready
coupling slot for any gated wave↔semantic bridge.

## 05 — traces.json (Phase-6 observation container)

```json
{ "version": "1.0", "timestamp": "...", "trace_count": 20,
  "traces": [ { "phase": "inject|propagate|collapse", "step": N,
                "node_states": [ { "node": "n5", "band": 2,
                                   "coherence": R, "energy": R } ] } ] }
```

**The binding gap (receipted):** no AIML/CORPUS identity fields today — the SVG3D↔AIML binding
(`pattern_ref/category_ref/template_template_ref`) is a proposed schema extension; the join keys
that would receive them exist in the pair records (`vector_row`, `source_path`, `source_category`).

## 06 — pair-record schema (`micronaut.aiml.pi-radius-pair.v1`)

99,524 lines — one per corpus row, **empirically row-aligned**:

```json
{ "schema": "…pi-radius-pair.v1", "index": 0, "source_path": "ai.aiml",
  "source_category": 0,
  "A": { "kind": "aiml_pattern_context", "vector_row": 0 },
  "B": { "kind": "aiml_template", "vector_row": 0 },
  "cosine_similarity": 0.8546…, "angle_radians": 0.5460…,
  "radius": 0.0727…, "proximity_weight": 0.9273…,
  "authority": "data_only", "graph_evidence": false,
  "pattern": "WHO IS LAUREN", "that": "", "topic": "",
  "template": "<template> … </template>" }
```

**π radius semantics:** `radius = (1 − cosine)/2`, `angle = acos(cosine)`,
`proximity_weight = 1 − radius` — the geometric/spectral branch's per-record data.

## 07 — manifest formats

| Manifest | Schema | Carries |
|----------|--------|---------|
| `vectors/manifest.json` | `micronaut.aiml.embeddinggemma-vectors.v1` | model (embeddinggemma-2) · dim 256 · dtype f32 · L2 normalization · categories 99,524 · row_alignment declaration · **file_integrity SHA-256 block** · authority data_only · semanticCommit false |
| `bin/manifest.json` (authored BOOT-01) | `kuhul.bin-boot.v1` | entry → `programs/main.json` |
| `gpu-runtime/manifest.json` + `kernels.json` | `jsonml.gpu-kernel-manifest.v1` | target D3D11 CS 5.0 · kernel registry (api vs artifact_only) · buffer/param contracts |
| `encoder_parity.json` | `aiml.encoder_parity.v2` | **PARITY_VERIFIED** · stages [8, 64, 256, 1024, 99,524] · tolerance 1e-05 · digest cross-binding (builder/pairs/pattern/template) · builder rows 100,876 vs exported 99,524 (window noted) |
| `bin/sco/registry.json` | (no schema field — 17 aliases, typed api/program/agent) | endpoint/model/sidecar references |

## 08 — the .svg3d program document

```xml
<svg3d version="1.0"> | <svg-3d … xmlns="http://asx.framework/svg3d"> | <program type="wave_exploration">
  <meta name author sh_l/>       | <metadata><field><config/></field></metadata> | nodes+links+<op>
  <domain type="wave" decay="0.99" coupling="0.05" energy_injection="0.005"/>
  <graph> <node id pos type band amplitude phase/> <edge from to weight/> </graph>
  <program> <inject/> <propagate steps/> <memory store/> <read/> </program>
</svg3d>
```

Three dialect generations; compiler acceptance verified for the **sectioned `<svg3d>` shape**
(5-instruction program executed); the `<operations>` structural dialect recognition is owed
(receipted twice — reviewer build + this estate's non-execution of test_phase5*).

## 09 — D3D11 CSO containers

`.cso` = compiled D3D11 compute shaders: `triangle_score.cso` (2,432 B), `phase_route.cso`
(2,620 B), `message_pass_msg.cso` (1,644 B), `message_pass_node.cso` (2,296 B). Shader sources
ship beside them (`shaders/*.hlsl`). Dispatch contract: `GROUP 256`, StructuredBuffers for
states/weights/biases/CSR + RWStructuredBuffers for messages/next_states. The **buffer layout is
the reuse contract** — `gml_to_buffers` produces the CSR side, `kernels.json` registers the entry.
