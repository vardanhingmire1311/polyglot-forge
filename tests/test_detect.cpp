#include "forge/detect.hpp"
#include "forge/registry.hpp"
#include "forge/scan.hpp"
#include "forge/symbols.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

static fs::path fixture_root() {
    auto dir = fs::temp_directory_path() / "forge-lang-fixtures";
    fs::create_directories(dir);
    return dir;
}

TEST(Registry, HasOwnerCatalog) {
    EXPECT_GE(forge::language_count(), 120);
    EXPECT_NE(forge::find_language("java"), nullptr);
    EXPECT_NE(forge::find_language("cobol"), nullptr);
    EXPECT_NE(forge::find_language("brainfuck"), nullptr);
    EXPECT_FALSE(forge::find_language("brainfuck")->support.llm_transform);
    EXPECT_TRUE(forge::find_language("java")->support.rule_transform);
}

TEST(Detect, EveryRegisteredLanguage) {
    auto root = fixture_root();
    int detected = 0;
    for (const auto& lang : forge::all_languages()) {
        fs::path file;
        if (!lang.extensions.empty()) {
            file = root / (lang.id + lang.extensions.front());
        } else if (lang.id == "javaee") {
            file = root / "web.xml";
        } else if (lang.id == "angularjs") {
            file = root / "angularjs.js";
        } else {
            file = root / (lang.id + ".txt");
        }
        std::ofstream out(file);
        if (lang.id == "angularjs") out << "angular.module('app', []);\n";
        else if (lang.id == "javaee") out << "<web-app></web-app>\n";
        else if (lang.id == "python") out << "def hello():\n    return 1\n";
        else if (lang.id == "java") out << "public class Hello { public void run() {} }\n";
        else if (lang.id == "mercury") out << ":- module(sample).\n:- pred hello(int::in) is det.\n";
        else out << "sample " << lang.id << "\n";
        out.close();
        auto text = std::string("sample");
        if (lang.id == "angularjs") text = "angular.module('app', []);";
        if (lang.id == "mercury") text = ":- module(sample).\n:- pred hello(int::in) is det.\n";
        const auto* spec = forge::resolve_language(file, text);
        ASSERT_NE(spec, nullptr) << lang.id << " file " << file;
        if (lang.id == "angularjs") EXPECT_EQ(spec->id, "angularjs");
        else if (lang.id == "javaee") EXPECT_EQ(spec->id, "javaee");
        else EXPECT_EQ(spec->id, lang.id) << "detected " << spec->id << " for " << lang.id;
        ++detected;
    }
    EXPECT_EQ(detected, forge::language_count());
    EXPECT_EQ(forge::language_count(), 122);
}

TEST(Scan, CountsLocAndSymbols) {
    auto root = fs::temp_directory_path() / "forge-scan-mini";
    fs::remove_all(root);
    fs::create_directories(root);
    std::ofstream(root / "Hello.java") << "public class Hello {\n  public int add(int a, int b) { return a + b; }\n}\n";
    auto inv = forge::scan_tree(root, true);
    EXPECT_GE(inv.file_count, 1);
    EXPECT_TRUE(inv.languages.count("java"));
    EXPECT_GT(inv.languages.at("java").symbols, 0);
}
