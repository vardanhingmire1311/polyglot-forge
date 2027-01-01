#include "forge/ai.hpp"
#include "forge/pipeline.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

TEST(Plan, WritesBlueprintForAnyTarget) {
    auto source = std::filesystem::temp_directory_path() / "forge-plan-src";
    std::filesystem::remove_all(source);
    std::filesystem::create_directories(source);
    std::ofstream(source / "main.py") << "def run():\n    return 1\n";
    auto out = std::filesystem::temp_directory_path() / "forge-plan-out";
    std::filesystem::remove_all(out);
    forge::write_plan(source, "go", out);
    std::ifstream in(out / "blueprint.md");
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_NE(text.find("implemented, rule-based"), std::string::npos);
    EXPECT_NE(text.find("python"), std::string::npos);
}

TEST(Rules, Python2To3) {
    auto source = std::filesystem::temp_directory_path() / "forge-py2";
    std::filesystem::remove_all(source);
    std::filesystem::create_directories(source);
    std::ofstream(source / "app.py") << "print xrange(3)\nfor k in d.iteritems():\n    pass\n";
    auto out = std::filesystem::temp_directory_path() / "forge-py3";
    std::filesystem::remove_all(out);
    forge::AiOptions ai;
    ai.no_ai = true;
    forge::migrate_project(source, "python3", out, false, ai);
    std::ifstream in(out / "src" / "app.py");
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_NE(text.find("range("), std::string::npos);
    EXPECT_EQ(text.find("xrange("), std::string::npos);
    EXPECT_NE(text.find(".items()"), std::string::npos);
}

TEST(Hardware, PicksApacheModel) {
    forge::Hardware low{4096, false};
    forge::Hardware high{16384, false};
    EXPECT_EQ(forge::choose_model_id(low), "qwen2.5-coder-1.5b-instruct-q4_k_m");
    EXPECT_EQ(forge::choose_model_id(high), "qwen2.5-coder-7b-instruct-q4_k_m");
}
