/**
 * WebGPU Shaders for SH Field Visualization
 * 
 * Renders SH (Spherical Harmonics) field as 3D point cloud
 * with per-band energy coloring.
 */

export const shaderCode = `

// Vertex shader
struct VertexInput {
    @location(0) position: vec3f,
    @location(1) band: u32,
    @location(2) energy: f32,
};

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) color: vec4f,
    @location(1) energy: f32,
};

@vertex
fn vertex_main(vert: VertexInput) -> VertexOutput {
    var output: VertexOutput;
    
    // Convert 3D position to NDC (-1 to 1)
    output.position = vec4f(vert.position * 0.1, 1.0);
    
    // Band-based coloring (0-8 bands)
    let band_f = f32(vert.band) / 8.0;
    let hue = band_f;
    
    // Simple HSV to RGB
    let c = vec3f(cos(hue * 6.28), sin(hue * 6.28), 1.0);
    let rgb = mix(vec3f(1.0), c, 0.7);
    
    output.color = vec4f(rgb * (0.5 + vert.energy), 1.0);
    output.energy = vert.energy;
    
    return output;
}

// Fragment shader
@fragment
fn fragment_main(input: VertexOutput) -> @location(0) vec4f {
    // Apply energy-based brightness
    let brightness = 0.3 + (input.energy * 0.7);
    return input.color * brightness;
}
`;

/**
 * Phase 5 Debug Overlay - Real-time execution metrics visualization
 * 
 * Displays:
 * - SH band energies (bar chart, 9 bands)
 * - Coherence percentage (centered large number, color-coded)
 * - Node energy statistics (min/mean/max heatmap)
 * - Operation trace (last 5 executed instructions)
 */
export class DebugOverlay {
    constructor(canvasElement) {
        this.canvas = canvasElement;
        this.ctx = canvasElement.getContext('2d', { alpha: true });
        
        this.metrics = {
            sh_bands: new Array(9).fill(0),
            coherence: 0.0,
            coherence_min: 1.0,
            coherence_max: 0.0,
            node_min: 0,
            node_mean: 0,
            node_max: 0,
            op_trace: []  // Array of { step, opcode, args }
        };
        
        // Canvas dimensions for layout
        this.width = canvasElement.width;
        this.height = canvasElement.height;
        
        // Panel positions and sizes
        this.panels = {
            sh_bars: { x: 20, y: 20, w: 300, h: 150 },
            coherence: { x: 20, y: 190, w: 140, h: 140 },
            node_energies: { x: 180, y: 190, w: 140, h: 140 },
            op_trace: { x: 20, y: 350, w: 300, h: 150 }
        };
    }

    /**
     * Record an executed ISA instruction
     */
    recordInstruction(step, opcode, args) {
        this.metrics.op_trace.push({ step, opcode, args });
        if (this.metrics.op_trace.length > 5) {
            this.metrics.op_trace.shift();
        }
    }

    /**
     * Update SH band energies (9 bands, 0-8)
     */
    setSHBands(bands) {
        if (Array.isArray(bands) && bands.length === 9) {
            this.metrics.sh_bands = bands.slice();
        }
    }

    /**
     * Update coherence metric (0.0-1.0)
     */
    setCoherence(value) {
        value = Math.max(0, Math.min(1, value));
        this.metrics.coherence = value;
        
        // Track min/max for baseline
        if (this.metrics.coherence_max === 0) {
            this.metrics.coherence_max = value || 0.5; // Default baseline
        }
        this.metrics.coherence_min = Math.min(this.metrics.coherence_min, value);
        this.metrics.coherence_max = Math.max(this.metrics.coherence_max, value);
    }

    /**
     * Update node energy statistics
     */
    setNodeEnergies(min, mean, max) {
        this.metrics.node_min = Math.max(0, Math.min(1, min));
        this.metrics.node_mean = Math.max(0, Math.min(1, mean));
        this.metrics.node_max = Math.max(0, Math.min(1, max));
    }

    /**
     * Main render function - call once per frame
     */
    render() {
        // Clear with semi-transparent overlay
        this.ctx.fillStyle = 'rgba(0, 0, 0, 0.2)';
        this.ctx.fillRect(0, 0, this.width, this.height);

        // Draw all metric panels
        this._drawSHBars();
        this._drawCoherence();
        this._drawNodeEnergies();
        this._drawOpTrace();
    }

