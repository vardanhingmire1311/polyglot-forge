#pragma once

#include "forge/types.hpp"

#include <string>

namespace forge {

struct ExtractResult {
    std::vector<Symbol> symbols;
    std::vector<std::string> imports;
    std::string engine;
    int loc = 0;
};

ExtractResult extract_symbols(const std::string& source, const LanguageSpec& spec);

// Exposed for fuzzing: must never throw or crash on arbitrary bytes.
ExtractResult extract_symbols_bytes(const std::string& bytes, const std::string& language_id);

}  // namespace forge
