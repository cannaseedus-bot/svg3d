#pragma once

#include <vector>
#include "vm_instruction.h"
#include "optical_processor.h"
#include "gpu_opcode_dispatcher.h"

struct ParityTestResult
{
    bool passed;
    float max_error;
    float mean_error;
    float gpu_time_ms;
    float cpu_time_ms;
    float speedup;
    int error_count;  // nodes with error > threshold
};

class GPUParityValidator
{
public:
    // Run full parity test: same program on CPU and GPU, compare outputs
    static ParityTestResult validate_program(
        OpticalProcessor* cpu_processor,
        GPUOpcodeDispatcher* gpu_dispatcher,
        const std::vector<Instruction>& program,
        int propagation_steps = 60,
        float error_threshold = 0.001f
    );

    // Helper: compute error between CPU and GPU node states
    static float compute_node_error(const SHNodeCPU& cpu_node, const GPUSHNode& gpu_node);

    // Helper: measure execution time
    static float measure_time_cpu_execution(OpticalProcessor* proc, const std::vector<Instruction>& prog);
    static float measure_time_gpu_execution(GPUOpcodeDispatcher* gpu, int iterations = 1);

    // Print detailed parity report
    static void print_report(const ParityTestResult& result);
};
