/**
 * SVG-3D to ISA Bridge
 * 
 * Converts SVG-3D operations into Wave VM ISA instructions.
 * Handles:
 * - Operation mapping (inject, propagate, collapse → ISA opcodes)
 * - Band/node encoding
 * - Parameter validation
 * - GPU dispatch integration
 */

class ISACompiler {
    constructor() {
        // ISA opcode map
        this.opcodes = {
            'INJECT': 0x01,
            'PROPAGATE': 0x02,
            'COLLAPSE': 0x03,
            'MEMORY': 0x04,
            'READ': 0x05,
            'ROUTE': 0x06,
            'MEMORY_ADD': 0x07,
            'MEMORY_MUL': 0x08,
        };

        this.instructions = [];
    }

    /**
     * Compile SVG-3D program to ISA instructions
     */
    compileProgram(program) {
        this.instructions = [];

        try {
            // Emit metadata
            this.instructions.push({
                op: 'META',
                nodeCount: program.nodes.length,
                linkCount: program.links.length,
            });

            // Compile each operation
            for (let op of program.ops) {
                this.compileOp(op, program);
            }

            // Final coherence read
            this.instructions.push({
                op: 'READ',
                opcode: this.opcodes.READ,
                node: 0,
                band: 0,
            });

            return this.instructions;
        } catch (e) {
            console.error('ISA compile error:', e);
            return [];
        }
    }

    /**
     * Compile individual operation to ISA
     */
    compileOp(op, program) {
        switch (op.type) {
            case 'inject': {
                const nodeIdx = this.getNodeIndex(op.node, program);
                if (nodeIdx < 0) {
                    console.warn(`Unknown node: ${op.node}`);
                    return;
                }

                this.instructions.push({
                    op: 'INJECT',
                    opcode: this.opcodes.INJECT,
                    nodeIdx: nodeIdx,
                    band: op.band || 0,
                    amplitude: op.amplitude || 1.0,
                    steps: op.steps || 1,
                });
                break;
            }

            case 'propagate': {
                const steps = op.steps || 1;
                for (let i = 0; i < steps; i++) {
                    this.instructions.push({
                        op: 'PROPAGATE',
                        opcode: this.opcodes.PROPAGATE,
                        step: i,
                        totalSteps: steps,
                    });
                }
                break;
            }

            case 'collapse': {
                this.instructions.push({
                    op: 'COLLAPSE',
                    opcode: this.opcodes.COLLAPSE,
                });
                break;
            }

            case 'read': {
                const nodeIdx = this.getNodeIndex(op.node, program);
                this.instructions.push({
                    op: 'READ',
                    opcode: this.opcodes.READ,
                    nodeIdx: nodeIdx >= 0 ? nodeIdx : 0,
                    band: op.band || 0,
                });
                break;
            }

            case 'route': {
                const fromIdx = this.getNodeIndex(op.from, program);
                const toIdx = this.getNodeIndex(op.to, program);
                this.instructions.push({
                    op: 'ROUTE',
                    opcode: this.opcodes.ROUTE,
                    fromIdx: fromIdx >= 0 ? fromIdx : 0,
                    toIdx: toIdx >= 0 ? toIdx : 0,
                    coupling: op.coupling || 0.05,
                });
                break;
            }

            default:
                console.warn(`Unknown op type: ${op.type}`);
        }
    }

    /**
     * Get node index by ID
     */
    getNodeIndex(nodeId, program) {
        const node = program.nodes.find(n => n.id === nodeId);
        return node ? node.idx : -1;
    }

    /**
     * Serialize instructions to binary format for GPU
     */
    serializeForGPU() {
        const buffer = new Uint32Array(this.instructions.length * 8); // 8 uint32s per instruction
        let offset = 0;

        for (let instr of this.instructions) {
            // Write opcode (1 byte) + band (1 byte) + nodeIdx (2 bytes)
            buffer[offset + 0] = instr.opcode || 0;
            buffer[offset + 1] = instr.band || 0;
            buffer[offset + 2] = instr.nodeIdx || 0;
            buffer[offset + 3] = instr.amplitude ? Math.floor(instr.amplitude * 1000) : 0;

            // Write remaining params as uint32
            buffer[offset + 4] = instr.steps || instr.step || 0;
            buffer[offset + 5] = instr.totalSteps || 0;
            buffer[offset + 6] = instr.fromIdx || 0;
            buffer[offset + 7] = instr.toIdx || 0;

            offset += 8;
        }

        return buffer;
    }

    /**
     * Get instruction count
     */
    getInstructionCount() {
        return this.instructions.length;
    }

    /**
     * Get debug representation
     */
    disassemble() {
        const lines = [];
        lines.push(`; ISA Program (${this.instructions.length} instructions)\n`);

        for (let i = 0; i < this.instructions.length; i++) {
            const instr = this.instructions[i];
            lines.push(`${i.toString().padStart(3)}: ${instr.op.padEnd(10)} ${JSON.stringify(instr).substring(0, 60)}`);
        }

        return lines.join('\n');
    }
}

/**
 * SVG-3D to GPU dispatcher
 * Coordinates program execution via GPU
 */
class SVG3DDispatcher {
    constructor() {
        this.compiler = new ISACompiler();
        this.lastProgram = null;
        this.lastInstructions = null;
        this.executionTrace = [];
    }

    /**
     * Dispatch SVG-3D program to GPU
     */
    async dispatchToGPU(program, gpuContext) {
        if (!program || !gpuContext) {
            console.error('Invalid program or GPU context');
            return { success: false, error: 'Invalid context' };
        }

        try {
            // Compile to ISA
            const instructions = this.compiler.compileProgram(program);
            this.lastInstructions = instructions;
            this.lastProgram = program;

            // Record execution trace
            this.executionTrace = [{
                timestamp: performance.now(),
                phase: 'compiled',
                instructionCount: instructions.length,
            }];

            // TODO: Submit to actual GPU dispatcher
            // For now, return compilation success
            return {
                success: true,
                instructionCount: instructions.length,
                nodeCount: program.nodes.length,
            };
        } catch (e) {
            console.error('GPU dispatch error:', e);
            return { success: false, error: e.message };
        }
    }

    /**
     * Validate program coherence (CPU baseline for comparison)
     */
    validateCoherence(program) {
        // Simple heuristic: coherence = (total_energy) / (max_possible)
        const stats = program.getStats();
        const maxEnergy = Math.max(1, stats.nodes * 8); // 8 bands per node

        return {
            totalEnergy: stats.energy,
            maxEnergy: maxEnergy,
            coherence: Math.min(100, (stats.energy / maxEnergy) * 100),
        };
    }

    /**
     * Get disassembly of last compiled program
     */
    getDisassembly() {
        return this.compiler.disassemble();
    }

    /**
     * Get execution trace
     */
    getTrace() {
        return this.executionTrace;
    }
}

// Export
if (typeof window !== 'undefined') {
    window.ISACompiler = ISACompiler;
    window.SVG3DDispatcher = SVG3DDispatcher;
}
