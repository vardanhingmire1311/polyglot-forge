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
};

Hardware detect_hardware();
std::string choose_model_id(const Hardware& hw);
std::filesystem::path model_dir();
AiStatus ai_status();
int ai_setup(bool force_small);
int ai_models();
std::string ai_complete(const std::string& prompt, const AiOptions& options, std::string& error);

// Test seam: when set, ai_complete returns this callback's result and never loads a model.
using MockLlm = std::string (*)(const std::string& prompt);
void set_mock_llm(MockLlm mock);

}  // namespace forge
