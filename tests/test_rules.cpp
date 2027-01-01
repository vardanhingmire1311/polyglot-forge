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

static std::string slurp(const std::filesystem::path& path) {
    std::ifstream in(path);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

TEST(Rules, JavaScriptToTypeScript) {
    auto source = std::filesystem::temp_directory_path() / "forge-js";
    std::filesystem::remove_all(source);
    std::filesystem::create_directories(source);
    std::ofstream(source / "add.js") << "function add(a, b) { return a + b; }\n";
    auto out = std::filesystem::temp_directory_path() / "forge-ts";
    std::filesystem::remove_all(out);
    forge::AiOptions ai;
    ai.no_ai = true;
    forge::migrate_project(source, "typescript", out, false, ai);
    auto text = slurp(out / "src" / "add.ts");
    EXPECT_NE(text.find("function add(a, b)"), std::string::npos);
    EXPECT_TRUE(std::filesystem::exists(out / "tsconfig.json"));
}

TEST(Rules, Php7To8) {
    auto source = std::filesystem::temp_directory_path() / "forge-php7";
    std::filesystem::remove_all(source);
    std::filesystem::create_directories(source);
    std::ofstream(source / "index.php") << "<?php\n$ch = $name{0};\n$n = (real)$ch;\n";
    auto out = std::filesystem::temp_directory_path() / "forge-php8";
    std::filesystem::remove_all(out);
    forge::AiOptions ai;
    ai.no_ai = true;
    forge::migrate_project(source, "php8", out, false, ai);
    auto text = slurp(out / "src" / "index.php");
    EXPECT_NE(text.find("$name[0]"), std::string::npos);
    EXPECT_EQ(text.find("$name{0}"), std::string::npos);
    EXPECT_NE(text.find("(float)"), std::string::npos);
}

TEST(Rules, JavaToKotlinSubset) {
    auto source = std::filesystem::temp_directory_path() / "forge-java-kt";
    std::filesystem::remove_all(source);
    std::filesystem::create_directories(source);
    std::ofstream(source / "Point.java")
        << "package demo;\npublic class Point {\n  private int x;\n  public int getX() { return x; }\n}\n";
    auto out = std::filesystem::temp_directory_path() / "forge-kt";
    std::filesystem::remove_all(out);
    forge::AiOptions ai;
    ai.no_ai = true;
    forge::migrate_project(source, "kotlin", out, false, ai);
    auto text = slurp(out / "src" / "Point.kt");
    EXPECT_NE(text.find("class Point"), std::string::npos);
    EXPECT_NE(text.find("fun getX()"), std::string::npos);
    EXPECT_NE(text.find("return x"), std::string::npos);
}

TEST(Rules, AngularJsToAngular) {
    auto source = std::filesystem::temp_directory_path() / "forge-ng1";
    std::filesystem::remove_all(source);
    std::filesystem::create_directories(source);
    std::ofstream(source / "orders.js")
        << "angular.module('app').controller('Orders', function($scope) { $scope.title = 'Orders'; });\n";
    auto out = std::filesystem::temp_directory_path() / "forge-ng";
    std::filesystem::remove_all(out);
    forge::AiOptions ai;
    ai.no_ai = true;
    forge::migrate_project(source, "angular", out, false, ai);
    auto text = slurp(out / "src" / "Orders.component.ts");
    EXPECT_NE(text.find("standalone: true"), std::string::npos);
    EXPECT_NE(text.find("title = 'Orders'"), std::string::npos);
}

TEST(Hardware, PicksApacheModel) {
    forge::Hardware low{4096, false};
    forge::Hardware high{16384, false};
    EXPECT_EQ(forge::choose_model_id(low), "qwen2.5-coder-1.5b-instruct-q4_k_m");
    EXPECT_EQ(forge::choose_model_id(high), "qwen2.5-coder-7b-instruct-q4_k_m");
}