    /**
     * Draw SH band energy bar chart
     */
    _drawSHBars() {
        const p = this.panels.sh_bars;
        const padding = 10;
        const titleHeight = 20;
        const graphHeight = p.h - titleHeight - padding * 2;
        const graphWidth = p.w - padding * 2;
        const barWidth = graphWidth / 9;
        const barGap = 2;

        // Panel background
        this.ctx.fillStyle = 'rgba(0, 20, 40, 0.9)';
        this.ctx.fillRect(p.x, p.y, p.w, p.h);
        
        // Border
        this.ctx.strokeStyle = '#00ff88';
        this.ctx.lineWidth = 1;
        this.ctx.strokeRect(p.x, p.y, p.w, p.h);

        // Title
        this.ctx.fillStyle = '#00ff88';
        this.ctx.font = 'bold 12px "Courier New"';
        this.ctx.fillText('SH BANDS (0-8)', p.x + padding, p.y + padding + 12);

        // Grid lines
        this.ctx.strokeStyle = 'rgba(0, 255, 136, 0.1)';
        this.ctx.lineWidth = 0.5;
        for (let i = 0; i <= 4; i++) {
            const y = p.y + titleHeight + padding + (graphHeight / 4) * i;
            this.ctx.beginPath();
            this.ctx.moveTo(p.x + padding, y);
            this.ctx.lineTo(p.x + p.w - padding, y);
            this.ctx.stroke();
        }

        // Draw bars
        const baseY = p.y + titleHeight + padding + graphHeight;
        for (let i = 0; i < 9; i++) {
            const energy = this.metrics.sh_bands[i] || 0;
            const barHeight = energy * graphHeight;
            const barX = p.x + padding + i * barWidth + barGap;

            // Determine color based on energy level
            let color;
            if (energy < 0.3) {
                color = '#00ff88';  // Green
            } else if (energy < 0.7) {
                color = '#ffff00';  // Yellow
            } else {
                color = '#ff4444';  // Red
            }

            // Draw bar
            this.ctx.fillStyle = color;
            this.ctx.globalAlpha = 0.8;
            this.ctx.fillRect(barX, baseY - barHeight, barWidth - barGap * 2, barHeight);
            this.ctx.globalAlpha = 1.0;

            // Band label
            this.ctx.fillStyle = '#aaaaaa';
            this.ctx.font = '10px "Courier New"';
            this.ctx.textAlign = 'center';
            this.ctx.fillText(i.toString(), barX + (barWidth - barGap * 2) / 2, baseY + 12);
        }

        // Y-axis label
        this.ctx.fillStyle = '#aaaaaa';
        this.ctx.font = '10px "Courier New"';
        this.ctx.textAlign = 'right';
        this.ctx.fillText('1.0', p.x + padding - 5, p.y + titleHeight + padding + 3);
        this.ctx.fillText('0.0', p.x + padding - 5, baseY + 3);
    }

    /**
     * Draw coherence percentage indicator
     */
    _drawCoherence() {
        const p = this.panels.coherence;
        const padding = 10;

        // Panel background
        this.ctx.fillStyle = 'rgba(0, 20, 40, 0.9)';
        this.ctx.fillRect(p.x, p.y, p.w, p.h);
        
        // Border
        this.ctx.strokeStyle = '#00ff88';
        this.ctx.lineWidth = 1;
        this.ctx.strokeRect(p.x, p.y, p.w, p.h);

        // Title
        this.ctx.fillStyle = '#00ff88';
        this.ctx.font = 'bold 11px "Courier New"';
        this.ctx.textAlign = 'left';
        this.ctx.fillText('COHERENCE', p.x + padding, p.y + padding + 10);

        // Calculate coherence percentage
        let coherencePercent = 0;
        if (this.metrics.coherence_max > this.metrics.coherence_min) {
            const normalized = (this.metrics.coherence - this.metrics.coherence_min) / 
                              (this.metrics.coherence_max - this.metrics.coherence_min);
            coherencePercent = Math.round(Math.max(0, Math.min(100, normalized * 100)));
        }

        // Determine color
        let percentColor;
        if (coherencePercent >= 75) {
            percentColor = '#00ff88';  // Green
        } else if (coherencePercent >= 50) {
            percentColor = '#ffff00';  // Yellow
        } else {
            percentColor = '#ff4444';  // Red
        }

        // Draw large centered percentage
        this.ctx.fillStyle = percentColor;
        this.ctx.font = 'bold 48px "Courier New"';
        this.ctx.textAlign = 'center';
        this.ctx.textBaseline = 'middle';
        const centerX = p.x + p.w / 2;
        const centerY = p.y + p.h / 2;
        this.ctx.fillText(coherencePercent + '%', centerX, centerY);

        // Value label below
        this.ctx.fillStyle = '#aaaaaa';
        this.ctx.font = '10px "Courier New"';
        this.ctx.fillText(`[${this.metrics.coherence.toFixed(2)}]`, centerX, centerY + 30);
    }

