#include "isa_to_xvm_mapper.h"
#include <cstring>
#include <algorithm>

// ===== XVM Opcode Definitions =====
static constexpr uint8_t kOpInject = 0x20;
static constexpr uint8_t kOpPropagate = 0x21;
static constexpr uint8_t kOpCollapse = 0x22;
static constexpr uint8_t kOpCompare = 0x23;
static constexpr uint8_t kOpRoute = 0x24;
static constexpr uint8_t kOpMemory = 0x25;
static constexpr uint8_t kOpHalt = 0x26;

// ===== Magic header for XVM bytecode =====
static constexpr uint32_t kXVMMagic = 0x424D5658;  // "XVMB" in little-endian

ISAtoXVMMapper::ISAtoXVMMapper() : last_error_("") {}

std::vector<uint8_t> ISAtoXVMMapper::encode_float(float f) {
    std::vector<uint8_t> bytes(4);
    std::memcpy(bytes.data(), &f, sizeof(float));
    return bytes;
}

std::vector<uint8_t> ISAtoXVMMapper::encode_uint16(uint16_t val) {
    std::vector<uint8_t> bytes(2);
    bytes[0] = static_cast<uint8_t>(val & 0xFF);
    bytes[1] = static_cast<uint8_t>((val >> 8) & 0xFF);
    return bytes;
}

std::vector<uint8_t> ISAtoXVMMapper::encode_uint32(uint32_t val) {
    std::vector<uint8_t> bytes(4);
    bytes[0] = static_cast<uint8_t>(val & 0xFF);
    bytes[1] = static_cast<uint8_t>((val >> 8) & 0xFF);
    bytes[2] = static_cast<uint8_t>((val >> 16) & 0xFF);
    bytes[3] = static_cast<uint8_t>((val >> 24) & 0xFF);
    return bytes;
}

uint8_t ISAtoXVMMapper::get_xvm_opcode_byte(const std::string& isa_opcode) {
    if (isa_opcode == "INJECT") return kOpInject;
    if (isa_opcode == "PROPAGATE") return kOpPropagate;
    if (isa_opcode == "COLLAPSE") return kOpCollapse;
    if (isa_opcode == "COMPARE") return kOpCompare;
    if (isa_opcode == "ROUTE") return kOpRoute;
    if (isa_opcode == "MEMORY") return kOpMemory;
    if (isa_opcode == "HALT") return kOpHalt;
    return 0xFF;  // Invalid
}

bool ISAtoXVMMapper::validate_opcode(const std::string& opcode) {
    return opcode == "INJECT" || opcode == "PROPAGATE" || opcode == "COLLAPSE" ||
           opcode == "COMPARE" || opcode == "ROUTE" || opcode == "MEMORY" ||
           opcode == "HALT";
}

bool ISAtoXVMMapper::validate_inject(const ISAInstruction& ins) {
    if (ins.band < 0 || ins.band >= 9) {
        last_error_ = "INJECT: band must be in [0, 8]";
        return false;
    }
    if (ins.node < 0 || ins.node > 255) {
        last_error_ = "INJECT: node must be in [0, 255]";
        return false;
    }
    // Amplitude and phase: no strict bounds, allow any float
    return true;
}

bool ISAtoXVMMapper::validate_propagate(const ISAInstruction& ins) {
    if (ins.steps <= 0) {
        last_error_ = "PROPAGATE: steps must be > 0";
        return false;
    }
    if (ins.decay <= 0.9f || ins.decay > 1.0f) {
        last_error_ = "PROPAGATE: decay should be in (0.9, 1.0]";
        return false;
    }
    if (ins.coupling < 0.0f || ins.coupling > 0.1f) {
        last_error_ = "PROPAGATE: coupling should be in [0.0, 0.1]";
        return false;
    }
    return true;
}

bool ISAtoXVMMapper::validate_collapse(const ISAInstruction& ins) {
    if (ins.dest_addr < 0 || ins.dest_addr > 255) {
        last_error_ = "COLLAPSE: dest_addr must be in [0, 255]";
        return false;
    }
    return true;
}

