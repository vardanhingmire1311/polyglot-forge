#include "forge/verify.hpp"

#include "forge/fsutil.hpp"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#ifdef _WIN32
#define FORGE_POPEN _popen
#define FORGE_PCLOSE _pclose
#else
#define FORGE_POPEN popen
#define FORGE_PCLOSE pclose
#endif

namespace forge {
namespace {

std::string run_capture(const std::string& cmd, int& code) {
    std::array<char, 512> buf{};
    std::string out;
    FILE* pipe = FORGE_POPEN(cmd.c_str(), "r");
    if (!pipe) {
        code = 127;
        return "failed to start command";
    }
    while (fgets(buf.data(), static_cast<int>(buf.size()), pipe)) out += buf.data();
    code = FORGE_PCLOSE(pipe);
#ifndef _WIN32
    if (code != -1) code = code >> 8;
#endif
    return out;
}

std::string mapping_path(std::string p) {
    if (p.empty()) return "/";
    if (p.front() != '/') p.insert(p.begin(), '/');
    if (!p.empty() && p.back() == '*') {
        while (!p.empty() && (p.back() == '*' || p.back() == '/')) p.pop_back();
        if (p.empty()) p = "/";
    }
    return p;
}

bool target_has_path(const std::filesystem::path& generated, const std::string& path) {
    auto root = generated / "backend" / "src" / "main" / "java";
    if (!std::filesystem::exists(root)) return false;
    for (const auto& file : walk_files(root)) {
        auto text = read_text(file);
        if (text.find("@RequestMapping(\"" + path + "\")") != std::string::npos) return true;
    }
    return false;
}

std::filesystem::path find_source_rules(const std::filesystem::path& source) {
    for (const auto& file : walk_files(source)) {
        if (file.filename() == "OrderRules.java") return file;
    }
    return {};
}

}  // namespace

bool toolchain_exists(const std::string& exe) {
#ifdef _WIN32
    std::string cmd = "where " + exe + " >NUL 2>&1";
#else
    std::string cmd = "command -v " + exe + " >/dev/null 2>&1";
#endif
    return std::system(cmd.c_str()) == 0;
}

VerifyReport verify_generated(const std::filesystem::path& source,
                              const std::filesystem::path& generated,
                              const Analysis& analysis) {
    VerifyReport report;
    auto add = [&](const std::string& name, bool ok, const std::string& reason) {
        UnitStatus u;
        u.name = name;
        u.status = ok ? "verified" : "needs-review";
        u.reason = ok ? "compile, tests, and contract checks passed" : reason;
        report.units.push_back(u);
        report.total += 1;
        if (ok) report.verified += 1;
    };

    const bool mvn = toolchain_exists("mvn");
    const bool javac = toolchain_exists("javac");
    if (!mvn) {
        report.compile_log = "Maven is not installed. Install Maven to verify the generated backend.";
        add("backend", false, report.compile_log);
    } else {
        int code = 1;
        auto backend = (generated / "backend").string();
#ifdef _WIN32
        std::string cmd = "mvn -q -f \"" + backend + "\\pom.xml\" test";
#else
        std::string cmd = "mvn -q -f \"" + backend + "/pom.xml\" test";
#endif
        report.compile_log = run_capture(cmd + " 2>&1", code);
        report.compile_ok = code == 0;
        report.tests_ok = code == 0;
        add("backend", code == 0, code == 0 ? "" : "Maven test failed: " + report.compile_log.substr(0, 500));
    }

    report.contract_ok = true;
    for (const auto& ep : analysis.endpoints) {
        auto path = mapping_path(ep.path);
        if (!target_has_path(generated, path)) {
            report.contract_ok = false;
            report.missing_endpoints.push_back(ep.http_method + " " + path);
        }
    }
    add("api-contract", report.contract_ok,
        report.contract_ok ? "" : "Target is missing source endpoints");

    // Differential golden cases for pure rules shared by the example app.
    report.differential_ok = true;
    auto src_rules = find_source_rules(source);
    auto tgt_rules = generated / "backend" / "src" / "main" / "java" / "com" / "acme" / "erp" / "OrderRules.java";
    if (!src_rules.empty() && std::filesystem::exists(tgt_rules) && javac) {
        auto tmp = generated / ".diff";
        std::filesystem::create_directories(tmp / "src");
        std::filesystem::create_directories(tmp / "tgt");
        // Compile copies in the default package so the harness stays small.
        auto strip = [](std::string text) {
            auto pos = text.find("package ");
            if (pos != std::string::npos) {
                auto end = text.find(';', pos);
                if (end != std::string::npos) text.erase(pos, end - pos + 1);
            }
            return text;
        };
        write_text(tmp / "src" / "OrderRules.java", strip(read_text(src_rules)));
        write_text(tmp / "tgt" / "OrderRules.java", strip(read_text(tgt_rules)));
        write_text(tmp / "Harness.java",
                   "public class Harness {\n"
                   "  public static void main(String[] args) {\n"
                   "    String side = args[0];\n"
                   "    System.out.print(OrderRules.lineTotal(4, 5));\n"
                   "    System.out.print(',');\n"
                   "    System.out.print(OrderRules.canCancel(\"NEW\"));\n"
                   "    System.out.print(',');\n"
                   "    System.out.print(OrderRules.canCancel(\"SHIPPED\"));\n"
                   "  }\n"
                   "}\n");
        int c1 = 1, c2 = 1, c3 = 1, c4 = 1;
        run_capture("javac -d \"" + (tmp / "src").string() + "\" \"" + (tmp / "src" / "OrderRules.java").string() +
                        "\" \"" + (tmp / "Harness.java").string() + "\" 2>&1",
                    c1);
        run_capture("javac -d \"" + (tmp / "tgt").string() + "\" \"" + (tmp / "tgt" / "OrderRules.java").string() +
                        "\" \"" + (tmp / "Harness.java").string() + "\" 2>&1",
                    c2);
        std::string so, to;
        if (c1 == 0) so = run_capture("java -cp \"" + (tmp / "src").string() + "\" Harness source", c3);
        if (c2 == 0) to = run_capture("java -cp \"" + (tmp / "tgt").string() + "\" Harness target", c4);
        DiffCase dc;
        dc.name = "OrderRules.lineTotal/canCancel";
        dc.input = "quantity=4,unitPrice=5,status=NEW|SHIPPED";
        dc.source_output = so;
        dc.target_output = to;
        dc.match = c1 == 0 && c2 == 0 && c3 == 0 && c4 == 0 && so == to && !so.empty();
        report.diffs.push_back(dc);
        report.differential_ok = dc.match;
        add("differential-OrderRules", dc.match,
            dc.match ? "" : "Source and target outputs differed or failed to compile");
    } else {
        report.differential_ok = false;
        add("differential-OrderRules", false,
            "Differential harness needs OrderRules.java on both sides and a javac toolchain");
    }

    // Frontend is generated as stubs; mark needs-review unless npm test ran. Honest gate.
    if (toolchain_exists("npm") && std::filesystem::exists(generated / "frontend" / "package.json")) {
        add("frontend", false, "Angular stubs are generated; npm build is not treated as behavioral verification");
    } else {
        add("frontend", false, "Angular toolchain not executed; UI stubs need human review");
    }
    return report;
}

std::string parity_csv(const Analysis& analysis, const VerifyReport& report) {
    std::ostringstream out;
    out << "source_feature,target_feature,status,detail\n";
    for (const auto& e : analysis.entities) {
        out << e.name << ",JPA entity " << e.name << ",generated,review field mapping\n";
    }
    for (const auto& s : analysis.services) {
        out << s.name << ",Spring @Service " << s.name << ",generated,\n";
    }
    for (const auto& c : analysis.controllers) {
        out << c.name << ",RestController," << (report.contract_ok ? "mapped" : "needs-review") << ",\n";
    }
    for (const auto& m : analysis.mdbs) {
        out << m.name << ",Rabbit listener,generated,broker wiring needs review\n";
    }
    for (const auto& ep : analysis.endpoints) {
        bool missing = false;
        auto path = mapping_path(ep.path);
        for (const auto& miss : report.missing_endpoints) {
            if (miss.find(path) != std::string::npos) missing = true;
        }
        out << ep.http_method << " " << ep.path << "," << path << ","
            << (missing ? "missing" : "present") << ",\n";
    }
    for (const auto& d : report.diffs) {
        out << d.name << ",differential," << (d.match ? "match" : "mismatch") << ","
            << d.source_output << " vs " << d.target_output << "\n";
    }
    for (const auto& u : report.units) {
        out << u.name << ",verification," << u.status << "," << u.reason << "\n";
    }
    return out.str();
}

}  // namespace forge
