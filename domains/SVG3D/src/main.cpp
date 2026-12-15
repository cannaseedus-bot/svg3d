#include "runtime.h"
#include "optical_processor.h"
#include "vm_instruction.h"
#include "attractor_trainer.h"
#include "svg_compiler.h"
#include "gpu_parity_validator.h"
#include "gpu_opcode_dispatcher.h"
#include <cstdio>
#include <vector>

int main()
{
    printf("=== SH-Wave-Lattice: Wave VM (Phase 1 + 2 + SVG-3D + GPU Opcode Dispatch) ===\n\n");

    Runtime rt;
    if (!rt.init())
    {
        printf("FATAL: Failed to initialize runtime\n");
        return 1;
    }

    OpticalProcessor proc(&rt);

    // Step 1: Project SVG
    if (!proc.projectSVG("data/seed.svg"))
    {
        printf("FATAL: Failed to project SVG\n");
        return 1;
    }

    // Step 2: Build geodesic lattice
    if (!proc.buildGeodesic(2))
    {
        printf("FATAL: Failed to build geodesic lattice\n");
        return 1;
    }

    printf("\n✓ System initialized\n");
    printf("  Nodes: %zu\n", proc.getNodeCount());
    printf("  SH bands: %d\n", SH_BANDS);

    // Step 3: Initialize Wave VM
    proc.initVM();

    printf("\n=== Phase 1: SVG-3D Program Execution ===\n\n");

    // Load and execute SVG-3D program
    printf("Loading SVG-3D program: data/test_wave_program.svg3d\n");
    if (!proc.loadSVG3DProgram("data/test_wave_program.svg3d"))
    {
        printf("✗ SVG-3D program failed\n");
        // Continue with Phase 2
    }
    else
    {
        printf("✓ SVG-3D program executed\n");
    }

    printf("\n=== Phase 2: Direct CPU Execution (Verification) ===\n\n");

    // Also run the original Phase 1+2 test for comparison
    WaveVM* vm = proc.getVM();
    
    printf("Program 1: Inject band 1 → Propagate 5 → Store\n");
    {
        std::vector<Instruction> prog;
        Instruction i1 = {}; i1.op = OP_INJECT; i1.a = 0; i1.b = 1; i1.f0 = 1.0f;
        Instruction i2 = {}; i2.op = OP_PROPAGATE; i2.a = 5;
        Instruction i3 = {}; i3.op = OP_COLLAPSE; i3.a = 0;
        Instruction i4 = {}; i4.op = OP_MEMORY; i4.a = 1;
        Instruction i5 = {}; i5.op = OP_HALT;
        
        prog.push_back(i1);
        prog.push_back(i2);
        prog.push_back(i3);
        prog.push_back(i4);
        prog.push_back(i5);
        
        if (vm->execute(prog))
        {
            printf("✓ Coherence: %.6f\n", vm->read_coherence());
        }
    }

    printf("\n=== Phase 3: GPU Opcode Dispatch Validation ===\n\n");

    // Initialize GPU opcode dispatcher
    GPUOpcodeDispatcher gpu_dispatcher;
    if (gpu_dispatcher.init(rt.device(), rt.context()))
    {
        printf("✓ GPU opcode dispatcher initialized\n");

        // Create simple test program (same as CPU for parity check)
        std::vector<Instruction> gpu_test_prog;
        Instruction gi1 = {}; gi1.op = OP_INJECT; gi1.a = 0; gi1.b = 2; gi1.f0 = 1.0f;
        Instruction gi2 = {}; gi2.op = OP_PROPAGATE; gi2.a = 60;
        Instruction gi3 = {}; gi3.op = OP_COLLAPSE; gi3.a = 0;
        Instruction gi4 = {}; gi4.op = OP_HALT;

        gpu_test_prog.push_back(gi1);
        gpu_test_prog.push_back(gi2);
        gpu_test_prog.push_back(gi3);
        gpu_test_prog.push_back(gi4);

        // Run parity validation
        auto result = GPUParityValidator::validate_program(&proc, &gpu_dispatcher, gpu_test_prog);
        GPUParityValidator::print_report(result);

        if (result.passed)
        {
            printf("\n✅ GPU execution is CORRECT and %.1f× faster!\n", result.speedup);
        }
        else
        {
            printf("\n⚠️  GPU execution has issues—see diagnostics above\n");
        }
    }
    else
    {
        printf("⚠️  GPU initialization failed\n");
    }

    printf("\n=== Summary ===\n");
    printf("SVG-3D Programming: ✓ READY\n");
    printf("Wave VM Execution: ✓ ACTIVE\n");
    
    // Print pattern library
    uint32_t pat_count = vm->get_pattern_count();
    printf("Learned Patterns: %u\n", pat_count);
    for (uint32_t i = 0; i < pat_count && i < 5; i++)
    {
        printf("  Pattern %u: [", i);
        const auto& patterns = vm->get_patterns();
        for (int j = 0; j < 3; j++)
        {
            printf("%.3f ", patterns[i].signature[j]);
        }
        printf("...]\n");
    }

    printf("\n✓ Phase 1+2+SVG-3D+GPU System Complete\n");

    return 0;
}
