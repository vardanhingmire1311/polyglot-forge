#include "forge/detect.hpp"

#include "forge/fsutil.hpp"
#include "forge/registry.hpp"

#include <cctype>
#include <regex>

namespace forge {
namespace {

std::string compound_ext(const std::filesystem::path& path) {
    auto name = to_lower(path.filename().string());
    if (ends_with(name, ".mongodb.js")) return ".mongodb.js";
    return to_lower(path.extension().string());
}

bool contains(const std::string& text, const std::string& needle) {
    return text.find(needle) != std::string::npos;
}

}  // namespace

const LanguageSpec* resolve_language(const std::filesystem::path& path, const std::string& text) {
    const auto name = path.filename().string();
    const auto ext = compound_ext(path);
    const auto lower_name = to_lower(name);

    if (lower_name == "web.xml" || lower_name == "ejb-jar.xml" || lower_name == "persistence.xml") {
        return find_language("javaee");
    }
    if (ext == ".h") {
        if (contains(text, "@interface") || contains(text, "@implementation")) return find_language("objc");
        if (contains(text, "class ") || contains(text, "namespace ")) return find_language("cpp");
        return find_language("c");
    }
    if (ext == ".m") {
        if (contains(text, ":- module") || contains(text, ":- pred")) return find_language("mercury");
        if (contains(text, "@interface") || contains(text, "#import")) return find_language("objc");
        return find_language("matlab");
    }
    if (ext == ".pl") {
        if (contains(text, ":-") || std::regex_search(text, std::regex(R"(^[a-z]\w*\(.*\)\.)", std::regex::multiline))) {
            return find_language("prolog");
        }
        return find_language("perl");
    }
    if (ext == ".sql") {
        auto upper = text;
        for (char& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (contains(upper, "VARCHAR2") || contains(upper, "DBMS_")) return find_language("plsql");
        if (contains(upper, "NVARCHAR") || contains(text, "\nGO")) return find_language("tsql");
        return find_language("sql");
    }
    if (ext == ".js" && (contains(text, "angular.module") || contains(text, "ng-app"))) {
        return find_language("angularjs");
    }
    if (ext == ".xhtml" && (contains(text, "jakarta.faces") || contains(text, "javax.faces") || contains(text, "xmlns:h="))) {
        return find_language("jsf");
    }
    if (ext == ".r") return find_language("r");
    if (ext == ".d") return find_language("d");
    if (ext == ".cl") {
        if (contains(text, "defun") || contains(text, "defpackage") || (!text.empty() && text.front() == '(')) {
            return find_language("lisp");
        }
        return find_language("opencl");
    }

    const LanguageSpec* hit = nullptr;
    int hits = 0;
    for (const auto& lang : all_languages()) {
        for (const auto& e : lang.extensions) {
            if (e == ext) {
                hit = &lang;
                ++hits;
            }
        }
        for (const auto& fn : lang.filenames) {
            if (fn == name && lang.extensions.empty()) return &lang;
        }
    }
    if (hits == 1) return hit;
    if (hits > 1) {
        // Prefer the first registered language for a shared extension; content hints can override above.
        for (const auto& lang : all_languages()) {
            for (const auto& e : lang.extensions) {
                if (e == ext) return &lang;
            }
        }
    }
    return nullptr;
}

}  // namespace forge
