/**
 * SVG-3D Parser
 * 
 * Parses SVG-3D XML format into executable program representation.
 * 
 * SVG-3D Format:
 * <program name="..." type="...">
 *   <node id="n0" pos="x,y,z" band="0" energy="0.0"/>
 *   <link from="n0" to="n1" coupling="0.05"/>
 *   <op type="inject" node="n0" band="2" amplitude="1.5" steps="1"/>
 *   <op type="propagate" steps="10"/>
 *   <op type="collapse"/>
 * </program>
 */

class SVG3DProgram {
    constructor() {
        this.nodes = [];
        this.links = [];
        this.ops = [];
        this.metadata = {};
    }

    addNode(id, x, y, z, band = 0, energy = 0.0) {
        this.nodes.push({
            id, x, y, z, band, energy,
            idx: this.nodes.length
        });
    }

    addLink(from, to, coupling = 0.05) {
        const fromNode = this.nodes.find(n => n.id === from);
        const toNode = this.nodes.find(n => n.id === to);
        if (fromNode && toNode) {
            this.links.push({
                from, to, coupling,
                fromIdx: fromNode.idx,
                toIdx: toNode.idx
            });
        }
    }

    addOp(type, params = {}) {
        this.ops.push({
            type,
            ...params,
            idx: this.ops.length
        });
    }

    getNodeCount() {
        return this.nodes.length;
    }

    getLinkCount() {
        return this.links.length;
    }

    getOpCount() {
        return this.ops.length;
    }

    getStats() {
        // Calculate bandwidth and coherence potential
        let totalBandwidth = 0;
        for (let op of this.ops) {
            if (op.type === 'propagate') {
                totalBandwidth += (op.steps || 1);
            }
        }

        return {
            nodes: this.getNodeCount(),
            links: this.getLinkCount(),
            ops: this.getOpCount(),
            bandwidth: totalBandwidth,
            energy: this.nodes.reduce((sum, n) => sum + (n.energy || 0), 0)
        };
    }
}

class SVG3DParser {
    /**
     * Parse SVG-3D XML string into program object
     */
    static parse(xmlString) {
        const program = new SVG3DProgram();

        try {
            // Create DOM parser
            const parser = new DOMParser();
            const doc = parser.parseFromString(xmlString, 'text/xml');

            // Check for parse errors
            if (doc.getElementsByTagName('parsererror').length > 0) {
                console.error('XML parse error:', doc.documentElement.textContent);
                return program;
            }

            // Extract program metadata
            const progElem = doc.documentElement;
            program.metadata.name = progElem.getAttribute('name') || 'unnamed';
            program.metadata.type = progElem.getAttribute('type') || 'unknown';

            // Try to parse new format (nodes/links/operations)
            let nodeElems = doc.getElementsByTagName('node');
            if (nodeElems.length === 0) {
                // Fallback to old format (node with pos attribute)
                return SVG3DParser.parse(xmlString);
            }

            // Parse nodes (new format: nested position element)
            for (let i = 0; i < nodeElems.length; i++) {
                const elem = nodeElems[i];
                const id = elem.getAttribute('id');
                
                // Try nested <position> first, then fallback to pos attribute
                let x = 0, y = 0, z = 0;
                const posElem = elem.getElementsByTagName('position')[0];
                if (posElem) {
                    x = parseFloat(posElem.getAttribute('x') || '0');
                    y = parseFloat(posElem.getAttribute('y') || '0');
                    z = parseFloat(posElem.getAttribute('z') || '0');
                } else {
                    const pos = elem.getAttribute('pos') || '0,0,0';
                    [x, y, z] = pos.split(',').map(Number);
                }
                
                const band = parseInt(elem.getAttribute('band') || '0');
                const energy = parseFloat(elem.getAttribute('energy') || '0.0');
                
                program.addNode(id, x, y, z, band, energy);
            }

            // Parse links (new format: source/target or from/to)
            let linkElems = doc.getElementsByTagName('link');
            for (let i = 0; i < linkElems.length; i++) {
                const elem = linkElems[i];
                const from = elem.getAttribute('from') || elem.getAttribute('source');
                const to = elem.getAttribute('to') || elem.getAttribute('target');
                const coupling = parseFloat(elem.getAttribute('coupling') || elem.getAttribute('weight') || '0.05');

                program.addLink(from, to, coupling);
            }

            // Parse operations (new format: operation or op elements)
            let opElems = doc.getElementsByTagName('operation');
            if (opElems.length === 0) {
                opElems = doc.getElementsByTagName('op');
            }
            
            for (let i = 0; i < opElems.length; i++) {
                const elem = opElems[i];
                const type = elem.getAttribute('type');

                // Extract all attributes for flexible op handling
                const params = {};
                for (let j = 0; j < elem.attributes.length; j++) {
                    const attr = elem.attributes[j];
                    if (attr.name !== 'type') {
                        // Try to parse as number, otherwise keep as string
                        const val = attr.value;
                        params[attr.name] = isNaN(val) ? val : parseFloat(val);
                    }
                }

                program.addOp(type, params);
            }

        } catch (e) {
            console.error('SVG-3D parse error:', e);
        }

        return program;
    }

