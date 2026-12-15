#include "gpu_parity_validator.h"
#include "gpu_opcode_dispatcher.h"
#include <cstdio>
#include <cmath>
#include <vector>
#include <algorithm>

// Simple parity validator - node-level comparison only
class SimpleParityValidator
{
public:
    struct Result
    {
        float max_error;
        float mean_error;
        int error_count;
        int total_nodes;
        bool passed;
    };

    static float compute_node_distance(const SHNodeCPU& cpu, const GPUSHNode& gpu)
    {
        float sum_sq = 0.0f;
        for (int i = 0; i < SH_BANDS; i++)
        {
            float cpu_cos = cpu.sh[i].x;
            float cpu_sin = cpu.sh[i].y;
            float gpu_cos = gpu.sh[i * 2];
            float gpu_sin = gpu.sh[i * 2 + 1];
            
            float d_cos = cpu_cos - gpu_cos;
            float d_sin = cpu_sin - gpu_sin;
            sum_sq += d_cos * d_cos + d_sin * d_sin;
        }
        return sqrtf(sum_sq);
    }

    static Result validate(
        OpticalProcessor* cpu_proc,
        GPUOpcodeDispatcher* gpu_disp,
        const std::vector<Instruction>& program,
        float error_threshold = 0.5f)
    {
        Result r = {};
        r.passed = false;
        r.max_error = 0.0f;
        r.mean_error = 0.0f;
        r.error_count = 0;

        if (!cpu_proc || !gpu_disp) return r;

        size_t node_count = cpu_proc->getNodeCount();
        r.total_nodes = (int)node_count;

        if (node_count == 0) return r;

        // Save initial state
        std::vector<SHNodeCPU> init_state(node_count);
        auto& vm_field = const_cast<std::vector<SHNodeCPU>&>(cpu_proc->getSHNodes());
        for (size_t i = 0; i < node_count; i++)
            init_state[i] = vm_field[i];

        // CPU execution
        printf("CPU: Executing %zu instructions...\n", program.size());
        for (const auto& instr : program)
        {
            cpu_proc->executeInstruction(instr);
        }

        // GPU execution
        printf("GPU: Executing %zu instructions...\n", program.size());
        if (!gpu_disp->execute_program(program))
        {
            printf("GPU execution failed\n");
            return r;
        }

        // Get results
        const auto& cpu_result = cpu_proc->getNodes();
        std::vector<GPUSHNode> gpu_result = gpu_disp->get_node_state();

        if (gpu_result.empty())
        {
            printf("GPU result is empty\n");
            return r;
        }

        // Compare
        float total_error = 0.0f;
        for (size_t i = 0; i < node_count && i < gpu_result.size(); i++)
        {
            float error = compute_node_distance(cpu_result[i], gpu_result[i]);
            r.max_error = fmaxf(r.max_error, error);
            total_error += error;

            if (error > error_threshold)
                r.error_count++;
        }

        r.mean_error = total_error / (float)node_count;
        r.passed = (r.mean_error < error_threshold);

        // Print summary
        printf("\nSimple Parity Results:\n");
        printf("  Nodes: %d\n", r.total_nodes);
        printf("  Max error: %.4f\n", r.max_error);
        printf("  Mean error: %.4f\n", r.mean_error);
        printf("  Errors > threshold: %d/%d\n", r.error_count, r.total_nodes);
        printf("  Passed: %s\n", r.passed ? "YES" : "NO");

        return r;
    }
};

// Command-line test
int simple_parity_test()
{
    printf("=== Simple GPU Parity Validator ===\n");

    // Create processor
    OpticalProcessor cpu_proc;
    cpu_proc.initializeNodes(162);

    // Create dispatcher
    GPUOpcodeDispatcher gpu_disp;
    if (!gpu_disp.init())
    {
        printf("GPU init failed\n");
        return 1;
    }

    // Test program
    std::vector<Instruction> program;
    
    Instruction inject = {};
    inject.op = 1; // OP_INJECT
    inject.a = 0;
    inject.b = 2;
    inject.f[0] = 1.0f;
    program.push_back(inject);

    Instruction prop = {};
    prop.op = 2; // OP_PROPAGATE
    prop.a = 5;
    program.push_back(prop);

    Instruction collapse = {};
    collapse.op = 8; // OP_COLLAPSE
    program.push_back(collapse);

    Instruction halt = {};
    halt.op = 7; // OP_HALT
    program.push_back(halt);

    // Validate
    auto result = SimpleParityValidator::validate(&cpu_proc, &gpu_disp, program, 0.5f);

    return result.passed ? 0 : 1;
}
