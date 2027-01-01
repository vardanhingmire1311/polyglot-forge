#pragma once

#include "forge/types.hpp"

#include <filesystem>

namespace forge {

Inventory scan_tree(const std::filesystem::path& root, bool symbols = true);
Analysis analyze_inventory(const Inventory& inventory, const std::filesystem::path& root);

}  // namespace forge
