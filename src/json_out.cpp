#include "forge/json_out.hpp"

#include <nlohmann/json.hpp>

namespace forge {
namespace {

nlohmann::json symbol_json(const Symbol& s) {
    return {{"kind", s.kind}, {"name", s.name}, {"line", s.line}, {"signature", s.signature}};
}

}  // namespace

std::string inventory_json(const Inventory& inv) {
    nlohmann::json j;
    j["root"] = inv.root;
    j["name"] = inv.name;
    j["loc_total"] = inv.loc_total;
    j["file_count"] = inv.file_count;
    j["languages"] = nlohmann::json::object();
    for (const auto& [id, st] : inv.languages) {
        j["languages"][id] = {{"files", st.files}, {"loc", st.loc}, {"symbols", st.symbols}};
    }
    j["frameworks"] = inv.frameworks;
    j["build_tools"] = inv.build_tools;
    j["runtimes"] = inv.runtimes;
    j["integrations"] = inv.integrations;
    j["jsps"] = inv.jsps;
    j["properties"] = inv.properties;
    j["databases"] = inv.databases;
    j["files"] = nlohmann::json::array();
    for (const auto& f : inv.files) {
        nlohmann::json fj = {{"path", f.path}, {"language", f.language}, {"loc", f.loc},
                             {"bytes", f.bytes}, {"engine", f.engine}, {"imports", f.imports}};
        fj["symbols"] = nlohmann::json::array();
        for (const auto& s : f.symbols) fj["symbols"].push_back(symbol_json(s));
        j["files"].push_back(std::move(fj));
    }
    return j.dump(2) + "\n";
}

std::string analysis_json(const Analysis& a) {
    auto types = [](const std::vector<JavaType>& items) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& t : items) {
            arr.push_back({{"file", t.file}, {"package", t.package_name}, {"name", t.name},
                           {"kind", t.kind}, {"annotations", t.annotations}, {"fields", t.fields},
                           {"table", t.table}});
        }
        return arr;
    };
    nlohmann::json j;
    j["entities"] = types(a.entities);
    j["services"] = types(a.services);
    j["controllers"] = types(a.controllers);
    j["repositories"] = types(a.repositories);
    j["dtos"] = types(a.dtos);
    j["mdbs"] = types(a.mdbs);
    j["security_rules"] = a.security_rules;
    j["security_roles"] = a.security_roles;
    j["login_config"] = a.login_config;
    j["notes"] = a.notes;
    j["symbols_by_language"] = a.symbols_by_language;
    j["endpoints"] = nlohmann::json::array();
    for (const auto& e : a.endpoints) {
        j["endpoints"].push_back({{"source_file", e.source_file}, {"http_method", e.http_method},
                                  {"path", e.path}, {"handler", e.handler}});
    }
    return j.dump(2) + "\n";
}

}  // namespace forge
