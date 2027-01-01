#include "forge/ai.hpp"
#include "forge/fsutil.hpp"
#include "forge/javaee.hpp"
#include "forge/json_out.hpp"
#include "forge/pipeline.hpp"
#include "forge/scan.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

void usage() {
    std::cout
        << "Polyglot Forge 0.1.0\n"
        << "  forge scan <path> [--out dir]\n"
        << "  forge plan <path> --to <stack> [--out dir]\n"
        << "  forge migrate <path> --to <stack> [--one-to-n] [--no-ai] [--out dir]\n"
        << "  forge validate <generated-path>\n"
        << "  forge report <generated-path>\n"
        << "  forge status\n"
        << "  forge languages [--json]\n"
        << "  forge ai setup [--small]\n"
        << "  forge ai status\n"
        << "  forge ai models\n";
}

std::string opt(const std::vector<std::string>& args, const std::string& name, const std::string& fallback = "") {
    for (std::size_t i = 0; i + 1 < args.size(); ++i) {
        if (args[i] == name) return args[i + 1];
    }
    return fallback;
}

bool flag(const std::vector<std::string>& args, const std::string& name) {
    for (const auto& a : args) if (a == name) return true;
    return false;
}

}  // namespace

int main(int argc, char** argv) {
    int worker = forge::llama_worker_main(argc, argv);
    if (worker >= 0) return worker;
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
    if (args.empty()) {
#ifdef FORGE_BUILD_GUI
#ifdef _WIN32
        FreeConsole();
        std::string gui = "forge-gui.exe";
        if (std::system("start \"\" forge-gui.exe") == 0) return 0;
#else
        if (std::system("./forge-gui") == 0) return 0;
#endif
#endif
        usage();
        return 1;
    }
    if (args[0] == "-h" || args[0] == "--help") {
        usage();
        return 0;
    }
    try {
        const std::string cmd = args[0];
        if (cmd == "languages") return forge::print_languages(flag(args, "--json"));
        if (cmd == "status") return forge::print_status();
        if (cmd == "ai") {
            if (args.size() < 2) { usage(); return 1; }
            if (args[1] == "setup") return forge::ai_setup(flag(args, "--small"));
            if (args[1] == "models") return forge::ai_models();
            if (args[1] == "status") {
                auto st = forge::ai_status();
                std::cout << st.detail << "\nmodel: " << st.model_id << "\npath: " << st.model_path << "\n";
                std::cout << "cpu: " << st.cpu_features << "\n";
                std::cout << "ggml cpu variant: " << st.cpu_variant << "\n";
                return st.model_present || st.endpoint_configured ? 0 : 1;
            }
        }
        if (cmd == "scan") {
            if (args.size() < 2) { usage(); return 1; }
            forge::fs::path source = args[1];
            auto out = opt(args, "--out");
            auto output = out.empty() ? forge::default_output(forge::project_name(source), "scan") : forge::fs::path(out);
            forge::ensure_output_outside_source(source, output);
            auto inv = forge::scan_tree(source, true);
            auto analysis = forge::analyze_inventory(inv, source);
            forge::write_text(output / "inventory.json", forge::inventory_json(inv));
            forge::write_text(output / "analysis.json", forge::analysis_json(analysis));
            forge::write_text(output / "dependency-graph.mmd", forge::dependency_graph_mmd(analysis));
            std::cout << "Wrote " << output.string() << " (" << inv.file_count << " files, " << inv.loc_total << " LOC)\n";
            return 0;
        }
        if (cmd == "plan") {
            if (args.size() < 2) { usage(); return 1; }
            forge::fs::path source = args[1];
            auto target = opt(args, "--to", "spring-angular");
            auto out = opt(args, "--out");
            auto output = out.empty() ? forge::default_output(forge::project_name(source), target) : forge::fs::path(out);
            forge::ensure_output_outside_source(source, output);
            forge::write_plan(source, target, output);
            std::cout << "Wrote " << (output / "blueprint.md").string() << "\n";
            return 0;
        }
        if (cmd == "migrate") {
            if (args.size() < 2) { usage(); return 1; }
            forge::fs::path source = args[1];
            auto target = opt(args, "--to", "spring-angular");
            auto out = opt(args, "--out");
            auto output = out.empty() ? forge::default_output(forge::project_name(source), target) : forge::fs::path(out);
            forge::AiOptions ai;
            ai.no_ai = flag(args, "--no-ai");
            ai.endpoint = opt(args, "--llm-endpoint");
            auto result = forge::migrate_project(source, target, output, flag(args, "--one-to-n"), ai);
            std::cout << "Output: " << result.output.string() << "\n";
            return result.exit_code;
        }
        if (cmd == "validate") {
            if (args.size() < 2) { usage(); return 1; }
            return forge::validate_project(args[1]);
        }
        if (cmd == "report") {
            if (args.size() < 2) { usage(); return 1; }
            return forge::write_report(args[1]);
        }
        usage();
        return 1;
    } catch (const std::exception& ex) {
        std::cerr << "error: " << ex.what() << "\n";
        return 1;
    }
}
