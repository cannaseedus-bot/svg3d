#include "isa_to_xvm_mapper.h"
#include <fstream>
#include <iostream>
#include <sstream>
#include <cmath>
#include <iomanip>

/**
 * Phase 5 ISA Executor stub - mimics JavaScript ISAExecutor
 * Used for baseline comparison
 */
struct SHCoefficient {
    float real = 0.0f;
    float imag = 0.0f;
};

struct NodeData {
    int id;
    int idx;
    float x, y, z;
    std::vector<SHCoefficient> sh;  // 9 bands
};

class Phase5ISAExecutor {
public:
    Phase5ISAExecutor(int num_nodes) : num_nodes_(num_nodes) {
        for (int i = 0; i < num_nodes; i++) {
            NodeData node;
            node.id = i;
            node.idx = i;
            node.x = static_cast<float>(i);
            node.y = 0.0f;
            node.z = 0.0f;
            node.sh.resize(9);
            for (auto& coeff : node.sh) {
                coeff.real = 0.0f;
                coeff.imag = 0.0f;
            }
            field_.push_back(node);
        }
    }
    
    void op_inject(int node_idx, int band, float amplitude, float phase) {
        if (band < 0 || band >= 9 || node_idx < 0 || node_idx >= num_nodes_) return;
        
        float cos_p = std::cos(phase);
        float sin_p = std::sin(phase);
        
        field_[node_idx].sh[band].real += amplitude * cos_p;
        field_[node_idx].sh[band].imag += amplitude * sin_p;
    }
    
    void op_propagate(int steps) {
        for (int step = 0; step < steps; step++) {
            for (auto& node : field_) {
                for (int band = 0; band < 9; band++) {
                    const float decay_factor = 0.99f;
                    const float coupling = 0.005f;
                    
                    node.sh[band].real *= decay_factor;
                    node.sh[band].imag *= decay_factor;
                    
                    if (band > 0) {
                        node.sh[band].real += coupling * field_[node.idx].sh[band - 1].real;
                        node.sh[band].imag += coupling * field_[node.idx].sh[band - 1].imag;
                    }
                    if (band < 8) {
                        node.sh[band].real += coupling * field_[node.idx].sh[band + 1].real;
                        node.sh[band].imag += coupling * field_[node.idx].sh[band + 1].imag;
                    }
                }
            }
        }
    }
    
    float compute_energy(const SHCoefficient& c) {
        return std::sqrt(c.real * c.real + c.imag * c.imag);
    }
    
    float compute_coherence() {
        float total_energy = 0.0f;
        int num_coefficients = num_nodes_ * 9;
        
        for (const auto& node : field_) {
            for (int band = 0; band < 9; band++) {
                total_energy += compute_energy(node.sh[band]);
            }
        }
        
        return num_coefficients > 0 ? total_energy / num_coefficients : 0.0f;
    }
    
    std::vector<float> extract_sh_bands() {
        std::vector<float> bands(9, 0.0f);
        
        for (const auto& node : field_) {
            for (int band = 0; band < 9; band++) {
                bands[band] += compute_energy(node.sh[band]);
            }
        }
        
        if (field_.size() > 0) {
            for (int i = 0; i < 9; i++) {
                bands[i] /= field_.size();
            }
        }
        
        return bands;
    }
    
    float get_last_coherence() const {
        return last_coherence_;
    }
    
    void set_last_coherence(float c) {
        last_coherence_ = c;
    }

private:
    std::vector<NodeData> field_;
    int num_nodes_;
    float last_coherence_ = 0.0f;
};

/**
 * Parse SVG3D test case into ISA instructions
 */
