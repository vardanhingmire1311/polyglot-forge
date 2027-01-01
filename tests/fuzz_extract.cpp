#include "forge/symbols.hpp"

#include <cstdint>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size > 1'000'000) return 0;
    std::string bytes(reinterpret_cast<const char*>(data), size);
    forge::extract_symbols_bytes(bytes, "java");
    forge::extract_symbols_bytes(bytes, "python");
    forge::extract_symbols_bytes(bytes, "cobol");
    return 0;
}
