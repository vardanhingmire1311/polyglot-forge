#pragma once

#include "forge/types.hpp"

#include <string>
#include <vector>

namespace forge {

const std::vector<LanguageSpec>& all_languages();
const LanguageSpec* find_language(const std::string& id);
int language_count();
std::vector<std::string> categories();

}  // namespace forge
