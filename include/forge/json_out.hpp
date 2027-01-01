#pragma once

#include "forge/types.hpp"

#include <string>

namespace forge {

std::string inventory_json(const Inventory& inventory);
std::string analysis_json(const Analysis& analysis);

}  // namespace forge
