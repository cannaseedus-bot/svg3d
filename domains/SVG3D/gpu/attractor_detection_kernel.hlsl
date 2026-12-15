// gpu/attractor_detection_kernel.hlsl
// Phase 4: GPU-based Attractor Pattern Detection
// Computes pattern signatures and clustering in parallel

// Constant buffers
cbuffer NodeConfig : register(b0)
{
    uint node_count;
    uint band_count;
    uint attractor_count;
    uint _pad0;
};

// Input: SH field nodes (from GPU_SH_NODES)
// Output: Pattern signatures + clustering results

// SH node format (matches Wave VM)
struct SHNode
{
    float sh[16];  // SH coefficients (8 bands × 2 for cos/sin)
};

// Pattern signature (compact representation)
struct PatternSignature
{
    float energy;       // Total field energy
    float coherence;    // Phase coherence
    float centroid[3];  // Spatial center
    float radius;       // Pattern extent
    uint cluster_id;    // Which attractor cluster this belongs to
    float confidence;   // Pattern confidence (0-1)
    uint _pad0;
    uint _pad1;
};

// Structured buffer inputs/outputs
StructuredBuffer<SHNode> nodes_in : register(t0);
RWStructuredBuffer<PatternSignature> pattern_sigs_out : register(u0);
RWStructuredBuffer<uint> cluster_assignment : register(u1);
RWStructuredBuffer<float> attractor_centroids : register(u2);  // [attractor_count][3]

// Compute signature for a single node
void compute_node_signature(uint node_id, out PatternSignature sig)
{
    sig.energy = 0.0f;
    sig.coherence = 0.0f;
    sig.centroid[0] = 0.0f;
    sig.centroid[1] = 0.0f;
    sig.centroid[2] = 0.0f;
    sig.radius = 0.0f;
    sig.cluster_id = 0;
    sig.confidence = 0.0f;

    if (node_id >= node_count)
        return;

    SHNode node = nodes_in[node_id];

    // Energy: sum of squared coefficients
    float energy_sum = 0.0f;
    float cos_sum = 0.0f;
    float sin_sum = 0.0f;

    for (uint i = 0; i < band_count; i++)
    {
        float cos_val = node.sh[i * 2];
        float sin_val = node.sh[i * 2 + 1];
        energy_sum += cos_val * cos_val + sin_val * sin_val;
        cos_sum += cos_val;
        sin_sum += sin_val;
    }

    sig.energy = sqrt(energy_sum);

    // Coherence: mean phase alignment
    if (sig.energy > 0.001f)
    {
        float phase_coherence = sqrt(cos_sum * cos_sum + sin_sum * sin_sum) / (float)band_count;
        sig.coherence = phase_coherence / sig.energy;
    }

    // Spatial representation (proxy using band structure)
    // Treating band modes as pseudo-spatial
    for (uint i = 0; i < min(3, band_count); i++)
    {
        sig.centroid[i] = node.sh[i * 2];  // Use real parts as spatial proxy
    }

    // Radius as function of coherence spread
    sig.radius = 1.0f - sig.coherence;
    sig.confidence = sig.energy;  // Higher energy → higher confidence
}

// Distance between two signatures
float compute_signature_distance(PatternSignature s1, PatternSignature s2)
{
    float energy_diff = s1.energy - s2.energy;
    float coherence_diff = s1.coherence - s2.coherence;
    
    float centroid_dist = 0.0f;
    for (int i = 0; i < 3; i++)
    {
        float d = s1.centroid[i] - s2.centroid[i];
        centroid_dist += d * d;
    }
    centroid_dist = sqrt(centroid_dist);

    float radius_diff = s1.radius - s2.radius;

    // Weighted distance metric
    float dist = 
        0.3f * abs(energy_diff) +
        0.3f * abs(coherence_diff) +
        0.2f * centroid_dist +
        0.2f * abs(radius_diff);

    return dist;
}

// Main kernel: compute signatures and assign to nearest attractor
[numthreads(256, 1, 1)]
void compute_signatures(uint id : SV_DispatchThreadID)
{
    if (id >= node_count)
        return;

    // Compute signature for this node
    PatternSignature sig;
    compute_node_signature(id, sig);
    pattern_sigs_out[id] = sig;

    // Find nearest attractor cluster
    float min_distance = 1e10f;
    uint best_cluster = 0;

    for (uint i = 0; i < attractor_count; i++)
    {
        // Reconstruct attractor signature from centroids
        PatternSignature attractor_sig;
        attractor_sig.centroid[0] = attractor_centroids[i * 3 + 0];
        attractor_sig.centroid[1] = attractor_centroids[i * 3 + 1];
        attractor_sig.centroid[2] = attractor_centroids[i * 3 + 2];
        attractor_sig.energy = 1.0f;  // Default
        attractor_sig.coherence = 0.8f;  // Default
        attractor_sig.radius = 0.2f;  // Default

        float dist = compute_signature_distance(sig, attractor_sig);
        if (dist < min_distance)
        {
            min_distance = dist;
            best_cluster = i;
        }
    }

    cluster_assignment[id] = best_cluster;
}

// Secondary kernel: aggregate signatures to find new attractors
[numthreads(256, 1, 1)]
void update_attractors(uint id : SV_DispatchThreadID)
{
    if (id >= attractor_count)
        return;

    // Find all nodes in this cluster
    float avg_energy = 0.0f;
    float avg_coherence = 0.0f;
    float avg_centroid[3] = { 0.0f, 0.0f, 0.0f };
    uint count = 0;

    for (uint node_id = 0; node_id < node_count; node_id++)
    {
        if (cluster_assignment[node_id] == id)
        {
            PatternSignature sig = pattern_sigs_out[node_id];
            avg_energy += sig.energy;
            avg_coherence += sig.coherence;
            avg_centroid[0] += sig.centroid[0];
            avg_centroid[1] += sig.centroid[1];
            avg_centroid[2] += sig.centroid[2];
            count++;
        }
    }

    if (count > 0)
    {
        avg_energy /= (float)count;
        avg_coherence /= (float)count;
        avg_centroid[0] /= (float)count;
        avg_centroid[1] /= (float)count;
        avg_centroid[2] /= (float)count;
    }

    // Update attractor centroids
    attractor_centroids[id * 3 + 0] = avg_centroid[0];
    attractor_centroids[id * 3 + 1] = avg_centroid[1];
    attractor_centroids[id * 3 + 2] = avg_centroid[2];
}
