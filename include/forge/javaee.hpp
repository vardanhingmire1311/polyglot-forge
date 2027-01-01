#pragma once

#include "forge/types.hpp"

#include <filesystem>
#include <string>

namespace forge {

Analysis analyze_javaee(const std::filesystem::path& root, const Inventory& inventory);
std::string dependency_graph_mmd(const Analysis& analysis);

}  // namespace forge
