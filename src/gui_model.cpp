#include "forge/gui_model.hpp"

#include "forge/ai.hpp"
#include "forge/fsutil.hpp"
#include "forge/javaee.hpp"
#include "forge/json_out.hpp"
#include "forge/pipeline.hpp"
#include "forge/scan.hpp"

#include <fstream>
#include <sstream>

namespace forge {

const std::vector<TargetChoice>& gui_targets() {
    static const std::vector<TargetChoice> targets = {
        {"spring-angular", "Spring Boot 3 + Angular"},
        {"spring-boot", "Spring Boot 3 only"},
        {"kotlin", "Kotlin"},
        {"typescript", "TypeScript"},
        {"python3", "Python 3"},
        {"php8", "PHP 8"},
        {"angular", "Angular"},
    };
    return targets;
}

std::filesystem::path default_gui_output(const std::filesystem::path& source) {
    if (source.empty()) return std::filesystem::path("migrated");
    return source.parent_path() / "migrated";
}

void gui_log(GuiState& state, const std::string& line) {
    state.log.push_back(line);
    if (state.log.size() > 400) state.log.erase(state.log.begin());
    state.status = line;
}

void gui_refresh_ai(GuiState& state) {
    auto st = ai_status();
    state.model_present = st.model_present;
    state.model_detail = st.model_present ? ("Model ready: " + st.model_id) : "No local model installed";
    if (!st.cpu_variant.empty()) state.model_detail += " | CPU backend: " + st.cpu_variant;
}

static std::string selected_target(const GuiState& state) {
    const auto& targets = gui_targets();
    if (state.target_index < 0 || state.target_index >= static_cast<int>(targets.size())) return targets.front().id;
    return targets[static_cast<std::size_t>(state.target_index)].id;
}

static bool require_source(GuiState& state) {
    if (state.source.empty() || !std::filesystem::exists(state.source)) {
        gui_log(state, "Choose a source folder first.");
        return false;
    }
    if (state.output.empty()) state.output = default_gui_output(state.source).string();
    return true;
}

static void load_verify_summary(GuiState& state, const std::filesystem::path& output) {
    auto path = output / "verify.json";
    if (!std::filesystem::exists(path)) return;
    std::ifstream in(path);
    std::stringstream buf;
    buf << in.rdbuf();
    std::string text = buf.str();
    state.summary.verified = 0;
    state.summary.needs_review = 0;
    state.summary.reasons.clear();
    std::size_t pos = 0;
    while ((pos = text.find("\"status\":", pos)) != std::string::npos) {
        auto q1 = text.find('"', pos + 9);
        auto q2 = text.find('"', q1 + 1);
        if (q1 == std::string::npos || q2 == std::string::npos) break;
        auto status = text.substr(q1 + 1, q2 - q1 - 1);
        if (status == "verified") state.summary.verified += 1;
        else state.summary.needs_review += 1;
        auto rpos = text.find("\"reason\":", q2);
        if (rpos != std::string::npos && rpos < q2 + 80) {
            auto r1 = text.find('"', rpos + 9);
            auto r2 = text.find('"', r1 + 1);
            if (r1 != std::string::npos && r2 != std::string::npos) {
                auto reason = text.substr(r1 + 1, r2 - r1 - 1);
                if (!reason.empty() && status != "verified") state.summary.reasons.push_back(reason);
            }
        }
        pos = q2 + 1;
    }
}

bool gui_scan(GuiState& state) {
    if (!require_source(state)) return false;
    state.progress = 0.2f;
    gui_log(state, "Scanning " + state.source);
    auto source = std::filesystem::path(state.source);
    auto output = std::filesystem::path(state.output);
    ensure_output_outside_source(source, output);
    auto inv = scan_tree(source, true);
    auto analysis = analyze_inventory(inv, source);
    write_text(output / "inventory.json", inventory_json(inv));
    write_text(output / "analysis.json", analysis_json(analysis));
    write_text(output / "dependency-graph.mmd", dependency_graph_mmd(analysis));
    state.summary = {};
    for (const auto& [id, stats] : inv.languages) {
        state.summary.languages.push_back(id + " (" + std::to_string(stats.files) + " files)");
    }
    state.summary.files = inv.file_count;
    state.summary.loc = inv.loc_total;
    state.last_output = output.string();
    state.progress = 1.0f;
    gui_log(state, "Scan finished: " + std::to_string(inv.file_count) + " files, " + std::to_string(inv.loc_total) + " LOC");
    return true;
}

bool gui_plan(GuiState& state) {
    if (!require_source(state)) return false;
    state.progress = 0.3f;
    auto target = selected_target(state);
    gui_log(state, "Writing plan for " + target);
    write_plan(state.source, target, state.output);
    state.last_output = state.output;
    state.progress = 1.0f;
    gui_log(state, "Plan written to blueprint.md");
    return true;
}

bool gui_migrate(GuiState& state) {
    if (!require_source(state)) return false;
    state.progress = 0.15f;
    auto target = selected_target(state);
    gui_log(state, "Migrating to " + target);
    if (target == "spring-angular") {
        gui_log(state, "Spring Boot + Angular is rule-based only for Java EE. Other languages, including Python, use AI and stay needs-review until verified.");
    }
    if (!state.use_ai) {
        gui_log(state, "Use AI is off. Pairs without a rule-based transform will be marked needs-review.");
    }
    AiOptions ai;
    ai.no_ai = !state.use_ai;
    auto result = migrate_project(state.source, target, state.output, state.one_to_n, ai);
    state.last_output = result.output.string();
    state.summary.verified = 0;
    state.summary.needs_review = 0;
    state.summary.reasons.clear();
    for (const auto& unit : result.units) {
        if (unit.status == "verified") state.summary.verified += 1;
        else {
            state.summary.needs_review += 1;
            state.summary.reasons.push_back(unit.name + ": " + unit.reason);
        }
    }
    if (state.summary.verified == 0 && state.summary.needs_review == 0) load_verify_summary(state, result.output);
    // Refresh language counts from the scan that migrate already wrote.
    auto inv = scan_tree(state.source, false);
    state.summary.files = inv.file_count;
    state.summary.loc = inv.loc_total;
    state.summary.languages.clear();
    for (const auto& [id, stats] : inv.languages) {
        state.summary.languages.push_back(id + " (" + std::to_string(stats.files) + " files)");
    }
    state.progress = 1.0f;
    for (const auto& reason : state.summary.reasons) gui_log(state, reason);
    gui_log(state, result.all_verified ? "Migration verified." : "Migration finished with items that need review.");
    return result.exit_code == 0 || result.exit_code == 2;
}

bool gui_validate(GuiState& state) {
    auto path = state.last_output.empty() ? state.output : state.last_output;
    if (path.empty() || !std::filesystem::exists(path)) {
        gui_log(state, "Nothing to validate yet. Run Migrate first.");
        return false;
    }
    state.progress = 0.4f;
    gui_log(state, "Validating " + path);
    int code = validate_project(path);
    load_verify_summary(state, path);
    state.progress = 1.0f;
    gui_log(state, code == 0 ? "Validation passed." : "Validation needs review. See the log and report.");
    return code == 0;
}

bool gui_download_model(GuiState& state, bool force_small) {
    state.progress = 0.05f;
    gui_log(state, force_small ? "Downloading the small free model." : "Downloading the standard free model.");
    int code = ai_setup(force_small);
    gui_refresh_ai(state);
    state.progress = code == 0 ? 1.0f : 0.0f;
    gui_log(state, code == 0 ? "Model download finished." : "Model download failed. Check the network and curl.");
    return code == 0;
}

}  // namespace forge
