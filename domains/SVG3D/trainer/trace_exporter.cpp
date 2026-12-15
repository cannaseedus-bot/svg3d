// trace_exporter.cpp — Convert XVM execution metrics to JSON traces
//
// Purpose: Extract execution state snapshots from XVM runtime and serialize
// as JSON for downstream tokenization and training.
//
// Input: XVM execution memory, fiber state, SH metric samples
// Output: traces.json with per-step coherence, SH band, and energy metrics

#include <vector>
#include <string>
#include <cstdint>
#include <fstream>
#include <cmath>
#include <iostream>
#include <iomanip>

// Simple JSON serialization (no external dependencies)
class TraceExporter {
public:
    struct Snapshot {
        uint32_t step;
        uint32_t pc;
        float coherence;
        std::vector<float> sh_bands;  // 9 SH bands
        float node_energy_min;
        float node_energy_mean;
        float node_energy_max;
        float timestamp_ms;
    };

    TraceExporter() = default;
    ~TraceExporter() = default;

    // Record one execution step with metrics
    void record_step(
        uint32_t step,
        uint32_t pc,
        float coherence,
        const std::vector<float>& sh_bands,
        float node_energy_min,
        float node_energy_mean,
        float node_energy_max,
        float timestamp_ms
    ) {
        Snapshot snap;
        snap.step = step;
        snap.pc = pc;
        snap.coherence = std::isnan(coherence) ? 0.0f : coherence;
        snap.coherence = std::max(0.0f, std::min(1.0f, snap.coherence));
        
        // Clamp SH bands to [0, 1]
        snap.sh_bands.resize(sh_bands.size());
        for (size_t i = 0; i < sh_bands.size(); ++i) {
            snap.sh_bands[i] = std::isnan(sh_bands[i]) ? 0.0f : sh_bands[i];
            snap.sh_bands[i] = std::max(0.0f, std::min(1.0f, snap.sh_bands[i]));
        }
        
        snap.node_energy_min = std::max(0.0f, std::min(1.0f, node_energy_min));
        snap.node_energy_mean = std::max(0.0f, std::min(1.0f, node_energy_mean));
        snap.node_energy_max = std::max(0.0f, std::min(1.0f, node_energy_max));
        snap.timestamp_ms = std::max(0.0f, timestamp_ms);
        
        traces_.push_back(snap);
    }

    // Export traces to JSON file
    bool save(const std::string& filepath) {
        std::ofstream f(filepath);
        if (!f) {
            std::cerr << "[trace_exporter] cannot open output: " << filepath << "\n";
            return false;
        }

        f << "[\n";
        for (size_t i = 0; i < traces_.size(); ++i) {
            const auto& snap = traces_[i];
            
            f << "  {\n";
            f << "    \"step\": " << snap.step << ",\n";
            f << "    \"pc\": " << snap.pc << ",\n";
            f << "    \"coherence\": " << std::fixed << std::setprecision(6) << snap.coherence << ",\n";
            
            f << "    \"sh_bands\": [";
            for (size_t j = 0; j < snap.sh_bands.size(); ++j) {
                if (j > 0) f << ", ";
                f << std::fixed << std::setprecision(6) << snap.sh_bands[j];
            }
            f << "],\n";
            
            f << "    \"node_energy_min\": " << std::fixed << std::setprecision(6) << snap.node_energy_min << ",\n";
            f << "    \"node_energy_mean\": " << std::fixed << std::setprecision(6) << snap.node_energy_mean << ",\n";
            f << "    \"node_energy_max\": " << std::fixed << std::setprecision(6) << snap.node_energy_max << ",\n";
            f << "    \"timestamp_ms\": " << std::fixed << std::setprecision(3) << snap.timestamp_ms << "\n";
            f << "  }";
            
            if (i < traces_.size() - 1) f << ",";
            f << "\n";
        }
        f << "]\n";
        f.close();

        std::cerr << "[trace_exporter] saved " << traces_.size() << " traces to " << filepath << "\n";
        return true;
    }

    size_t trace_count() const { return traces_.size(); }
    const Snapshot& get_trace(size_t i) const { return traces_[i]; }

private:
    std::vector<Snapshot> traces_;
};

// Standalone CLI interface
int main(int argc, char** argv) {
    std::string output_path = "./traces.json";
    
    // Parse arguments
    for (int i = 1; i < argc - 1; ++i) {
        if (std::string(argv[i]) == "--output") {
            output_path = argv[i + 1];
        }
    }

    TraceExporter exporter;

    // Example: simulate 10 execution steps with realistic metrics
    // In production, this reads from XVM runtime state
    for (uint32_t step = 0; step < 10; ++step) {
        float t = step / 10.0f;
        float coherence = 0.1f + 0.3f * std::sin(t * 3.14159f);
        
        std::vector<float> sh_bands(9);
        for (size_t j = 0; j < 9; ++j) {
            sh_bands[j] = 0.1f * (1.0f + std::sin(t * 3.14159f + j * 0.7f));
        }
        
        float energy_min = 0.01f * (1 + step);
        float energy_mean = 0.1f + 0.05f * std::cos(t * 3.14159f);
        float energy_max = 0.3f + 0.1f * std::sin(t * 3.14159f);
        float timestamp_ms = step * 1.5f;

        exporter.record_step(step, step * 4, coherence, sh_bands, 
                           energy_min, energy_mean, energy_max, timestamp_ms);
    }

    return exporter.save(output_path) ? 0 : 1;
}
