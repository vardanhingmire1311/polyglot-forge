#pragma once

#include "forge/types.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace forge {

struct TargetChoice {
    std::string id;
    std::string label;
};

struct GuiSummary {
    std::vector<std::string> languages;
    int files = 0;
    int loc = 0;
    int verified = 0;
    int needs_review = 0;
    std::vector<std::string> reasons;
};

struct GuiState {
    std::string source;
    std::string output;
    int target_index = 0;
    bool one_to_n = true;
    bool use_ai = false;
    bool busy = false;
    float progress = 0.0f;
    std::string status;
    std::vector<std::string> log;
    GuiSummary summary;
    std::string last_output;
    bool model_present = false;
    std::string model_detail;
};

const std::vector<TargetChoice>& gui_targets();
std::filesystem::path default_gui_output(const std::filesystem::path& source);
void gui_log(GuiState& state, const std::string& line);
void gui_refresh_ai(GuiState& state);

// Runs on the caller thread. The GUI calls these from a worker.
bool gui_scan(GuiState& state);
bool gui_plan(GuiState& state);
bool gui_migrate(GuiState& state);
bool gui_validate(GuiState& state);
bool gui_download_model(GuiState& state, bool force_small);

}  // namespace forge
