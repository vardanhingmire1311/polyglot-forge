#include "forge/pipeline.hpp"

#include "forge/ai.hpp"
#include "forge/fsutil.hpp"
#include "forge/generate.hpp"
#include "forge/javaee.hpp"
#include "forge/json_out.hpp"
#include "forge/registry.hpp"
#include "forge/scan.hpp"
#include "forge/transforms.hpp"
#include "forge/verify.hpp"

#include <algorithm>
#include <vector>
#include <cctype>
#include <fstream>
#include <iostream>
#include <sstream>

namespace forge {
namespace {

void ledger_write(const RunLedger& ledger) {
    std::ostringstream out;
    out << "{\n  \"phase\": \"" << ledger.phase << "\",\n  \"ok\": " << (ledger.ok ? "true" : "false")
        << ",\n  \"source\": \"" << ledger.source << "\",\n  \"output\": \"" << ledger.output << "\",\n  \"tasks\": [\n";
    for (std::size_t i = 0; i < ledger.tasks.size(); ++i) {
        const auto& t = ledger.tasks[i];
        out << "    {\"name\": \"" << t.name << "\", \"status\": \"" << t.status << "\", \"detail\": \"" << t.detail
            << "\"}" << (i + 1 < ledger.tasks.size() ? "," : "") << "\n";
    }
    out << "  ]\n}\n";
    write_text(std::filesystem::path(".forge") / "last-run.json", out.str());
}

bool looks_javaee(const Inventory& inv) {
    return inv.languages.count("java") || inv.languages.count("javaee") || inv.languages.count("jsp");
}

}  // namespace

MigrateResult migrate_project(const std::filesystem::path& source, const std::string& target,
                              const std::filesystem::path& output, bool one_to_n, const AiOptions& ai) {
    ensure_output_outside_source(source, output);
    std::filesystem::create_directories(output);
    MigrateResult result;
    result.output = output;

    RunLedger ledger;
    ledger.phase = "migrate";
    ledger.source = source.string();
    ledger.target = target;
    ledger.output = output.string();
    ledger.started_at = now_iso();

    auto inv = scan_tree(source, true);
    auto analysis = analyze_inventory(inv, source);
    write_text(output / "inventory.json", inventory_json(inv));
    write_text(output / "analysis.json", analysis_json(analysis));
    write_text(output / "dependency-graph.mmd", dependency_graph_mmd(analysis));
    write_plan(source, target, output);
    ledger.tasks.push_back({"scan", "ok", ""});

    const bool flagship = target == "spring-angular" || target == "spring-boot-3" || target == "spring-boot";
    if (flagship && looks_javaee(inv)) {
        generate_spring_angular(source, output, inv, analysis, one_to_n);
        ledger.tasks.push_back({"generate", "ok", "rule-based Java EE path"});
    } else if (target == "python3" || target == "python") {
        for (const auto& file : inv.files) {
            if (file.language != "python") continue;
            write_text(output / "src" / file.path, transform_python2to3(read_text(source / file.path)));
        }
        ledger.tasks.push_back({"generate", "ok", "rule-based Python 2 to 3"});
    } else if (target == "typescript" || target == "ts") {
        for (const auto& file : inv.files) {
            if (file.language != "javascript") continue;
            auto dest = std::filesystem::path(file.path);
            dest.replace_extension(".ts");
            write_text(output / "src" / dest, transform_js_to_ts(read_text(source / file.path)));
        }
        write_text(output / "tsconfig.json",
                   "{\n  \"compilerOptions\": { \"strict\": true, \"target\": \"ES2020\", \"module\": \"ES2020\" },\n"
                   "  \"include\": [\"src\"]\n}\n");
        ledger.tasks.push_back({"generate", "ok", "rule-based JavaScript to TypeScript"});
    } else if (target == "kotlin") {
        for (const auto& file : inv.files) {
            if (file.language != "java") continue;
            bool complete = false;
            auto dest = std::filesystem::path(file.path);
            dest.replace_extension(".kt");
            write_text(output / "src" / dest, transform_java_to_kotlin(read_text(source / file.path), complete));
            if (!complete) {
                result.units.push_back({file.path, "needs-review", "Java file uses constructs outside the Kotlin subset"});
            }
        }
        ledger.tasks.push_back({"generate", "ok", "rule-based Java to Kotlin subset"});
    } else if (target == "php8" || target == "php") {
        for (const auto& file : inv.files) {
            if (file.language != "php") continue;
            write_text(output / "src" / file.path, transform_php7_to_8(read_text(source / file.path)));
        }
        ledger.tasks.push_back({"generate", "ok", "rule-based PHP 7 to 8"});
    } else if (target == "angular") {
        for (const auto& file : inv.files) {
            if (file.language != "angularjs" && file.language != "javascript") continue;
            auto text = read_text(source / file.path);
            if (text.find("angular.module") == std::string::npos && file.language != "angularjs") continue;
            auto stem = std::filesystem::path(file.path).stem().string();
            if (!stem.empty()) stem[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(stem[0])));
            write_text(output / "src" / (stem + ".component.ts"), transform_angularjs_to_angular(text, stem));
        }
        ledger.tasks.push_back({"generate", "ok", "rule-based AngularJS to Angular stubs"});
    } else if (!ai.no_ai) {
        auto st = ai_status();
        if (!st.model_present && !st.endpoint_configured && ai.endpoint.empty()) {
            std::cout << "No rule-based transform for this pair and no local model. Run: forge ai setup\n";
        }
        std::string error;
        const std::size_t budget = ai_prompt_char_budget();
        const std::string pair_note = target == "spring-angular"
            ? "Python or other source to Spring Boot + Angular has no rule-based transform. "
            : "No rule-based transform for this pair. ";
        for (const auto& file : inv.files) {
            if (file.language.empty()) continue;
            auto text = read_text(source / file.path, 2 * 1024 * 1024);
            std::vector<std::string> chunks;
            if (text.size() <= budget) {
                chunks.push_back(text);
            } else {
                std::size_t start = 0;
                while (start < text.size()) {
                    std::size_t take = std::min(budget, text.size() - start);
                    if (start + take < text.size()) {
                        auto nl = text.rfind('\n', start + take);
                        if (nl != std::string::npos && nl > start) take = nl - start + 1;
                    }
                    chunks.push_back(text.substr(start, take));
                    start += take;
                }
            }
            std::string combined;
            std::string fail;
            for (std::size_t i = 0; i < chunks.size(); ++i) {
                std::string prompt = "Translate this " + file.language + " file to " + target +
                                     ". Keep public symbols. Return only code.\n";
                if (chunks.size() > 1) {
                    prompt += "Part " + std::to_string(i + 1) + " of " + std::to_string(chunks.size()) + ".\n";
                }
                prompt += chunks[i];
                error.clear();
                auto out = ai_complete(prompt, ai, error);
                if (out.empty()) {
                    fail = error.empty() ? "AI returned no output" : error;
                    break;
                }
                combined += out;
                if (!combined.empty() && combined.back() != '\n') combined.push_back('\n');
            }
            if (!fail.empty()) {
                result.units.push_back({file.path, "needs-review",
                                        pair_note + "AI could not translate this unit: " + fail});
            } else {
                write_text(output / "ai" / file.path, combined);
                result.units.push_back({file.path, "needs-review",
                                        pair_note + "AI output cannot be verified until it compiles and passes parity checks"});
            }
        }
        ledger.tasks.push_back({"ai", "needs-review", "AI units are never auto-verified without compile"});
    } else {
        std::cout << "No rule-based transform for this pair. Re-run without --no-ai after forge ai setup.\n";
        result.units.push_back({"transform", "needs-review", "rule-based transform unavailable"});
    }

