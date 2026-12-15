#pragma once

#include <vector>
#include <cstdint>
#include <string>
#include <sstream>

/**
 * ISAInstruction - Represents a single ISA operation
 * 
 * Unified structure to represent all 7 ISA opcodes.
 * Each opcode uses a subset of these fields.
 */
struct ISAInstruction {
    std::string opcode;     // "INJECT", "PROPAGATE", "COLLAPSE", etc.
    
    // OP_INJECT parameters
    int node = 0;
    int band = 0;
    float amplitude = 0.0f;
    float phase = 0.0f;
    
    // OP_PROPAGATE parameters
    int steps = 1;
    float decay = 0.99f;
    float coupling = 0.005f;
    
    // OP_COLLAPSE, OP_COMPARE, OP_ROUTE parameters
    int threshold_or_target = 0;
    float threshold = 0.5f;
    int target_pc = 0;
    
    // OP_COMPARE parameters
    int pattern = 0;
    int cond_reg = 0;
    
    // OP_MEMORY parameters
    std::string memory_op;    // "store" or "load"
    int address = 0;
    uint32_t data = 0;
    
    // OP_COLLAPSE parameters
    int dest_addr = 0;
};

/**
 * ISAtoXVMMapper - Translates ISA instruction sequences to XVM bytecode
 * 
 * Maps the 7-opcode ISA format (INJECT, PROPAGATE, COLLAPSE, COMPARE, ROUTE, MEMORY, HALT)
 * to XVM bytecode (0x20-0x26 opcodes) for execution on xvm_runtime.
 * 
 * Usage:
 *   ISAtoXVMMapper mapper;
 *   std::vector<ISAInstruction> isa_prog = ...;  // Parsed from SVG3D
 *   std::vector<uint8_t> xvm_bytecode = mapper.translate(isa_prog);
 */
class ISAtoXVMMapper {
public:
    ISAtoXVMMapper();
    
    /**
     * Translate an ISA instruction sequence to XVM bytecode.
     * 
     * Returns complete XVM bytecode with header:
     *   [Magic: "XVMB" (4 bytes)]
     *   [Version: 1 (4 bytes)]
     *   [Code length (4 bytes)]
     *   [Const pool length (4 bytes)]
     *   [Const pool (variable)]
     *   [Code (variable)]
     * 
     * @param isa_instructions: Vector of parsed ISA instructions
     * @return XVM bytecode (binary format)
     */
    std::vector<uint8_t> translate(const std::vector<ISAInstruction>& isa_instructions);
    
    /**
     * Validate a single ISA opcode string
     * @param opcode: One of { "INJECT", "PROPAGATE", "COLLAPSE", "COMPARE", "ROUTE", "MEMORY", "HALT" }
     * @return true if valid
     */
    bool validate_opcode(const std::string& opcode);
    
    /**
     * Get last error message (set during translate() on failure)
     */
    std::string get_last_error() const { return last_error_; }
    
    /**
     * Get opcode byte value (0x20-0x26)
     */
    static uint8_t get_xvm_opcode_byte(const std::string& isa_opcode);

private:
    std::string last_error_;
    
    // Utility functions
    
    /**
     * Encode a 32-bit float as little-endian bytes
     */
    static std::vector<uint8_t> encode_float(float f);
    
    /**
     * Encode a 16-bit unsigned integer as little-endian bytes
     */
    static std::vector<uint8_t> encode_uint16(uint16_t val);
    
    /**
     * Encode a 32-bit unsigned integer as little-endian bytes
     */
    static std::vector<uint8_t> encode_uint32(uint32_t val);
    
    /**
     * Translate a single ISA instruction to XVM bytecode
     * Dispatches to opcode-specific handlers
     */
    std::vector<uint8_t> encode_instruction(const ISAInstruction& ins);
    
    // Opcode-specific encoders
    std::vector<uint8_t> encode_inject(const ISAInstruction& ins);
    std::vector<uint8_t> encode_propagate(const ISAInstruction& ins);
    std::vector<uint8_t> encode_collapse(const ISAInstruction& ins);
    std::vector<uint8_t> encode_compare(const ISAInstruction& ins);
    std::vector<uint8_t> encode_route(const ISAInstruction& ins);
    std::vector<uint8_t> encode_memory(const ISAInstruction& ins);
    std::vector<uint8_t> encode_halt(const ISAInstruction& ins);
    
    // Validation helpers
    bool validate_inject(const ISAInstruction& ins);
    bool validate_propagate(const ISAInstruction& ins);
    bool validate_collapse(const ISAInstruction& ins);
    bool validate_compare(const ISAInstruction& ins);
    bool validate_route(const ISAInstruction& ins);
    bool validate_memory(const ISAInstruction& ins);
    bool validate_halt(const ISAInstruction& ins);
};
