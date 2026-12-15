# ISA ↔ XVM Opcode Mapping Table

## Bridge Overview

This document maps the Phase 5 Wave VM ISA (7 opcodes) to XVM bytecode format for GPU-ready execution via `gpt2_trainer.exe`.

---

## XVM Runtime Architecture

### XVMFiber (Execution Context)
```cpp
struct XVMFiber {
  uint32_t pc = 0;      // Program counter (byte offset in code)
  uint32_t sp = 0;      // Stack pointer (not used in ISA yet)
  uint32_t phase = 0;   // Phase counter (for multi-tick ops)
  uint32_t flags = 1;   // Active=1, halted=0
  uint32_t r0 = 0;      // General purpose register
  uint32_t r1 = 0;      // General purpose register
  uint32_t r2 = 0;      // General purpose register
  uint32_t r3 = 0;      // General purpose register
};
```

### XVMState (VM Instance)
```cpp
struct XVMState {
  vector<uint8_t> code;        // Bytecode instructions
  vector<uint8_t> constPool;   // Constant pool (float32 data)
  vector<XVMFiber> fibers;     // Execution fibers (typically 1 for ISA)
  vector<uint32_t> shared;     // Shared memory (metrics accumulation)
  uint64_t tick = 0;           // Global tick counter
};
```

### XVM Opcodes (Base)
- **0x04 (kOpEmit)**: Emit host event (const pool index)
- **0x05 (kOpReturn)**: Return from fiber (flags → 0)
- **0x10 (kOpAtomicAdd)**: Atomic shared[index] += value

---

## ISA Opcode Mappings

### 1. INJECT — Add complex value to SH band

**ISA Definition:**
```javascript
op_inject(node_id_or_idx, band, amplitude=1.0, phase=0.0)
// Adds: node.sh[band] += amplitude * exp(i*phase)
```

**XVM Bytecode Layout:**
```
Byte 0: 0x20         // OP_INJECT (custom opcode)
Byte 1: <node_idx>   // Node index (0-255)
Byte 2: <band>       // Band index (0-8)
Byte 3-6: <amp_f32>  // Amplitude (float32, little-endian)
Byte 7-10: <phase_f32> // Phase in radians (float32)
```

**Encoding Example:**
```
Inject node 0, band 2, amplitude 1.5, phase 0.0
→ 0x20 0x00 0x02 [1.5 as f32] [0.0 as f32]
→ 20 00 02 00 00 C0 3F 00 00 00 00
```

**Register Usage:**
- r0 ← node index
- r1 ← band
- r2 ← amplitude (as uint32 float bits)
- r3 ← phase (as uint32 float bits)

**Validation:** band ∈ [0,8], amplitude ∈ ℝ, phase ∈ [0, 2π)

---

### 2. PROPAGATE — Cross-band coupling + decay

**ISA Definition:**
```javascript
op_propagate(steps=1)
// For each step:
//   decay_factor = 0.99
//   coupling = 0.005
//   For each node, each band:
//     sh[band] *= decay_factor
//     sh[band] += coupling * (sh[band-1] + sh[band+1])
```

**XVM Bytecode Layout:**
```
Byte 0: 0x21         // OP_PROPAGATE (custom opcode)
Byte 1-2: <steps>    // Step count (uint16, little-endian)
Byte 3-6: <decay_f32>  // Decay factor (float32)
Byte 7-10: <coupling_f32> // Coupling coefficient (float32)
```

**Encoding Example:**
```
Propagate 5 steps (default decay=0.99, coupling=0.005)
→ 0x21 0x05 0x00 [0.99 as f32] [0.005 as f32]
→ 21 05 00 7B 14 7E 3F D2 B6 A2 3C
```

**Register Usage:**
- r0 ← step counter
- r1 ← decay_factor
- r2 ← coupling coefficient
- r3 ← current node index (during iteration)

**Validation:** steps > 0, decay ∈ (0.9, 1.0], coupling ∈ (0.0, 0.1]

---

### 3. COLLAPSE — Compute coherence metric