bool ISAtoXVMMapper::validate_compare(const ISAInstruction& ins) {
    if (ins.pattern < 0 || ins.pattern > 255) {
        last_error_ = "COMPARE: pattern must be in [0, 255]";
        return false;
    }
    if (ins.cond_reg < 0 || ins.cond_reg > 3) {
        last_error_ = "COMPARE: cond_reg must be in [0, 3]";
        return false;
    }
    return true;
}

bool ISAtoXVMMapper::validate_route(const ISAInstruction& ins) {
    if (ins.cond_reg < 0 || ins.cond_reg > 3) {
        last_error_ = "ROUTE: cond_reg must be in [0, 3]";
        return false;
    }
    if (ins.target_pc < 0) {
        last_error_ = "ROUTE: target_pc must be >= 0";
        return false;
    }
    return true;
}

bool ISAtoXVMMapper::validate_memory(const ISAInstruction& ins) {
    if (ins.memory_op != "store" && ins.memory_op != "load") {
        last_error_ = "MEMORY: operation must be 'store' or 'load'";
        return false;
    }
    if (ins.address < 0 || ins.address > 65535) {
        last_error_ = "MEMORY: address must be in [0, 65535]";
        return false;
    }
    return true;
}

bool ISAtoXVMMapper::validate_halt(const ISAInstruction& ins) {
    // HALT has no parameters to validate
    (void)ins;
    return true;
}

std::vector<uint8_t> ISAtoXVMMapper::encode_inject(const ISAInstruction& ins) {
    std::vector<uint8_t> bytecode;
    bytecode.push_back(kOpInject);
    bytecode.push_back(static_cast<uint8_t>(ins.node));
    bytecode.push_back(static_cast<uint8_t>(ins.band));
    
    // Amplitude (float32, little-endian)
    auto amp_bytes = encode_float(ins.amplitude);
    bytecode.insert(bytecode.end(), amp_bytes.begin(), amp_bytes.end());
    
    // Phase (float32, little-endian)
    auto phase_bytes = encode_float(ins.phase);
    bytecode.insert(bytecode.end(), phase_bytes.begin(), phase_bytes.end());
    
    return bytecode;
}

std::vector<uint8_t> ISAtoXVMMapper::encode_propagate(const ISAInstruction& ins) {
    std::vector<uint8_t> bytecode;
    bytecode.push_back(kOpPropagate);
    
    // Steps (uint16, little-endian)
    auto steps_bytes = encode_uint16(static_cast<uint16_t>(ins.steps));
    bytecode.insert(bytecode.end(), steps_bytes.begin(), steps_bytes.end());
    
    // Decay (float32, little-endian)
    auto decay_bytes = encode_float(ins.decay);
    bytecode.insert(bytecode.end(), decay_bytes.begin(), decay_bytes.end());
    
    // Coupling (float32, little-endian)
    auto coupling_bytes = encode_float(ins.coupling);
    bytecode.insert(bytecode.end(), coupling_bytes.begin(), coupling_bytes.end());
    
    return bytecode;
}

std::vector<uint8_t> ISAtoXVMMapper::encode_collapse(const ISAInstruction& ins) {
    std::vector<uint8_t> bytecode;
    bytecode.push_back(kOpCollapse);
    bytecode.push_back(static_cast<uint8_t>(ins.dest_addr));
    bytecode.push_back(0x00);  // Padding
    bytecode.push_back(0x00);  // Padding
    
    return bytecode;
}

std::vector<uint8_t> ISAtoXVMMapper::encode_compare(const ISAInstruction& ins) {
    std::vector<uint8_t> bytecode;
    bytecode.push_back(kOpCompare);
    bytecode.push_back(static_cast<uint8_t>(ins.pattern));
    
    // Threshold (float32, little-endian)
    auto threshold_bytes = encode_float(ins.threshold);
    bytecode.insert(bytecode.end(), threshold_bytes.begin(), threshold_bytes.end());
    
    // Condition register index
    bytecode.push_back(static_cast<uint8_t>(ins.cond_reg));
    
    return bytecode;
}