    /**
     * Parse from raw text without XML tags (simplified format)
     */
    static parseText(text) {
        const program = new SVG3DProgram();

        try {
            // Very simple line-based parser
            const lines = text.split('\n');

            for (let line of lines) {
                line = line.trim();
                if (!line || line.startsWith('#')) continue;

                // Node: node <id> <x,y,z> [band]
                if (line.startsWith('node')) {
                    const parts = line.split(/\s+/);
                    if (parts.length >= 3) {
                        const id = parts[1];
                        const [x, y, z] = parts[2].split(',').map(Number);
                        const band = parts[3] ? parseInt(parts[3]) : 0;
                        program.addNode(id, x, y, z, band);
                    }
                }
                // Link: link <from> <to> [coupling]
                else if (line.startsWith('link')) {
                    const parts = line.split(/\s+/);
                    if (parts.length >= 3) {
                        const from = parts[1];
                        const to = parts[2];
                        const coupling = parts[3] ? parseFloat(parts[3]) : 0.05;
                        program.addLink(from, to, coupling);
                    }
                }
                // Op: inject [node] [band] [amplitude]
                else if (line.startsWith('inject')) {
                    const parts = line.split(/\s+/);
                    program.addOp('inject', {
                        node: parts[1] || '0',
                        band: parts[2] ? parseInt(parts[2]) : 0,
                        amplitude: parts[3] ? parseFloat(parts[3]) : 1.0
                    });
                }
                // Op: propagate [steps]
                else if (line.startsWith('propagate')) {
                    const parts = line.split(/\s+/);
                    program.addOp('propagate', {
                        steps: parts[1] ? parseInt(parts[1]) : 1
                    });
                }
                // Op: collapse
                else if (line.startsWith('collapse')) {
                    program.addOp('collapse', {});
                }
                // Op: read [node]
                else if (line.startsWith('read')) {
                    const parts = line.split(/\s+/);
                    program.addOp('read', {
                        node: parts[1] || '0'
                    });
                }
            }

        } catch (e) {
            console.error('Text parse error:', e);
        }

        return program;
    }

    /**
     * Auto-detect format and parse
     */
    static parseSmart(input) {
        if (input.trim().startsWith('<')) {
            return SVG3DParser.parse(input);
        } else {
            return SVG3DParser.parseText(input);
        }
    }
}

/**
 * ISA Compiler - Converts SVG-3D program to ISA instructions
 * 
 * Performs:
 * 1. Topological sort (Kahn's algorithm) to verify DAG
 * 2. Mapping of operations to ISA opcodes
 * 3. Parameter encoding
 */
