// GUI-side forwarding layer. The engine shared library is loaded on first use,
// after the window has already been shown.

#include "forge/gui_model.hpp"

#include <filesystem>
#include <mutex>
#include <stdexcept>
#include <string>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace forge {
namespace {

std::once_flag g_once;
#ifdef _WIN32
HMODULE g_engine = nullptr;
#else
void* g_engine = nullptr;
#endif

std::filesystem::path module_dir() {
#ifdef _WIN32
    char buf[MAX_PATH]{};
    GetModuleFileNameA(nullptr, buf, MAX_PATH);
    return std::filesystem::path(buf).parent_path();
#else
    return std::filesystem::current_path();
#endif
}

void load_engine() {
#ifdef _WIN32
    auto path = module_dir() / "forge_engine.dll";
    g_engine = LoadLibraryA(path.string().c_str());
    if (!g_engine) g_engine = LoadLibraryA("forge_engine.dll");
#else
#ifdef __APPLE__
    const char* name = "libforge_engine.dylib";
#else
    const char* name = "libforge_engine.so";
#endif
    g_engine = dlopen(name, RTLD_NOW);
    if (!g_engine) g_engine = dlopen((std::string("./") + name).c_str(), RTLD_NOW);
#endif
    if (!g_engine) throw std::runtime_error("could not load the Forge engine module");
}

template <typename Fn>
Fn sym(const char* name) {
    std::call_once(g_once, load_engine);
#ifdef _WIN32
    auto fn = reinterpret_cast<Fn>(GetProcAddress(g_engine, name));
#else
    auto fn = reinterpret_cast<Fn>(dlsym(g_engine, name));
#endif
    if (!fn) throw std::runtime_error(std::string("missing engine symbol ") + name);
    return fn;
}

}  // namespace

const std::vector<TargetChoice>& gui_targets() {
    // Tiny static list. Available before the engine module is loaded.
    static const std::vector<TargetChoice> targets = {
        {"spring-angular", "Spring Boot 3 + Angular"},
        {"spring-boot", "Spring Boot 3 only"},
        {"kotlin", "Kotlin"},
        {"typescript", "TypeScript"},
        {"python3", "Python 3"},
        {"php8", "PHP 8"},
        {"angular", "Angular"},
    };
    return targets;
}

std::filesystem::path default_gui_output(const std::filesystem::path& source) {
    if (source.empty()) return std::filesystem::path("migrated");
    return source.parent_path() / "migrated";
}

void gui_log(GuiState& state, const std::string& line) {
    state.log.push_back(line);
    if (state.log.size() > 400) state.log.erase(state.log.begin());
    state.status = line;
}

void gui_refresh_ai(GuiState& state) {
    using Fn = void (*)(GuiState&);
    sym<Fn>("forge_gui_refresh_ai")(state);
}

bool gui_scan(GuiState& state) {
    using Fn = bool (*)(GuiState&);
    return sym<Fn>("forge_gui_scan")(state);
}

bool gui_plan(GuiState& state) {
    using Fn = bool (*)(GuiState&);
    return sym<Fn>("forge_gui_plan")(state);
}

bool gui_migrate(GuiState& state) {
    using Fn = bool (*)(GuiState&);
    return sym<Fn>("forge_gui_migrate")(state);
}

bool gui_validate(GuiState& state) {
    using Fn = bool (*)(GuiState&);
    return sym<Fn>("forge_gui_validate")(state);
}

bool gui_download_model(GuiState& state, bool force_small) {
    using Fn = bool (*)(GuiState&, bool);
    return sym<Fn>("forge_gui_download_model")(state, force_small);
}

}  // namespace forge