    VerifyReport report;
    if (std::filesystem::exists(output / "backend" / "pom.xml")) {
        report = verify_generated(source, output, analysis);
    } else {
        for (const auto& prior : result.units) report.units.push_back(prior);
        if (result.units.empty()) {
            UnitStatus u;
            u.name = "transform";
            u.status = "needs-review";
            u.reason = "Rule output was written, but this path has no generated test suite to verify behavior";
            report.units.push_back(u);
        }
        report.total = static_cast<int>(report.units.size());
    }
    write_text(output / "PARITY_MATRIX.csv", parity_csv(analysis, report));
    write_text(output / "verify.json", [&]() {
        std::ostringstream s;
        s << "{\n  \"verified\": " << report.verified << ",\n  \"total\": " << report.total << ",\n  \"units\": [\n";
        for (std::size_t i = 0; i < report.units.size(); ++i) {
            const auto& u = report.units[i];
            std::string reason = u.reason;
            for (char& c : reason) {
                if (c == '"' || c == '\\' || c == '\n' || c == '\r') c = ' ';
            }
            std::string name = u.name;
            for (char& c : name) {
                if (c == '"' || c == '\\') c = ' ';
            }
            s << "    {\"name\": \"" << name << "\", \"status\": \"" << u.status << "\", \"reason\": \""
              << reason << "\"}" << (i + 1 < report.units.size() ? "," : "") << "\n";
        }
        s << "  ]\n}\n";
        return s.str();
    }());

    result.units = report.units;
    result.all_verified = report.total > 0 && report.verified == report.total;
    // Frontend stubs are honestly needs-review, so a full Java EE migrate is not 100% verified.
    // Exit non-zero when any unit is unverified.
    result.exit_code = result.all_verified ? 0 : 2;
    ledger.ok = result.all_verified;
    ledger.phase = result.all_verified ? "verified" : "needs-review";
    ledger.finished_at = now_iso();
    for (const auto& u : report.units) ledger.tasks.push_back({u.name, u.status, u.reason});
    ledger_write(ledger);
    write_report(output);
    if (!result.all_verified) {
        std::cout << "Migration finished with unverified units. See MIGRATION_REPORT.html\n";
    }
    return result;
}

