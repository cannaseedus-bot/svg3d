#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <vector>

using Microsoft::WRL::ComPtr;

// Pattern signature structure (matches HLSL)
struct PatternSignature
{
    float energy;
    float coherence;
    float centroid[3];
    float radius;
    uint32_t cluster_id;
    float confidence;
    uint32_t _pad[2];
};

class GPUAttractorDetector
{
public:
    GPUAttractorDetector();
    ~GPUAttractorDetector();

    bool init(ID3D11Device* device, ID3D11DeviceContext* context);
    
    bool compute_signatures(
        ID3D11ShaderResourceView* nodes_srv,
        uint32_t node_count,
        uint32_t band_count
    );

    bool update_attractors(
        uint32_t attractor_count
    );

    std::vector<PatternSignature> get_signatures() const;
    std::vector<uint32_t> get_cluster_assignments() const;
    std::vector<float> get_attractor_centroids() const;

private:
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    ComPtr<ID3D11ComputeShader> compute_sigs_shader_;
    ComPtr<ID3D11ComputeShader> update_attr_shader_;

    ComPtr<ID3D11Buffer> pattern_sigs_buffer_;
    ComPtr<ID3D11UnorderedAccessView> pattern_sigs_uav_;
    ComPtr<ID3D11ShaderResourceView> pattern_sigs_srv_;

    ComPtr<ID3D11Buffer> cluster_assignment_buffer_;
    ComPtr<ID3D11UnorderedAccessView> cluster_assignment_uav_;
    ComPtr<ID3D11ShaderResourceView> cluster_assignment_srv_;

    ComPtr<ID3D11Buffer> attractor_centroids_buffer_;
    ComPtr<ID3D11UnorderedAccessView> attractor_centroids_uav_;
    ComPtr<ID3D11ShaderResourceView> attractor_centroids_srv_;

    ComPtr<ID3D11Buffer> node_config_cbuffer_;

    uint32_t max_nodes_;
    uint32_t max_attractors_;
};
