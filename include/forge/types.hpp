#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace forge {

struct LanguageSupport {
    bool detect = true;
    bool analyze = true;
    bool plan = true;
    bool rule_transform = false;
    bool llm_transform = true;
    std::string notes;
};

struct LanguageSpec {
    std::string id;
    std::string name;
    std::vector<std::string> categories;
    std::vector<std::string> extensions;
    std::vector<std::string> filenames;
    std::string tree_sitter;  // grammar name, empty if regex-only
    std::string family;
    bool migration_meaningful = true;
    LanguageSupport support;
    std::vector<std::string> aliases;
    std::vector<std::string> content_hints;
};

struct Symbol {
    std::string kind;
    std::string name;
    int line = 0;
    std::string signature;
};

struct FileRecord {
    std::string path;
    std::string language;
    int loc = 0;
    std::uint64_t bytes = 0;
    std::vector<Symbol> symbols;
    std::vector<std::string> imports;
    std::string engine;
};

struct LangStats {
    int files = 0;
    int loc = 0;
    int symbols = 0;
};

struct Inventory {
    std::string root;
    std::string name;
    std::map<std::string, LangStats> languages;
    std::vector<std::string> frameworks;
    std::vector<std::string> build_tools;
    std::vector<std::string> runtimes;
    std::vector<std::string> integrations;
    std::vector<std::string> jsps;
    std::vector<std::string> properties;
    std::vector<std::string> databases;
    std::vector<FileRecord> files;
    int loc_total = 0;
    int file_count = 0;
};

struct Endpoint {
    std::string source_file;
    std::string http_method;
    std::string path;
    std::string handler;
};

struct JavaType {
    std::string file;
    std::string package_name;
    std::string name;
    std::string kind;  // entity, service, servlet, mdb, repository, dto, controller, other
    std::vector<std::string> annotations;
    std::vector<std::string> fields;
    std::vector<Endpoint> endpoints;
    std::string table;
};

struct Analysis {
    std::vector<JavaType> entities;
    std::vector<JavaType> services;
    std::vector<JavaType> controllers;
    std::vector<JavaType> repositories;
    std::vector<JavaType> dtos;
    std::vector<JavaType> mdbs;
    std::vector<Endpoint> endpoints;
    std::vector<std::string> security_rules;
    std::vector<std::string> security_roles;
    std::string login_config;
    std::vector<std::string> notes;
    std::map<std::string, int> symbols_by_language;
};

struct TaskRecord {
    std::string name;
    std::string status;
    std::string detail;
};

struct RunLedger {
    std::string phase;
    std::string source;
    std::string target;
    std::string output;
    std::vector<TaskRecord> tasks;
    std::string started_at;
    std::string finished_at;
    bool ok = true;
};

}  // namespace forge
