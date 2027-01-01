#pragma once

#include "forge/types.hpp"

#include <filesystem>

namespace forge {

void generate_spring_angular(const std::filesystem::path& source, const std::filesystem::path& output,
                             const Inventory& inventory, const Analysis& analysis, bool one_to_n);

}  // namespace forge
