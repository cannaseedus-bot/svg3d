/**
 * ISA Executor - Phase 5 Critical Bridge
 * 
 * Executes Wave VM ISA instructions with full 7-opcode support.
 * Implements:
 * - OP_INJECT: Add complex value to SH band
 * - OP_PROPAGATE: Cross-band coupling + decay
 * - OP_COLLAPSE: Compute coherence metric
 * - OP_COMPARE: Pattern matching
 * - OP_ROUTE: Conditional branching
 * - OP_MEMORY: Pattern storage/retrieval
 * - OP_HALT: Program termination
 * 
 * Also computes SH metrics and energy statistics.
 */

class ISAExecutor {
    constructor(field_config, nodes) {
        this.field_config = field_config;
        this.nodes_list = nodes || [];
        
        // Initialize field: array of nodes, each with SH coefficients
        this.field = this._initializeField();
        
        // Execution state
        this.program_counter = 0;
        this.pattern_store = [];  // Memory for MEMORY ops
        this.last_result = 0;
        this.halt_requested = false;
        
        // Metrics tracking
        this.coherence_history = [];
        this.operation_count = 0;
    }
    
    /**
     * Initialize field from nodes
     * Each node has 9 SH bands (0-8), each band has real/imag components
     */
    _initializeField() {
        const field = [];
        
        for (let node of this.nodes_list) {
            const node_data = {
                id: node.id,
                idx: node.idx,
                position: { x: node.x, y: node.y, z: node.z },
                sh: []  // 9 SH bands
            };
            
            // Initialize 9 SH bands with zero energy
            for (let band = 0; band < 9; band++) {
                node_data.sh.push({
                    real: 0.0,
                    imag: 0.0
                });
            }
            
            field.push(node_data);
        }
        
        return field;
    }
    
    /**
     * Main execution loop - executes all instructions
     */
    execute(instructions) {
        this.program_counter = 0;
        this.halt_requested = false;
        this.operation_count = 0;
        
        while (this.program_counter < instructions.length && !this.halt_requested) {
            const ins = instructions[this.program_counter];
            this.executeInstruction(ins);
            
            // Record instruction for debug overlay
            if (window.recordISAOperation) {
                window.recordISAOperation(ins.opcode || 'UNKNOWN', ins);
            }
            
            this.program_counter++;
            this.operation_count++;
        }
        
        // Compute final metrics
        return this._computeMetrics();
    }
    
    /**
     * Execute a single instruction
     */
    executeInstruction(ins) {
        if (!ins || !ins.opcode) return;
        
        switch (ins.opcode) {
            case 'INJECT':
                this.op_inject(ins.node || ins.nodeIdx, ins.band, ins.amplitude, ins.phase);
                break;
                
            case 'PROPAGATE':
                this.op_propagate(ins.steps || 1);
                break;
                
            case 'COLLAPSE':
                this.last_result = this.computeCoherence();
                break;
                
            case 'COMPARE':
                this.op_compare(ins.pattern, ins.threshold);
                break;
                
            case 'ROUTE':
                this.op_route(ins.condition, ins.target_pc);
                break;
                
            case 'MEMORY':
                this.op_memory(ins.operation, ins.pattern, ins.address);
                break;
                
            case 'HALT':
                this.halt_requested = true;
                break;
                
            default:
                console.warn(`Unknown opcode: ${ins.opcode}`);
        }
    }
    
    /**
     * OP_INJECT: Add complex value to SH band
     * Adds amplitude * exp(i*phase) to node's SH coefficient
     */
    op_inject(node_id_or_idx, band, amplitude = 1.0, phase = 0.0) {
        if (band < 0 || band >= 9) return;
        
        let node = null;
        if (typeof node_id_or_idx === 'number') {
            // Index lookup
            node = this.field[node_id_or_idx];
        } else {
            // ID lookup
            node = this.field.find(n => n.id === node_id_or_idx);
        }
        
        if (!node) return;
        
        // Add complex value: a * exp(i*phase) = a*(cos(phase) + i*sin(phase))
        const cos_p = Math.cos(phase);
        const sin_p = Math.sin(phase);
        
        node.sh[band].real += amplitude * cos_p;
        node.sh[band].imag += amplitude * sin_p;
    }
    
