#include "forge/symbols.hpp"

#include "forge/fsutil.hpp"
#include "forge/registry.hpp"

#include <cstring>
#include <regex>
#include <unordered_map>

extern "C" {
#include "tree_sitter/api.h"
const TSLanguage* tree_sitter_java(void);
#ifdef FORGE_TS_JAVASCRIPT
const TSLanguage* tree_sitter_javascript(void);
#endif
#ifdef FORGE_TS_PYTHON
const TSLanguage* tree_sitter_python(void);
#endif
#ifdef FORGE_TS_C
const TSLanguage* tree_sitter_c(void);
#endif
#ifdef FORGE_TS_GO
const TSLanguage* tree_sitter_go(void);
#endif
#ifdef FORGE_TS_JSON
const TSLanguage* tree_sitter_json(void);
#endif
#ifdef FORGE_TS_HTML
const TSLanguage* tree_sitter_html(void);
#endif
#ifdef FORGE_TS_XML
const TSLanguage* tree_sitter_xml(void);
#endif
#ifdef FORGE_TS_PHP
const TSLanguage* tree_sitter_php(void);
#endif
#ifdef FORGE_TS_RUST
const TSLanguage* tree_sitter_rust(void);
#endif
}

namespace forge {
namespace {

const TSLanguage* grammar_for(const std::string& name) {
    if (name == "java") return tree_sitter_java();
#ifdef FORGE_TS_JAVASCRIPT
    if (name == "javascript") return tree_sitter_javascript();
#endif
#ifdef FORGE_TS_PYTHON
    if (name == "python") return tree_sitter_python();
#endif
#ifdef FORGE_TS_C
    if (name == "c") return tree_sitter_c();
#endif
#ifdef FORGE_TS_GO
    if (name == "go") return tree_sitter_go();
#endif
#ifdef FORGE_TS_JSON
    if (name == "json") return tree_sitter_json();
#endif
#ifdef FORGE_TS_HTML
    if (name == "html") return tree_sitter_html();
#endif
#ifdef FORGE_TS_XML
    if (name == "xml") return tree_sitter_xml();
#endif
#ifdef FORGE_TS_PHP
    if (name == "php") return tree_sitter_php();
#endif
#ifdef FORGE_TS_RUST
    if (name == "rust") return tree_sitter_rust();
#endif
    return nullptr;
}

bool interesting(const char* type) {
    static const char* keys[] = {"class", "interface", "function", "method", "struct",
                                 "enum", "module", "program", "constructor", "record"};
    for (auto* k : keys) {
        if (std::strstr(type, k)) return true;
    }
    return false;
}

std::string node_text(TSNode node, const std::string& source) {
    auto start = ts_node_start_byte(node);
    auto end = ts_node_end_byte(node);
    if (end > source.size() || start > end) return {};
    return source.substr(start, end - start);
}

void walk(TSNode node, const std::string& source, std::vector<Symbol>& out) {
    const char* type = ts_node_type(node);
    if (interesting(type) && !ts_node_is_extra(node)) {
        TSNode name = ts_node_child_by_field_name(node, "name", 4);
        if (ts_node_is_null(name)) {
            uint32_t n = ts_node_named_child_count(node);
            for (uint32_t i = 0; i < n; ++i) {
                TSNode ch = ts_node_named_child(node, i);
                const char* ct = ts_node_type(ch);
                if (std::strcmp(ct, "identifier") == 0 || std::strcmp(ct, "type_identifier") == 0 ||
                    std::strcmp(ct, "property_identifier") == 0) {
                    name = ch;
                    break;
                }
            }
        }
        if (!ts_node_is_null(name)) {
            Symbol s;
            s.kind = type;
            s.name = node_text(name, source);
            s.line = static_cast<int>(ts_node_start_point(node).row) + 1;
            if (!s.name.empty() && s.name.size() < 200) out.push_back(std::move(s));
        }
    }
    uint32_t count = ts_node_child_count(node);
    for (uint32_t i = 0; i < count; ++i) walk(ts_node_child(node, i), source, out);
}

ExtractResult tree_sitter_extract(const std::string& source, const std::string& grammar) {
    ExtractResult result;
    const TSLanguage* lang = grammar_for(grammar);
    if (!lang) return result;
    TSParser* parser = ts_parser_new();
    if (!parser) return result;
    if (!ts_parser_set_language(parser, lang)) {
        ts_parser_delete(parser);
        return result;
    }
    TSTree* tree = ts_parser_parse_string(parser, nullptr, source.c_str(),
                                          static_cast<uint32_t>(source.size()));
    if (tree) {
        walk(ts_tree_root_node(tree), source, result.symbols);
        ts_tree_delete(tree);
        result.engine = "tree-sitter";
    }
    ts_parser_delete(parser);
    return result;
}

void regex_extract(const std::string& source, const std::string& family, ExtractResult& result) {
    std::vector<std::pair<std::string, std::regex>> pats;
    try {
        if (family == "sql") {
            pats.emplace_back("table", std::regex(R"(CREATE\s+TABLE\s+(?:IF\s+NOT\s+EXISTS\s+)?([A-Za-z_][\w.]*)"));
            pats.emplace_back("procedure", std::regex(R"(CREATE\s+(?:OR\s+REPLACE\s+)?(?:PROCEDURE|FUNCTION)\s+([A-Za-z_][\w.]*)"));
        } else if (family == "cobol") {
            pats.emplace_back("program", std::regex(R"(PROGRAM-ID\.\s+([A-Za-z0-9-]+))", std::regex::icase));
        } else if (family == "lisp") {
            pats.emplace_back("function", std::regex(R"(\((?:defun|defn|define)\s+([^\s\)]+))"));
        } else if (family == "hdl") {
            pats.emplace_back("module", std::regex(R"(\b(?:module|entity)\s+([A-Za-z_]\w*))"));
        } else if (family == "logic") {
            pats.emplace_back("predicate", std::regex(R"(^([a-z]\w*)\s*(?:\(|:-))", std::regex::multiline));
        } else if (family == "indent") {
            pats.emplace_back("class", std::regex(R"(^\s*class\s+([A-Za-z_]\w*))", std::regex::multiline));
            pats.emplace_back("function", std::regex(R"(^\s*def\s+([A-Za-z_]\w*))", std::regex::multiline));
        } else {
            pats.emplace_back("class", std::regex(R"(\b(?:class|interface|struct|enum)\s+([A-Za-z_]\w*))"));
            pats.emplace_back("function", std::regex(R"(\b(?:function|fn|def|func|procedure|sub)\s+([A-Za-z_]\w*))"));
        }
        for (auto& [kind, re] : pats) {
            for (std::sregex_iterator it(source.begin(), source.end(), re), end; it != end; ++it) {
                Symbol s;
                s.kind = kind;
                s.name = (*it)[1].str();
                s.line = 1;
                result.symbols.push_back(std::move(s));
            }
        }
        std::regex imp(R"(^\s*(?:import|using|#include|require)\s+[<"]?([^>"\n;]+))", std::regex::multiline);
        for (std::sregex_iterator it(source.begin(), source.end(), imp), end; it != end; ++it) {
            result.imports.push_back((*it)[1].str());
        }
    } catch (const std::regex_error&) {
        // Malformed patterns must not take down a scan.
    }
    if (result.engine.empty()) result.engine = "regex";
}

}  // namespace

ExtractResult extract_symbols(const std::string& source, const LanguageSpec& spec) {
    ExtractResult result;
    result.loc = count_loc(source);
    // Cap pathological inputs so a huge file cannot exhaust memory in the parser.
    const std::string& view = source.size() > 2'000'000 ? source.substr(0, 2'000'000) : source;
    if (!spec.tree_sitter.empty()) {
        result = tree_sitter_extract(view, spec.tree_sitter);
        result.loc = count_loc(source);
    }
    if (result.symbols.empty()) {
        regex_extract(view, spec.family, result);
        if (result.engine == "tree-sitter") result.engine = "tree-sitter+regex";
    }
    return result;
}

ExtractResult extract_symbols_bytes(const std::string& bytes, const std::string& language_id) {
    const LanguageSpec* spec = find_language(language_id);
    LanguageSpec fallback;
    fallback.id = "java";
    fallback.tree_sitter = "java";
    fallback.family = "c-like";
    return extract_symbols(bytes, spec ? *spec : fallback);
}

}  // namespace forge
