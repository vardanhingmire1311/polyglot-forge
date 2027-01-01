#pragma once

#include "forge/pipeline.hpp"

#include <string>

namespace forge {

struct Hardware {
    int ram_mb = 0;
    bool gpu = false;
};

struct AiStatus {
    bool model_present = false;
    bool endpoint_configured = false;
    std::string model_path;
    std::string model_id;
    std::string detail;
    std::string cpu_features;
    std::string cpu_variant;
};

Hardware detect_hardware();
std::string choose_model_id(const Hardware& hw);
std::filesystem::path model_dir();
AiStatus ai_status();
int ai_setup(bool force_small);
int ai_models();
std::string ai_complete(const std::string& prompt, const AiOptions& options, std::string& error);

// Character budget that keeps one prompt inside the local model context.
std::size_t ai_prompt_char_budget();

// If argv selects the isolated inference worker, run it and return its exit code.
// Returns -1 when this process is not the worker.
int llama_worker_main(int argc, char** argv);

// Test seam: when set, ai_complete returns this callback's result and never loads a model.
using MockLlm = std::string (*)(const std::string& prompt);
void set_mock_llm(MockLlm mock);

}  // namespace forge
