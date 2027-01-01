#pragma once

#include "forge/types.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace forge {

struct PlanResult {
    std::string markdown;
};

struct UnitStatus {
    std::string name;
    std::string status;  // verified | needs-review
    std::string reason;
};

struct MigrateResult {
    std::filesystem::path output;
    std::vector<UnitStatus> units;
    bool all_verified = false;
    int exit_code = 1;
};

struct AiOptions {
    bool enabled = true;
    bool no_ai = false;
    std::string endpoint;  // optional OpenAI-compatible override
    std::string model;
    int max_retries = 3;
};

PlanResult write_plan(const std::filesystem::path& source, const std::string& target,
                      const std::filesystem::path& output);
MigrateResult migrate_project(const std::filesystem::path& source, const std::string& target,
                              const std::filesystem::path& output, bool one_to_n, const AiOptions& ai);
int validate_project(const std::filesystem::path& generated);
int write_report(const std::filesystem::path& generated);
int print_status();
int print_languages(bool json);

}  // namespace forge