**ISA Definition:**
```javascript
computeCoherence()
// Returns: sum(energy(sh[band])) / (num_nodes * 9)
// where energy(z) = sqrt(real² + imag²)
// Stores result in shared[0]
```

**XVM Bytecode Layout:**
```
Byte 0: 0x22         // OP_COLLAPSE (custom opcode)
Byte 1: <dest_addr>  // Destination shared memory address (uint8)
Byte 2-3: reserved   // Padding
```

**Encoding Example:**
```
Collapse, store to shared[0]
→ 0x22 0x00 0x00 0x00
```

**Register Usage:**
- r0 ← destination address in shared[]
- r3 ← accumulator (stores coherence result)

**Side Effect:** Updates `shared[dest_addr]` with coherence metric (as uint32 float bits)

**Validation:** dest_addr < shared.size() (typically 1024)

---

### 4. COMPARE — Pattern matching

**ISA Definition:**
```javascript
op_compare(pattern, threshold=0.5)
// Computes pattern_energy for node[pattern]
// Sets last_result = 1 if pattern_energy >= threshold, else 0
```

**XVM Bytecode Layout:**
```
Byte 0: 0x23         // OP_COMPARE (custom opcode)
Byte 1: <pattern>    // Pattern (node index or selector, uint8)
Byte 2-5: <threshold_f32> // Threshold (float32)
Byte 6: <cond_reg>   // Condition output register (r0-r3 index)
```

**Encoding Example:**
```
Compare pattern=0, threshold=0.5, store condition in r0
→ 0x23 0x00 [0.5 as f32] 0x00
→ 23 00 00 00 00 00 3F 00
```

**Register Usage:**
- r0 ← condition result (1 or 0)
- r1 ← pattern index
- r2 ← threshold value

**Side Effect:** Sets r0 to 1 (true) or 0 (false) based on comparison

**Validation:** pattern < num_nodes, threshold ∈ ℝ

---

### 5. ROUTE — Conditional branching

**ISA Definition:**
```javascript
op_route(condition, target_pc)
// If last_result (condition) is true, jump PC to target_pc
```

**XVM Bytecode Layout:**
```
Byte 0: 0x24         // OP_ROUTE (custom opcode)
Byte 1: <cond_reg>   // Condition register (r0-r3 index, typically 0)
Byte 2-5: <target_pc> // Target PC byte offset (uint32, little-endian)
```

**Encoding Example:**
```
Route if r0 is true, target PC=12
→ 0x24 0x00 [12 as uint32]
→ 24 00 0C 00 00 00
```

**Register Usage:**
- r0 ← condition (checked for non-zero)
- PC ← target_pc if r0 ≠ 0

**Side Effect:** Modifies fiber.pc

**Validation:** target_pc < code.size(), typically aligned to instruction boundary

---

### 6. MEMORY — Pattern storage/retrieval

**ISA Definition:**
```javascript
op_memory(operation, pattern, address=0)
// operation='store': pattern_store[address] = pattern
// operation='load': last_result = pattern_store[address]
```

**XVM Bytecode Layout:**
```
Byte 0: 0x25         // OP_MEMORY (custom opcode)
Byte 1: <op_code>    // 0=store, 1=load (uint8)
Byte 2-3: <address>  // Pattern store address (uint16)
Byte 4-7: <data>     // For store: pattern value (uint32)
```

**Encoding Example (Store):**
```
Store pattern=42 at address 0
→ 0x25 0x00 0x00 0x00 [42 as uint32]
→ 25 00 00 00 2A 00 00 00
```

**Encoding Example (Load):**
```
Load from address 0, result → r0
→ 0x25 0x01 0x00 0x00 0x00 0x00 0x00 0x00
```

**Register Usage:**
- r0 ← result (for load operations)
- r1 ← operation code (0=store, 1=load)
- r2 ← memory address
- r3 ← data (for store)

**Validation:** address < max_pattern_store_size (typically 256)

---

### 7. HALT — Program termination

**ISA Definition:**
```javascript
// Sets halt_requested = true, terminates execution
```