    /**
     * OP_PROPAGATE: Cross-band coupling with decay
     * Models energy flow between bands and exponential decay
     */
    op_propagate(steps = 1) {
        for (let step = 0; step < steps; step++) {
            // For each node
            for (let node of this.field) {
                // Process each band
                for (let band = 0; band < 9; band++) {
                    const decay_factor = 0.99;  // 1% decay per step
                    const coupling = 0.005;     // Coupling coefficient
                    
                    // Apply decay
                    node.sh[band].real *= decay_factor;
                    node.sh[band].imag *= decay_factor;
                    
                    // Cross-band coupling: adjacent bands influence each other
                    if (band > 0) {
                        const prev_band = node.sh[band - 1];
                        node.sh[band].real += coupling * prev_band.real;
                        node.sh[band].imag += coupling * prev_band.imag;
                    }
                    if (band < 8) {
                        const next_band = node.sh[band + 1];
                        node.sh[band].real += coupling * next_band.real;
                        node.sh[band].imag += coupling * next_band.imag;
                    }
                }
            }
        }
    }
    
    /**
     * Compute energy of a complex SH coefficient
     */
    _computeEnergy(complex) {
        return Math.sqrt(complex.real * complex.real + complex.imag * complex.imag);
    }
    
    /**
     * OP_COLLAPSE: Compute coherence metric
     * Average energy across all nodes and bands
     */
    computeCoherence() {
        let total_energy = 0;
        const num_coefficients = this.field.length * 9;
        
        for (let node of this.field) {
            for (let band = 0; band < 9; band++) {
                total_energy += this._computeEnergy(node.sh[band]);
            }
        }
        
        const coherence = num_coefficients > 0 ? total_energy / num_coefficients : 0;
        this.coherence_history.push(coherence);
        
        return coherence;
    }
    
    /**
     * OP_COMPARE: Pattern matching (for conditional routing)
     */
    op_compare(pattern, threshold = 0.5) {
        if (!pattern) return;
        
        // Compare pattern energy against threshold
        let pattern_energy = 0;
        
        // Interpret pattern as a node index or band selector
        if (typeof pattern === 'number') {
            const node = this.field[pattern % this.field.length];
            for (let band = 0; band < 9; band++) {
                pattern_energy += this._computeEnergy(node.sh[band]);
            }
        }
        
        this.last_result = pattern_energy >= threshold ? 1 : 0;
    }
    
    /**
     * OP_ROUTE: Conditional branch
     */
    op_route(condition, target_pc) {
        if (this.last_result && typeof target_pc === 'number') {
            this.program_counter = target_pc - 1;  // -1 because PC will be incremented
        }
    }
    
    /**
     * OP_MEMORY: Store/retrieve patterns
     */
    op_memory(operation, pattern, address = 0) {
        if (operation === 'store') {
            this.pattern_store[address] = pattern;
        } else if (operation === 'load') {
            this.last_result = this.pattern_store[address] || 0;
        }
    }
    
    /**
     * Extract SH band energies (9 values)
     */
    extractSHBands() {
        const bands = new Array(9).fill(0);
        
        for (let node of this.field) {
            for (let band = 0; band < 9; band++) {
                bands[band] += this._computeEnergy(node.sh[band]);
            }
        }
        
        // Normalize by node count
        if (this.field.length > 0) {
            for (let i = 0; i < 9; i++) {
                bands[i] /= this.field.length;
            }
        }
        
        return bands;
    }
    
    /**
     * Compute node energy statistics
     */
    _computeNodeEnergies() {
        const node_energies = [];
        
        for (let node of this.field) {
            let energy = 0;
            for (let band = 0; band < 9; band++) {
                energy += this._computeEnergy(node.sh[band]);
            }
            node_energies.push(energy);
        }
        
        if (node_energies.length === 0) {
            return { min: 0, mean: 0, max: 0 };
        }
        
        const min = Math.min(...node_energies);
        const max = Math.max(...node_energies);
        const mean = node_energies.reduce((a, b) => a + b, 0) / node_energies.length;
        
        // Normalize to 0-1 range
        const range = Math.max(1, max - min);
        return {
            min: (min - min) / range,
            mean: (mean - min) / range,
            max: (max - min) / range
        };
    }
    
    /**
     * Compute all final metrics
     */
    _computeMetrics() {
        const coherence = this.computeCoherence();
        const sh_bands = this.extractSHBands();
        const node_energies = this._computeNodeEnergies();
        
        return {
            coherence: coherence,
            sh_bands: sh_bands,
            node_min: node_energies.min,
            node_mean: node_energies.mean,
            node_max: node_energies.max,
            operation_count: this.operation_count,
            field_state: this.field  // For debugging
        };
    }
}

// Export for use in HTML
if (typeof window !== 'undefined') {
    window.ISAExecutor = ISAExecutor;
}