    /**
     * Draw node energy heatmap (min/mean/max)
     */
    _drawNodeEnergies() {
        const p = this.panels.node_energies;
        const padding = 10;

        // Panel background
        this.ctx.fillStyle = 'rgba(0, 20, 40, 0.9)';
        this.ctx.fillRect(p.x, p.y, p.w, p.h);
        
        // Border
        this.ctx.strokeStyle = '#00ff88';
        this.ctx.lineWidth = 1;
        this.ctx.strokeRect(p.x, p.y, p.w, p.h);

        // Title
        this.ctx.fillStyle = '#00ff88';
        this.ctx.font = 'bold 11px "Courier New"';
        this.ctx.textAlign = 'left';
        this.ctx.fillText('NODE ENERGY', p.x + padding, p.y + padding + 10);

        // Row data
        const rows = [
            { label: 'Min', value: this.metrics.node_min },
            { label: 'Mean', value: this.metrics.node_mean },
            { label: 'Max', value: this.metrics.node_max }
        ];

        const barW = p.w - padding * 2 - 40;
        let y = p.y + padding + 30;

        rows.forEach(row => {
            // Label
            this.ctx.fillStyle = '#00aaff';
            this.ctx.font = '11px "Courier New"';
            this.ctx.textAlign = 'left';
            this.ctx.fillText(row.label + ':', p.x + padding, y);

            // Value bar background
            this.ctx.fillStyle = 'rgba(50, 50, 70, 0.5)';
            this.ctx.fillRect(p.x + padding + 35, y - 8, barW, 12);

            // Value bar fill (energy-based coloring)
            let barColor;
            if (row.value < 0.3) {
                barColor = '#00ff88';
            } else if (row.value < 0.7) {
                barColor = '#ffff00';
            } else {
                barColor = '#ff4444';
            }

            this.ctx.fillStyle = barColor;
            this.ctx.globalAlpha = 0.9;
            this.ctx.fillRect(p.x + padding + 35, y - 8, barW * row.value, 12);
            this.ctx.globalAlpha = 1.0;

            // Numeric value
            this.ctx.fillStyle = '#aaaaaa';
            this.ctx.font = '10px "Courier New"';
            this.ctx.textAlign = 'left';
            this.ctx.fillText(row.value.toFixed(2), p.x + padding + 35 + barW + 5, y + 2);

            y += 25;
        });
    }

    /**
     * Draw operation trace (last 5 instructions)
     */
    _drawOpTrace() {
        const p = this.panels.op_trace;
        const padding = 10;
        const lineHeight = 20;

        // Panel background
        this.ctx.fillStyle = 'rgba(0, 20, 40, 0.9)';
        this.ctx.fillRect(p.x, p.y, p.w, p.h);
        
        // Border
        this.ctx.strokeStyle = '#00ff88';
        this.ctx.lineWidth = 1;
        this.ctx.strokeRect(p.x, p.y, p.w, p.h);

        // Title
        this.ctx.fillStyle = '#00ff88';
        this.ctx.font = 'bold 12px "Courier New"';
        this.ctx.textAlign = 'left';
        this.ctx.fillText('OPERATION TRACE', p.x + padding, p.y + padding + 12);

        // Draw instruction entries
        let y = p.y + padding + 25;
        this.metrics.op_trace.forEach((op, idx) => {
            // Format: [STEP N] OPCODE(arg1, arg2, ...)
            let argStr = '';
            if (op.args && typeof op.args === 'object') {
                argStr = Object.entries(op.args)
                    .map(([k, v]) => `${k}=${v}`)
                    .join(', ');
            } else if (op.args) {
                argStr = op.args.toString();
            }

            const opText = `[STEP ${op.step}] ${op.opcode}(${argStr})`;

            // Alternate text color for readability
            this.ctx.fillStyle = idx % 2 === 0 ? '#00ff88' : '#00aaff';
            this.ctx.font = '11px "Courier New"';
            this.ctx.textAlign = 'left';
            
            // Truncate if too long
            const maxWidth = p.w - padding * 2;
            let displayText = opText;
            while (this.ctx.measureText(displayText).width > maxWidth && displayText.length > 20) {
                displayText = displayText.slice(0, -1);
            }
            if (displayText !== opText) {
                displayText = displayText.slice(0, -3) + '...';
            }

            this.ctx.fillText(displayText, p.x + padding, y);
            y += lineHeight;
        });

        // Show "no operations yet" if empty
        if (this.metrics.op_trace.length === 0) {
            this.ctx.fillStyle = '#666666';
            this.ctx.font = '11px "Courier New"';
            this.ctx.fillText('(no operations yet)', p.x + padding, p.y + padding + 40);
        }
    }
}

