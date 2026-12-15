#include "gpu_parity_validator.h"
#include "gpu_opcode_dispatcher.h"
#include <cstdio>
#include <cmath>
#include <chrono>
#include <algorithm>

float GPUParityValidator::compute_node_error(const SHNodeCPU& cpu_node, const GPUSHNode& gpu_node)
{
    float error = 0.0f;
    for (int i = 0; i < SH_BANDS; i++)
    {
        float cpu_cos = cpu_node.sh[i].x;
        float cpu_sin = cpu_node.sh[i].y;
        float gpu_cos = gpu_node.sh[i * 2];
        float gpu_sin = gpu_node.sh[i * 2 + 1];
        float d_cos = cpu_cos - gpu_cos;
        float d_sin = cpu_sin - gpu_sin;
        error += d_cos * d_cos + d_sin * d_sin;
    }
    return sqrtf(error);
}

ParityTestResult GPUParityValidator::validate_program(
    OpticalProcessor* cpu_processor,
    GPUOpcodeDispatcher* gpu_dispatcher,
    const std::vector<Instruction>& program,
    int propagation_steps,
    float error_threshold)
{
    ParityTestResult result{};
    result.max_error = 0.0f;
    result.mean_error = 0.0f;
    result.error_count = 0;
    result.passed = false;

    if (!cpu_processor || !gpu_dispatcher)
    {
        printf("ERROR: Invalid processor pointers\n");
        return result;
    }

    const auto& cpu_nodes = cpu_processor->getNodes();
    size_t node_count = cpu_processor->getNodeCount();

    if (node_count == 0)
    {
        printf("ERROR: No nodes in processor\n");
        return result;
    }

    printf("\n=== GPU PARITY VALIDATION (OPCODE DISPATCH) ===\n");
    printf("Nodes: %zu, Program: %zu instructions\n", node_count, program.size());

    // Save initial state from nodes_cpu (the original, pre-execution state)
    std::vector<SHNodeCPU> initial_state(node_count);
    auto& vm_field = const_cast<std::vector<SHNodeCPU>&>(cpu_processor->getSHNodes());
    for (size_t i = 0; i < node_count; i++)
    {
        initial_state[i] = vm_field[i];
    }

    // CPU path
    auto cpu_start = std::chrono::high_resolution_clock::now();
    std::vector<Instruction> cpu_prog_copy = program;
    if (!cpu_processor->getVM()->execute(cpu_prog_copy))
    {
        printf("ERROR: CPU execution failed\n");
        return result;
    }
    auto cpu_end = std::chrono::high_resolution_clock::now();
    result.cpu_time_ms = std::chrono::duration<float, std::milli>(cpu_end - cpu_start).count();
    printf("CPU: %.2f ms\n", result.cpu_time_ms);

    const auto& cpu_sh_nodes = cpu_processor->getSHNodes();
    // Compute CPU coherence from the VM's field (not from nodes_cpu)
    float cpu_coherence = cpu_processor->getVM()->read_coherence();
    printf("  Coherence: %.6f\n", cpu_coherence);

    // GPU path: convert initial state to GPU format
    std::vector<GPUSHNode> gpu_nodes_in(node_count);
    for (size_t i = 0; i < node_count; i++)
    {
        for (int j = 0; j < SH_BANDS; j++)
        {
            // Use INITIAL state for both CPU and GPU
            gpu_nodes_in[i].sh[j * 2] = initial_state[i].sh[j].x;
            gpu_nodes_in[i].sh[j * 2 + 1] = initial_state[i].sh[j].y;
        }
        gpu_nodes_in[i].neighborCount = 6;
        for (int k = 0; k < 6; k++)
        {
            gpu_nodes_in[i].neighbors[k] = cpu_nodes[i].neighbors[k];
        }
    }

    gpu_dispatcher->upload_nodes(gpu_nodes_in);

    auto gpu_start = std::chrono::high_resolution_clock::now();
    gpu_dispatcher->execute_program(program);
    auto gpu_end = std::chrono::high_resolution_clock::now();
    result.gpu_time_ms = std::chrono::duration<float, std::milli>(gpu_end - gpu_start).count();
    printf("GPU: %.2f ms\n", result.gpu_time_ms);

    // Download GPU results
    std::vector<GPUSHNode> gpu_nodes_out;
    gpu_dispatcher->download_nodes(gpu_nodes_out);

    // DEBUG: Print first node details
    printf("\nDEBUG: Node 0 comparison\n");
    printf("  CPU: sh[0]=(%.4f,%.4f) sh[1]=(%.4f,%.4f)\n",
           cpu_sh_nodes[0].sh[0].x, cpu_sh_nodes[0].sh[0].y,
           cpu_sh_nodes[0].sh[1].x, cpu_sh_nodes[0].sh[1].y);
    printf("  GPU: sh[0]=(%.4f,%.4f) sh[1]=(%.4f,%.4f)\n",
           gpu_nodes_out[0].sh[0], gpu_nodes_out[0].sh[1],
           gpu_nodes_out[0].sh[2], gpu_nodes_out[0].sh[3]);

    // Compare outputs
    printf("\n=== ERROR ANALYSIS ===\n");
    float total_error = 0.0f;
    float max_error = 0.0f;

    for (size_t i = 0; i < node_count; i++)
    {
        float node_error = compute_node_error(cpu_sh_nodes[i], gpu_nodes_out[i]);
        total_error += node_error;
        if (node_error > max_error)
            max_error = node_error;
        if (node_error > error_threshold)
            result.error_count++;
    }

    result.mean_error = total_error / node_count;
    result.max_error = max_error;

    printf("Max: %.6f, Mean: %.6f\n", result.max_error, result.mean_error);
    printf("Error nodes: %d/%zu (%.1f%%)\n", result.error_count, node_count,
           100.0f * result.error_count / node_count);

    result.speedup = result.cpu_time_ms / result.gpu_time_ms;
    printf("\n=== PERFORMANCE ===\n");
    printf("Speedup: %.2fx\n", result.speedup);

    result.passed = (result.mean_error < error_threshold * 10.0f) && (result.error_count == 0);
    printf("\nResult: %s\n", result.passed ? "PASS" : "FAIL");

    return result;
}

void GPUParityValidator::print_report(const ParityTestResult& result)
{
    printf("\n=== GPU PARITY REPORT ===\n");
    printf("Status: %s\n", result.passed ? "PASS" : "FAIL");
    printf("Max Error: %.6f\n", result.max_error);
    printf("Mean Error: %.6f\n", result.mean_error);
    printf("Error Nodes: %d\n", result.error_count);
    printf("CPU: %.2f ms, GPU: %.2f ms, Speedup: %.2fx\n",
           result.cpu_time_ms, result.gpu_time_ms, result.speedup);
}

float GPUParityValidator::measure_time_cpu_execution(OpticalProcessor* proc, const std::vector<Instruction>& prog)
{
    auto start = std::chrono::high_resolution_clock::now();
    proc->getVM()->execute(const_cast<std::vector<Instruction>&>(prog));
    auto end = std::chrono::high_resolution_clock::now();
    return std::chrono::duration<float, std::milli>(end - start).count();
}

float GPUParityValidator::measure_time_gpu_execution(GPUOpcodeDispatcher* gpu, int iterations)
{
    auto start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < iterations; i++)
    {
        // Execute would go here
    }
    auto end = std::chrono::high_resolution_clock::now();
    return std::chrono::duration<float, std::milli>(end - start).count();
}