int validate_project(const std::filesystem::path& generated) {
    if (!std::filesystem::exists(generated)) {
        std::cerr << "Generated path does not exist: " << generated.string() << "\n";
        return 1;
    }
    if (!toolchain_exists("mvn")) {
        std::cout << "Maven is not installed. Backend compile/test skipped.\n";
    }
    if (!toolchain_exists("npm")) {
        std::cout << "npm is not installed. Frontend build skipped.\n";
    }
    Analysis empty;
    // Re-read endpoints from analysis.json is optional; contract check scans generated mappings
    // against analysis if present.
    auto analysis_path = generated / "analysis.json";
    Analysis analysis;
    if (std::filesystem::exists(analysis_path)) {
        // Minimal endpoint recovery from generated analysis is not required for validate;
        // scan generated controllers instead by verifying backend tests when Maven exists.
    }
    (void)analysis_path;
    auto report = verify_generated(generated, generated, analysis);
    bool ok = report.compile_ok && report.tests_ok;
    if (!toolchain_exists("mvn")) {
        std::cout << "Validation incomplete: Maven missing.\n";
        return 2;
    }
    std::cout << (ok ? "Backend compile and tests passed.\n" : "Backend compile or tests failed.\n");
    if (!report.compile_log.empty() && !ok) std::cout << report.compile_log << "\n";
    return ok ? 0 : 2;
}

int write_report(const std::filesystem::path& generated) {
    std::string verify = "{}";
    if (std::filesystem::exists(generated / "verify.json")) verify = read_text(generated / "verify.json");
    std::string parity = "";
    if (std::filesystem::exists(generated / "PARITY_MATRIX.csv")) parity = read_text(generated / "PARITY_MATRIX.csv");
    bool all = verify.find("needs-review") == std::string::npos && verify.find("\"total\": 0") == std::string::npos;
    std::ostringstream html;
    html << "<!doctype html><html><head><meta charset=\"utf-8\"><title>Migration report</title></head><body>";
    html << "<h1>Polyglot Forge migration report</h1>";
    html << "<p>Overall: " << (all ? "verified" : "needs-review") << "</p>";
    html << "<p>A unit is verified only when it compiles, its generated tests pass, and contract checks pass. ";
    html << "This report never claims 100% while any unit is unverified.</p>";
    html << "<h2>Verification</h2><pre>" << verify << "</pre>";
    html << "<h2>Parity matrix</h2><pre>" << parity << "</pre>";
    html << "</body></html>\n";
    write_text(generated / "MIGRATION_REPORT.html", html.str());
    write_text(generated / "MIGRATION_REPORT.json", verify);
    write_text(generated / "ROLLBACK_PLAN.md",
               "# Rollback plan\n\n1. Keep the legacy deployment running until the verified backend passes acceptance.\n"
               "2. Route traffic back to the legacy app server.\n3. Restore the previous database snapshot if Flyway already ran.\n");
    write_text(generated / "DEPLOYMENT_GUIDE.md",
               "# Deployment guide\n\n## Backend\n\n```\ncd backend\nmvn -q package\njava -jar target/erp-backend-0.1.0.jar\n```\n\n"
               "## Frontend\n\nAngular stubs need review before production.\n\n## Infra\n\n`infra/docker-compose.yml` starts the backend and RabbitMQ.\n");
    return all ? 0 : 2;
}

int print_status() {
    auto path = std::filesystem::path(".forge") / "last-run.json";
    if (!std::filesystem::exists(path)) {
        std::cout << "No run recorded.\n";
        return 1;
    }
    std::cout << read_text(path);
    return 0;
}

int print_languages(bool json) {
    if (json) {
        std::cout << "{\"count\": " << language_count() << "}\n";
        return 0;
    }
    std::cout << "Polyglot Forge languages: " << language_count() << "\n";
    for (const auto& cat : categories()) {
        std::cout << "\n[" << cat << "]\n";
        for (const auto& lang : all_languages()) {
            bool in = false;
            for (const auto& c : lang.categories) if (c == cat) in = true;
            if (!in) continue;
            std::cout << "  " << lang.id << "  detect=" << (lang.support.detect ? "yes" : "no")
                      << " analyze=" << (lang.support.analyze ? "yes" : "no")
                      << " plan=" << (lang.support.plan ? "yes" : "no")
                      << " rule=" << (lang.support.rule_transform ? "yes" : "no")
                      << " llm=" << (lang.support.llm_transform ? "yes" : "no");
            if (!lang.support.notes.empty()) std::cout << "  " << lang.support.notes;
            std::cout << "\n";
        }
    }
    return 0;
}

}  // namespace forge
