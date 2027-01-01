#include "forge/symbols.hpp"

#include <gtest/gtest.h>

#include <string>

TEST(Robust, MalformedAndBinaryInputsDoNotCrash) {
    std::string binary(256, '\0');
    binary[0] = static_cast<char>(0xff);
    auto a = forge::extract_symbols_bytes(binary, "java");
    auto b = forge::extract_symbols_bytes("@@@ not java {{{", "java");
    auto c = forge::extract_symbols_bytes(std::string(100000, 'A'), "python");
    EXPECT_GE(a.loc, 0);
    EXPECT_GE(b.loc, 0);
    EXPECT_GE(c.loc, 0);
}