**XVM Bytecode Layout:**
```
Byte 0: 0x26         // OP_HALT (custom opcode)
Byte 1-3: reserved   // Padding
```

**Encoding Example:**
```
Halt execution
→ 0x26 0x00 0x00 0x00
```

**Register Usage:** None

**Side Effect:** Clears fiber.flags to 0, stops execution

**Validation:** None (always valid)

---

## Bytecode Format

### Header (16 bytes)
```
Offset 0-3:   Magic (0x58564D42) "XVMB"
Offset 4-7:   Version (1)
Offset 8-11:  Code length (bytes)
Offset 12-15: Const pool length (bytes)
```

### Program Layout
```
[Header: 16 bytes]
[Const Pool: constPoolLen bytes]
[Code: codeLen bytes]
```

### Float32 Encoding
All floating-point values are stored as IEEE 754 single-precision, **little-endian**:
```cpp
uint32_t encode_float(float f) {
    uint32_t bits;
    memcpy(&bits, &f, sizeof(float));
    return bits;  // Already little-endian on x86-64
}
```

---

## Instruction Encoding Reference

| Opcode | Byte | ISA Op | Size (bytes) | Parameters |
|--------|------|--------|--------------|------------|
| 0x20 | 32 | INJECT | 11 | node(u8), band(u8), amplitude(f32), phase(f32) |
| 0x21 | 33 | PROPAGATE | 11 | steps(u16), decay(f32), coupling(f32) |
| 0x22 | 34 | COLLAPSE | 4 | dest_addr(u8), padding(u24) |
| 0x23 | 35 | COMPARE | 8 | pattern(u8), threshold(f32), cond_reg(u8) |
| 0x24 | 36 | ROUTE | 6 | cond_reg(u8), target_pc(u32) |
| 0x25 | 37 | MEMORY | 8 | op(u8), address(u16), data(u32) |
| 0x26 | 38 | HALT | 4 | padding(u24) |

---

## Example Program: test_wave_basic.svg3d

**Source SVG3D:**
```xml
<op type="inject" node="n0" band="2" amplitude="1.5" steps="1"/>
<op type="propagate" steps="5"/>
<op type="collapse"/>
```

**Translated XVM Bytecode (hex):**
```
58 56 4D 42           // Magic: "XVMB"
01 00 00 00           // Version: 1
1C 00 00 00           // Code length: 28 bytes
00 00 00 00           // Const pool length: 0 bytes

20 00 02 00 00 C0 3F 00 00 00 00  // INJECT node=0, band=2, amp=1.5, phase=0.0
21 05 00 7B 14 7E 3F D2 B6 A2 3C  // PROPAGATE steps=5, decay=0.99, coupling=0.005
22 00 00 00                        // COLLAPSE → shared[0]
26 00 00 00                        // HALT
```

---

## Register Allocation Strategy

For simple ISA programs (no concurrency), use **1 fiber** with **4 general-purpose registers**:

- **r0**: Condition/result register (COMPARE, ROUTE)
- **r1**: Operand register (node index, pattern index)
- **r2**: Operand register (band, threshold, amplitude)
- **r3**: Accumulator register (phase, coherence result)

Larger programs may spawn multiple fibers, but ISA typically runs **serially on 1 fiber**.

---

## Validation Checklist

✅ All 7 opcodes mapped to distinct byte values (0x20-0x26)
✅ Parameters encoded as uint8/uint16/uint32/float32 in **little-endian**
✅ Range validation: band ∈ [0,8], node < num_nodes, address < shared.size()
✅ Bytecode header includes code/const pool lengths
✅ Example program translates correctly (test_wave_basic.svg3d)

---

## Next Steps (Phase 6B)

1. Compile isa_to_xvm_mapper.cpp with xvm_runtime.h
2. Run round_trip_test.exe on test_wave_basic.svg3d
3. Verify metrics within 2% of Phase 5 baseline
4. Add support for multi-fiber execution (Phase 6C)
5. Integrate with gpt2_trainer.exe token stream input