std::vector<uint8_t> ISAtoXVMMapper::encode_route(const ISAInstruction& ins) {
    std::vector<uint8_t> bytecode;
    bytecode.push_back(kOpRoute);
    bytecode.push_back(static_cast<uint8_t>(ins.cond_reg));
    
    // Target PC (uint32, little-endian)
    auto target_bytes = encode_uint32(static_cast<uint32_t>(ins.target_pc));
    bytecode.insert(bytecode.end(), target_bytes.begin(), target_bytes.end());
    
    return bytecode;
}

std::vector<uint8_t> ISAtoXVMMapper::encode_memory(const ISAInstruction& ins) {
    std::vector<uint8_t> bytecode;
    bytecode.push_back(kOpMemory);
    
    // Operation: 0 = store, 1 = load
    uint8_t op_code = (ins.memory_op == "store") ? 0 : 1;
    bytecode.push_back(op_code);
    
    // Address (uint16, little-endian)
    auto addr_bytes = encode_uint16(static_cast<uint16_t>(ins.address));
    bytecode.insert(bytecode.end(), addr_bytes.begin(), addr_bytes.end());
    
    // Data (uint32, little-endian)
    auto data_bytes = encode_uint32(ins.data);
    bytecode.insert(bytecode.end(), data_bytes.begin(), data_bytes.end());
    
    return bytecode;
}

std::vector<uint8_t> ISAtoXVMMapper::encode_halt(const ISAInstruction& ins) {
    (void)ins;
    std::vector<uint8_t> bytecode;
    bytecode.push_back(kOpHalt);
    bytecode.push_back(0x00);  // Padding
    bytecode.push_back(0x00);  // Padding
    bytecode.push_back(0x00);  // Padding
    
    return bytecode;
}

std::vector<uint8_t> ISAtoXVMMapper::encode_instruction(const ISAInstruction& ins) {
    if (ins.opcode == "INJECT") {
        if (!validate_inject(ins)) return {};
        return encode_inject(ins);
    } else if (ins.opcode == "PROPAGATE") {
        if (!validate_propagate(ins)) return {};
        return encode_propagate(ins);
    } else if (ins.opcode == "COLLAPSE") {
        if (!validate_collapse(ins)) return {};
        return encode_collapse(ins);
    } else if (ins.opcode == "COMPARE") {
        if (!validate_compare(ins)) return {};
        return encode_compare(ins);
    } else if (ins.opcode == "ROUTE") {
        if (!validate_route(ins)) return {};
        return encode_route(ins);
    } else if (ins.opcode == "MEMORY") {
        if (!validate_memory(ins)) return {};
        return encode_memory(ins);
    } else if (ins.opcode == "HALT") {
        if (!validate_halt(ins)) return {};
        return encode_halt(ins);
    }
    
    last_error_ = "Unknown opcode: " + ins.opcode;
    return {};
}

std::vector<uint8_t> ISAtoXVMMapper::translate(const std::vector<ISAInstruction>& isa_instructions) {
    last_error_.clear();
    
    // Encode all instructions
    std::vector<uint8_t> code;
    for (const auto& ins : isa_instructions) {
        auto encoded = encode_instruction(ins);
        if (encoded.empty() && !last_error_.empty()) {
            return {};  // Validation error
        }
        code.insert(code.end(), encoded.begin(), encoded.end());
    }
    
    // Build XVM bytecode with header
    std::vector<uint8_t> bytecode;
    
    // Header: Magic (uint32)
    auto magic_bytes = encode_uint32(kXVMMagic);
    bytecode.insert(bytecode.end(), magic_bytes.begin(), magic_bytes.end());
    
    // Header: Version (uint32)
    auto version_bytes = encode_uint32(1);
    bytecode.insert(bytecode.end(), version_bytes.begin(), version_bytes.end());
    
    // Header: Code length (uint32)
    auto code_len_bytes = encode_uint32(static_cast<uint32_t>(code.size()));
    bytecode.insert(bytecode.end(), code_len_bytes.begin(), code_len_bytes.end());
    
    // Header: Const pool length (uint32) - for now, always 0
    auto const_pool_len_bytes = encode_uint32(0);
    bytecode.insert(bytecode.end(), const_pool_len_bytes.begin(), const_pool_len_bytes.end());
    
    // Append const pool (empty for now)
    // (no bytes to append)
    
    // Append code
    bytecode.insert(bytecode.end(), code.begin(), code.end());
    
    return bytecode;
}
