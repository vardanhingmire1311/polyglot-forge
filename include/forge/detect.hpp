#pragma once

#include "forge/types.hpp"

#include <filesystem>
#include <string>

namespace forge {

const LanguageSpec* resolve_language(const std::filesystem::path& path, const std::string& text);

}  // namespace forge