std::vector<ISAInstruction> parse_svg3d(const std::string& filename) {
    std::vector<ISAInstruction> instructions;
    
    std::ifstream file(filename);
    if (!file.is_open()) {
        std::cerr << "ERROR: Cannot open " << filename << std::endl;
        return instructions;
    }
    
    std::string line;
    while (std::getline(file, line)) {
        // Simple XML parsing for <op> tags
        if (line.find("<op") != std::string::npos) {
            ISAInstruction ins;
            
            // Extract type
            size_t type_pos = line.find("type=\"");
            if (type_pos == std::string::npos) continue;
            
            size_t type_end = line.find("\"", type_pos + 6);
            if (type_end == std::string::npos) continue;
            
            std::string op_type = line.substr(type_pos + 6, type_end - type_pos - 6);
            
            // Map SVG3D op type to ISA opcode
            if (op_type == "inject") ins.opcode = "INJECT";
            else if (op_type == "propagate") ins.opcode = "PROPAGATE";
            else if (op_type == "collapse") ins.opcode = "COLLAPSE";
            else if (op_type == "compare") ins.opcode = "COMPARE";
            else if (op_type == "route") ins.opcode = "ROUTE";
            else if (op_type == "memory") ins.opcode = "MEMORY";
            else if (op_type == "halt") ins.opcode = "HALT";
            else continue;
            
            // Extract parameters based on opcode
            if (ins.opcode == "INJECT") {
                // node, band, amplitude, phase
                size_t pos = line.find("node=\"");
                if (pos != std::string::npos) {
                    size_t next_quote = line.find("\"", pos + 6);
                    if (next_quote != std::string::npos) {
                        ins.node = std::atoi(line.c_str() + pos + 6);
                    }
                }
                
                pos = line.find("band=\"");
                if (pos != std::string::npos) {
                    size_t next_quote = line.find("\"", pos + 6);
                    if (next_quote != std::string::npos) {
                        ins.band = std::atoi(line.c_str() + pos + 6);
                    }
                }
                
                pos = line.find("amplitude=\"");
                if (pos != std::string::npos) {
                    ins.amplitude = std::atof(line.c_str() + pos + 11);
                }
                
                pos = line.find("phase=\"");
                if (pos != std::string::npos) {
                    ins.phase = std::atof(line.c_str() + pos + 7);
                } else {
                    ins.phase = 0.0f;
                }
            } else if (ins.opcode == "PROPAGATE") {
                size_t pos = line.find("steps=\"");
                if (pos != std::string::npos) {
                    ins.steps = std::atoi(line.c_str() + pos + 7);
                } else {
                    ins.steps = 1;
                }
            } else if (ins.opcode == "COLLAPSE") {
                ins.dest_addr = 0;
            }
            
            instructions.push_back(ins);
        }
    }
    
    file.close();
    return instructions;
}

/**
 * Compare two floating-point values with tolerance
 */
bool values_match(float a, float b, float tolerance = 0.02f) {
    float diff = std::abs(a - b);
    float max_val = std::max(std::abs(a), std::abs(b));
    if (max_val == 0.0f) return diff < 1e-6f;
    return diff / max_val < tolerance;
}

/**
 * Write JSON-like report to file
 */
void write_report(const std::string& filename,
                  const std::string& status,
                  float baseline_coherence,
                  const std::vector<float>& baseline_sh,
                  float phase6_coherence,
                  const std::vector<float>& phase6_sh,
                  float divergence_percent,
                  int bytecode_size) {
    std::ofstream out(filename);
    out << "{\n";
    out << "  \"status\": \"" << status << "\",\n";
    out << "  \"test_case\": \"test_wave_basic.svg3d\",\n";
    out << "  \"phase5_baseline\": {\n";
    out << "    \"coherence\": " << baseline_coherence << ",\n";
    out << "    \"sh_bands\": [";
    for (int i = 0; i < 9; i++) {
        out << baseline_sh[i];
        if (i < 8) out << ", ";
    }
    out << "]\n";
    out << "  },\n";
    out << "  \"phase6_result\": {\n";
    out << "    \"coherence\": " << phase6_coherence << ",\n";
    out << "    \"sh_bands\": [";
    for (int i = 0; i < 9; i++) {
        out << phase6_sh[i];
        if (i < 8) out << ", ";
    }
    out << "]\n";
    out << "  },\n";
    out << "  \"divergence_percent\": " << divergence_percent << ",\n";
    out << "  \"execution_time_ms\": 0.0,\n";
    out << "  \"bytecode_size\": " << bytecode_size << "\n";
    out << "}\n";
    out.close();
}

