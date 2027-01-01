#include "forge/scan.hpp"

#include "forge/detect.hpp"
#include "forge/fsutil.hpp"
#include "forge/javaee.hpp"
#include "forge/symbols.hpp"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <thread>

namespace forge {
namespace {

bool is_binary_sample(const std::string& text) {
    const std::size_t n = std::min<std::size_t>(text.size(), 512);
    for (std::size_t i = 0; i < n; ++i) {
        unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == 0) return true;
    }
    return false;
}

void note_build(Inventory& inv, const std::filesystem::path& path, const std::string& text) {
    const auto name = path.filename().string();
    if (name == "pom.xml") inv.build_tools.push_back("maven");
    if (name == "build.gradle" || name == "build.gradle.kts") inv.build_tools.push_back("gradle");
    if (name == "package.json") inv.build_tools.push_back("npm");
    if (name == "go.mod") inv.build_tools.push_back("go");
    if (name == "Cargo.toml") inv.build_tools.push_back("cargo");
    if (name == "composer.json") inv.build_tools.push_back("composer");
    if (name == "Gemfile") inv.build_tools.push_back("bundler");
    if (ends_with(name, ".csproj")) inv.build_tools.push_back("msbuild");
    if (name == "jboss-web.xml" || name == "jboss-deployment-structure.xml") inv.runtimes.push_back("JBoss");
    if (name == "weblogic.xml") inv.runtimes.push_back("WebLogic");
    if (ends_with(name, ".jsp")) inv.jsps.push_back(name);
    if (ends_with(name, ".properties")) inv.properties.push_back(name);
    if (text.find("javax.jms") != std::string::npos || text.find("@MessageDriven") != std::string::npos) {
        inv.integrations.push_back("JMS");
    }
    if (text.find("javax.xml.ws") != std::string::npos) inv.integrations.push_back("SOAP");
    if (text.find("@Path") != std::string::npos) inv.integrations.push_back("REST");
    if (text.find("LdapContext") != std::string::npos) inv.integrations.push_back("LDAP");
    if (text.find("jdbc:") != std::string::npos) inv.databases.push_back(name);
    if (text.find("javaee") != std::string::npos || text.find("javax.ejb") != std::string::npos) {
        inv.frameworks.push_back("java-ee");
    }
    if (text.find("springframework") != std::string::npos) inv.frameworks.push_back("spring");
    if (text.find("django") != std::string::npos) inv.frameworks.push_back("django");
    if (text.find("flask") != std::string::npos) inv.frameworks.push_back("flask");
}

void uniq(std::vector<std::string>& v) {
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
}

}  // namespace

Inventory scan_tree(const std::filesystem::path& root, bool symbols) {
    Inventory inv;
    inv.root = std::filesystem::absolute(root).string();
    inv.name = project_name(root);
    auto files = walk_files(root);

    std::mutex mu;
    const unsigned hw = std::max(1u, std::thread::hardware_concurrency());
    std::vector<std::thread> pool;
    std::atomic<std::size_t> next{0};

    auto worker = [&]() {
        while (true) {
            std::size_t i = next.fetch_add(1);
            if (i >= files.size()) break;
            const auto& path = files[i];
            std::string text;
            try {
                text = read_text(path, 2'000'000);
            } catch (...) {
                continue;
            }
            FileRecord rec;
            rec.path = rel_utf8(root, path);
            rec.bytes = text.size();
            const bool binary = is_binary_sample(text);
            const LanguageSpec* spec = resolve_language(path, binary ? std::string() : text);
            if (!spec) {
                std::lock_guard<std::mutex> lock(mu);
                note_build(inv, path, binary ? std::string() : text);
                continue;
            }
            rec.language = spec->id;
            if (!binary && symbols) {
                auto extracted = extract_symbols(text, *spec);
                rec.symbols = std::move(extracted.symbols);
                rec.imports = std::move(extracted.imports);
                rec.engine = extracted.engine;
                rec.loc = extracted.loc;
            } else if (!binary) {
                rec.loc = count_loc(text);
                rec.engine = "none";
            }
            std::lock_guard<std::mutex> lock(mu);
            note_build(inv, path, binary ? std::string() : text);
            inv.languages[rec.language].files += 1;
            inv.languages[rec.language].loc += rec.loc;
            inv.languages[rec.language].symbols += static_cast<int>(rec.symbols.size());
            inv.loc_total += rec.loc;
            inv.file_count += 1;
            inv.files.push_back(std::move(rec));
        }
    };

    const unsigned n = std::min<unsigned>(hw, 8);
    for (unsigned i = 0; i < n; ++i) pool.emplace_back(worker);
    for (auto& t : pool) t.join();

    uniq(inv.build_tools);
    uniq(inv.runtimes);
    uniq(inv.integrations);
    uniq(inv.frameworks);
    uniq(inv.databases);
    std::sort(inv.files.begin(), inv.files.end(),
              [](const FileRecord& a, const FileRecord& b) { return a.path < b.path; });
    return inv;
}

Analysis analyze_inventory(const Inventory& inventory, const std::filesystem::path& root) {
    Analysis analysis = analyze_javaee(root, inventory);
    for (const auto& [lang, stats] : inventory.languages) {
        analysis.symbols_by_language[lang] = stats.symbols;
    }
    if (inventory.languages.find("javaee") == inventory.languages.end() &&
        inventory.languages.find("java") == inventory.languages.end()) {
        analysis.notes.push_back(
            "Deep framework analysis is implemented for Java EE. Other languages report symbols, LOC, and imports.");
    }
    return analysis;
}

}  // namespace forge