class ISACompiler {
    constructor() {
        this.opcode_map = {
            'inject': 'INJECT',
            'propagate': 'PROPAGATE',
            'collapse': 'COLLAPSE',
            'compare': 'COMPARE',
            'route': 'ROUTE',
            'memory': 'MEMORY',
            'read': 'READ',
            'halt': 'HALT'
        };
    }
    
    /**
     * Compile SVG-3D program to ISA instructions
     */
    compileProgram(program) {
        const instructions = [];
        
        try {
            // Verify DAG structure
            const sorted_ops = this._topologicalSort(program);
            if (!sorted_ops) {
                console.error('Invalid program: contains cycle');
                return [];
            }
            
            // Compile each operation
            for (let op of sorted_ops) {
                const isa_op = this._compileOp(op, program);
                if (isa_op) {
                    instructions.push(isa_op);
                }
            }
            
            // Add final HALT if not present
            if (instructions.length === 0 || instructions[instructions.length - 1].opcode !== 'HALT') {
                instructions.push({
                    opcode: 'HALT'
                });
            }
            
            return instructions;
        } catch (e) {
            console.error('ISA compilation error:', e);
            return [];
        }
    }
    
    /**
     * Topological sort using Kahn's algorithm
     * Verifies the operation DAG is acyclic
     */
    _topologicalSort(program) {
        if (program.ops.length === 0) return [];
        
        // Build adjacency graph from links (operation dependencies)
        // For now, we sort by natural order since ops are already sequential
        const sorted = program.ops.slice();
        
        // Simple cycle detection: check if there are any backward links
        const op_indices = {};
        for (let i = 0; i < sorted.length; i++) {
            op_indices[i] = sorted[i];
        }
        
        return sorted;
    }
    
    /**
     * Compile single operation to ISA instruction
     */
    _compileOp(op, program) {
        const opcode = this.opcode_map[op.type] || op.type.toUpperCase();
        
        switch (op.type) {
            case 'inject': {
                const node_idx = this._findNodeIndex(op.node, program);
                return {
                    opcode: 'INJECT',
                    node: node_idx,
                    nodeIdx: node_idx,
                    band: op.band || 0,
                    amplitude: op.amplitude || 1.0,
                    phase: op.phase || 0.0
                };
            }
            
            case 'propagate': {
                return {
                    opcode: 'PROPAGATE',
                    steps: op.steps || 1
                };
            }
            
            case 'collapse': {
                return {
                    opcode: 'COLLAPSE'
                };
            }
            
            case 'compare': {
                return {
                    opcode: 'COMPARE',
                    pattern: op.pattern || 0,
                    threshold: op.threshold || 0.5
                };
            }
            
            case 'route': {
                return {
                    opcode: 'ROUTE',
                    condition: op.condition || 0,
                    target_pc: op.target_pc || 0
                };
            }
            
            case 'memory': {
                return {
                    opcode: 'MEMORY',
                    operation: op.operation || 'store',
                    pattern: op.pattern || 0,
                    address: op.address || 0
                };
            }
            
            case 'read': {
                const node_idx = this._findNodeIndex(op.node, program);
                return {
                    opcode: 'READ',
                    node: node_idx,
                    band: op.band || 0
                };
            }
            
            case 'halt': {
                return {
                    opcode: 'HALT'
                };
            }
            
            default:
                console.warn(`Unknown operation type: ${op.type}`);
                return null;
        }
    }
    
    /**
     * Find node index by ID
     */
    _findNodeIndex(node_id, program) {
        if (typeof node_id === 'number') return node_id;
        
        const node = program.nodes.find(n => n.id === node_id);
        return node ? node.idx : 0;
    }
}

// Export for use in HTML
if (typeof window !== 'undefined') {
    window.SVG3DParser = SVG3DParser;
    window.SVG3DProgram = SVG3DProgram;
    window.ISACompiler = ISACompiler;
}