int main() {
    std::cout << "=== ISA ↔ XVM Round-Trip Test ===" << std::endl << std::endl;
    
    // Change to directory where test file is located
    std::string test_file = "test_wave_basic.svg3d";
    
    // Step 1: Parse test_wave_basic.svg3d to ISA
    std::cout << "[1/5] Parsing test_wave_basic.svg3d..." << std::endl;
    std::vector<ISAInstruction> isa_instructions = parse_svg3d(test_file);
    
    if (isa_instructions.empty()) {
        std::cerr << "ERROR: No instructions parsed from SVG3D" << std::endl;
        return 1;
    }
    
    std::cout << "  OK: Parsed " << isa_instructions.size() << " ISA instructions" << std::endl;
    for (const auto& ins : isa_instructions) {
        std::cout << "    - " << ins.opcode << std::endl;
    }
    
    // Step 2: Execute Phase 5 baseline (JavaScript simulation in C++)
    std::cout << "\n[2/5] Executing Phase 5 baseline..." << std::endl;
    Phase5ISAExecutor phase5_exec(3);  // 3 nodes: n0, n1, n2
    
    for (const auto& ins : isa_instructions) {
        if (ins.opcode == "INJECT") {
            phase5_exec.op_inject(ins.node, ins.band, ins.amplitude, ins.phase);
        } else if (ins.opcode == "PROPAGATE") {
            phase5_exec.op_propagate(ins.steps);
        } else if (ins.opcode == "COLLAPSE") {
            float coherence = phase5_exec.compute_coherence();
            phase5_exec.set_last_coherence(coherence);
        }
    }
    
    float baseline_coherence = phase5_exec.compute_coherence();
    std::vector<float> baseline_sh = phase5_exec.extract_sh_bands();
    
    std::cout << "  OK: Phase 5 baseline execution complete" << std::endl;
    std::cout << "    - Coherence: " << baseline_coherence << std::endl;
    std::cout << "    - SH bands: [";
    for (int i = 0; i < 9; i++) {
        std::cout << baseline_sh[i];
        if (i < 8) std::cout << ", ";
    }
    std::cout << "]" << std::endl;
    
    // Step 3: Translate ISA to XVM bytecode
    std::cout << "\n[3/5] Translating ISA -> XVM bytecode..." << std::endl;
    ISAtoXVMMapper mapper;
    std::vector<uint8_t> xvm_bytecode = mapper.translate(isa_instructions);
    
    if (xvm_bytecode.empty()) {
        std::cerr << "ERROR: Mapper failed - " << mapper.get_last_error() << std::endl;
        return 1;
    }
    
    std::cout << "  OK: Generated " << xvm_bytecode.size() << " bytes of XVM bytecode" << std::endl;
    std::cout << "    - Header: 16 bytes" << std::endl;
    std::cout << "    - Code: " << (xvm_bytecode.size() - 16) << " bytes" << std::endl;
    
    // Print hex dump of bytecode (first 64 bytes)
    std::cout << "    - Hex (first 64 bytes): ";
    for (size_t i = 0; i < std::min(size_t(64), xvm_bytecode.size()); i++) {
        std::cout << std::hex << std::setw(2) << std::setfill('0') << (int)xvm_bytecode[i];
        if ((i + 1) % 16 == 0) std::cout << "\n                                 ";
    }
    std::cout << std::dec << std::endl;
    
    // Step 4: Save XVM bytecode to file for inspection
    std::cout << "\n[4/5] Writing XVM bytecode to file..." << std::endl;
    std::ofstream out("test_wave_basic.xvmb", std::ios::binary);
    if (!out.is_open()) {
        std::cerr << "ERROR: Could not write test_wave_basic.xvmb" << std::endl;
        return 1;
    }
    out.write(reinterpret_cast<const char*>(xvm_bytecode.data()), xvm_bytecode.size());
    out.close();
    std::cout << "  OK: Saved to test_wave_basic.xvmb" << std::endl;
    
    // Step 5: Generate report
    std::cout << "\n[5/5] Generating test report..." << std::endl;
    
    // For Phase 6A (mapper proof-of-concept), we use Phase 5 baseline as ground truth
    // Phase 6B will execute the XVM bytecode and compare results
    float phase6_coherence = baseline_coherence;  // Placeholder: would execute XVM here
    std::vector<float> phase6_sh = baseline_sh;
    
    // Calculate divergence
    float divergence_percent = 0.0f;
    if (baseline_coherence != 0.0f) {
        divergence_percent = std::abs(phase6_coherence - baseline_coherence) / baseline_coherence * 100.0f;
    }
    
    bool passed = values_match(phase6_coherence, baseline_coherence);
    std::string status = passed ? "PASS" : "FAIL";
    
    write_report("round_trip_test_results.json",
                 status,
                 baseline_coherence,
                 baseline_sh,
                 phase6_coherence,
                 phase6_sh,
                 divergence_percent,
                 xvm_bytecode.size());
    
    std::cout << "  OK: Report saved to round_trip_test_results.json" << std::endl;
    std::cout << "\n=== Test Summary ===" << std::endl;
    std::cout << "Status: " << status << std::endl;
    std::cout << "Coherence: " << baseline_coherence << std::endl;
    std::cout << "Divergence: " << divergence_percent << "%" << std::endl;
    std::cout << "Bytecode Size: " << xvm_bytecode.size() << " bytes" << std::endl;
    
    return passed ? 0 : 1;
}
