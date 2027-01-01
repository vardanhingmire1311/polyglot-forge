#pragma once

#include "forge/pipeline.hpp"
#include "forge/types.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace forge {

struct DiffCase {
    std::string name;
    std::string input;
    std::string source_output;
    std::string target_output;
    bool match = false;
};

struct VerifyReport {
    std::vector<UnitStatus> units;
    std::vector<DiffCase> diffs;
    std::vector<std::string> missing_endpoints;
    bool compile_ok = false;
    bool tests_ok = false;
    bool contract_ok = false;
    bool differential_ok = false;
    std::string compile_log;
    int verified = 0;
    int total = 0;
};

VerifyReport verify_generated(const std::filesystem::path& source,
                              const std::filesystem::path& generated,
                              const Analysis& analysis);
std::string parity_csv(const Analysis& analysis, const VerifyReport& report);
bool toolchain_exists(const std::string& exe);

}  // namespace forge