/**
 * Usage example:
 * 
 * // Create overlay
 * const overlayCanvas = document.getElementById('debug-overlay');
 * const overlay = new DebugOverlay(overlayCanvas);
 * 
 * // In render loop
 * overlay.render();
 * 
 * // When executing ISA instructions
 * overlay.recordInstruction(stepNumber, 'INJECT', { node: 0, band: 2, amp: 1.0 });
 * overlay.recordInstruction(stepNumber, 'COLLAPSE', { node: 1, threshold: 0.5 });
 * 
 * // When updating metrics
 * overlay.setSHBands([0.2, 0.15, 0.8, 0.1, 0.0, 0.5, 0.3, 0.4, 0.2]);
 * overlay.setCoherence(0.87);
 * overlay.setNodeEnergies(0.12, 0.54, 0.89);
 */

/**
 * Create WebGPU render pipeline for SH visualization
 */
export async function createSHRenderPipeline(device, format) {
    const shaderModule = device.createShaderModule({ code: shaderCode });

    const vertexBufferLayout = {
        arrayStride: 16, // 3 * f32 (pos) + 1 * u32 (band) + 1 * f32 (energy)
        attributes: [
            { shaderLocation: 0, offset: 0, format: 'float32x3' },
            { shaderLocation: 1, offset: 12, format: 'uint32' },
            { shaderLocation: 2, offset: 16, format: 'float32' },
        ],
    };

    return device.createRenderPipeline({
        layout: 'auto',
        vertex: {
            module: shaderModule,
            entryPoint: 'vertex_main',
            buffers: [vertexBufferLayout],
        },
        fragment: {
            module: shaderModule,
            entryPoint: 'fragment_main',
            targets: [{ format }],
        },
        primitive: {
            topology: 'point-list',
        },
    });
}

/**
 * Upload node data to GPU buffers
 */
export function createNodeBuffers(device, program) {
    // Flatten node data into GPU format
    const nodeData = new Float32Array(program.nodes.length * 5); // 3 pos + 1 band (as f32) + 1 energy

    for (let i = 0; i < program.nodes.length; i++) {
        const node = program.nodes[i];
        const idx = i * 5;

        nodeData[idx + 0] = node.x;
        nodeData[idx + 1] = node.y;
        nodeData[idx + 2] = node.z;
        nodeData[idx + 3] = node.band;
        nodeData[idx + 4] = node.energy || 0.0;
    }

    const vertexBuffer = device.createBuffer({
        mappedAtCreation: true,
        size: nodeData.byteLength,
        usage: GPUBufferUsage.VERTEX,
    });

    new Float32Array(vertexBuffer.getMappedRange()).set(nodeData);
    vertexBuffer.unmap();

    return { vertexBuffer, nodeCount: program.nodes.length };
}

/**
 * Main render function using WebGPU
 */
export async function renderSHField(device, ctx, pipeline, program) {
    if (!device || !ctx) return;

    // Create buffers
    const { vertexBuffer, nodeCount } = createNodeBuffers(device, program);

    // Render
    const commandEncoder = device.createCommandEncoder();
    const textureView = ctx.getCurrentTexture().createView();

    const renderPass = commandEncoder.beginRenderPass({
        colorAttachments: [{
            view: textureView,
            clearValue: { r: 0.01, g: 0.01, b: 0.02, a: 1 },
            loadOp: 'clear',
            storeOp: 'store',
        }],
    });

    renderPass.setPipeline(pipeline);
    renderPass.setVertexBuffer(0, vertexBuffer);
    renderPass.draw(nodeCount);
    renderPass.end();

    device.queue.submit([commandEncoder.finish()]);

    // Clean up this frame's buffers
    vertexBuffer.destroy();
}
