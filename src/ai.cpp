#include "forge/ai.hpp"

#include "forge/fsutil.hpp"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <vector>

#ifdef FORGE_WITH_LLAMA
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#endif

#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <sys/sysctl.h>
#include <sys/types.h>
#else
#include <sys/sysinfo.h>
#endif

namespace forge {
namespace {

MockLlm g_mock = nullptr;

std::string env_or(const char* key, const std::string& fallback) {
    const char* v = std::getenv(key);
    return v && *v ? std::string(v) : fallback;
}

}  // namespace

void set_mock_llm(MockLlm mock) { g_mock = mock; }

Hardware detect_hardware() {
    Hardware hw;
#ifdef _WIN32
    MEMORYSTATUSEX st;
    st.dwLength = sizeof(st);
    if (GlobalMemoryStatusEx(&st)) hw.ram_mb = static_cast<int>(st.ullTotalPhys / (1024 * 1024));
#elif defined(__APPLE__)
    int64_t bytes = 0;
    size_t len = sizeof(bytes);
    if (sysctlbyname("hw.memsize", &bytes, &len, nullptr, 0) == 0) {
        hw.ram_mb = static_cast<int>(bytes / (1024 * 1024));
    }
#else
    struct sysinfo info {};
    if (sysinfo(&info) == 0) {
        hw.ram_mb = static_cast<int>((info.totalram * info.mem_unit) / (1024 * 1024));
    }
#endif
    hw.gpu = std::getenv("CUDA_VISIBLE_DEVICES") != nullptr || std::filesystem::exists("/dev/nvidia0");
    return hw;
}

std::string choose_model_id(const Hardware& hw) {
    // 7B Q4 needs roughly 8 GB RAM. 3B Qwen2.5-Coder is not Apache-2.0, so the fallback is 1.5B.
    if (hw.ram_mb >= 12000 || hw.gpu) return "qwen2.5-coder-7b-instruct-q4_k_m";
    return "qwen2.5-coder-1.5b-instruct-q4_k_m";
}

std::filesystem::path model_dir() {
#ifdef _WIN32
    auto base = env_or("LOCALAPPDATA", ".");
    return std::filesystem::path(base) / "PolyglotForge" / "models";
#elif defined(__APPLE__)
    auto home = env_or("HOME", ".");
    return std::filesystem::path(home) / "Library" / "Application Support" / "PolyglotForge" / "models";
#else
    auto home = env_or("HOME", ".");
    return std::filesystem::path(home) / ".local" / "share" / "polyglot-forge" / "models";
#endif
}

AiStatus ai_status() {
    AiStatus st;
    auto hw = detect_hardware();
    st.model_id = choose_model_id(hw);
    auto path = model_dir() / (st.model_id + ".gguf");
    // Also accept the alternate size if the preferred file is absent.
    if (!std::filesystem::exists(path)) {
        auto alt = model_dir() / "qwen2.5-coder-1.5b-instruct-q4_k_m.gguf";
        if (std::filesystem::exists(alt)) path = alt;
    }
    st.model_path = path.string();
    st.model_present = std::filesystem::exists(path);
    st.endpoint_configured = std::getenv("FORGE_LLM_BASE_URL") != nullptr;
    st.detail = st.model_present ? "local GGUF ready" : "no local model; run forge ai setup";
    return st;
}

int ai_models() {
    auto hw = detect_hardware();
    std::cout << "Detected RAM MB: " << hw.ram_mb << " GPU: " << (hw.gpu ? "yes" : "no") << "\n";
    std::cout << "qwen2.5-coder-7b-instruct-q4_k_m  Apache-2.0  ~8 GB RAM recommended\n";
    std::cout << "qwen2.5-coder-1.5b-instruct-q4_k_m Apache-2.0  CPU / low RAM fallback\n";
    std::cout << "qwen2.5-coder 3B is omitted: Qwen Research license, not Apache-2.0\n";
    std::cout << "Selected: " << choose_model_id(hw) << "\n";
    return 0;
}

static bool curl_available() {
#ifdef _WIN32
    return std::system("where curl >NUL 2>&1") == 0;
#else
    return std::system("command -v curl >/dev/null 2>&1") == 0;
#endif
}

int ai_setup(bool force_small) {
    auto hw = detect_hardware();
    std::string id = force_small ? "qwen2.5-coder-1.5b-instruct-q4_k_m" : choose_model_id(hw);
    std::string url;
    if (id.find("1.5b") != std::string::npos) {
        url = "https://huggingface.co/Qwen/Qwen2.5-Coder-1.5B-Instruct-GGUF/resolve/main/qwen2.5-coder-1.5b-instruct-q4_k_m.gguf";
    } else {
        url = "https://huggingface.co/Qwen/Qwen2.5-Coder-7B-Instruct-GGUF/resolve/main/qwen2.5-coder-7b-instruct-q4_k_m.gguf";
    }
    auto dir = model_dir();
    std::filesystem::create_directories(dir);
    auto dest = dir / (id + ".gguf");
    if (std::filesystem::exists(dest)) {
        std::cout << "Model already present: " << dest.string() << "\n";
        return 0;
    }
    if (!curl_available()) {
        std::cerr << "curl is required to download the model.\n";
        return 1;
    }
    std::cout << "Downloading " << id << " (Apache-2.0) to " << dest.string() << "\n";
    std::string cmd = "curl -L --fail -o \"" + dest.string() + "\" \"" + url + "\"";
    int rc = std::system(cmd.c_str());
    if (rc != 0) {
        std::error_code ec;
        std::filesystem::remove(dest, ec);
        std::cerr << "Download failed.\n";
        return 1;
    }
    std::cout << "Model ready. migrate will use in-process inference when llama.cpp is linked,\n";
    std::cout << "or an OpenAI-compatible endpoint if FORGE_LLM_BASE_URL is set.\n";
    return 0;
}

#ifdef FORGE_WITH_LLAMA
static std::string llama_generate(const std::string& model_path, const std::string& prompt, std::string& error) {
    using GenerateFn = char* (*)(const char*, const char*, char*, int);
    using FreeFn = void (*)(char*);
#ifdef _WIN32
    HMODULE lib = LoadLibraryA("forge_llama.dll");
    if (!lib) {
        error = "forge_llama.dll was not found next to the application";
        return {};
    }
    auto generate = reinterpret_cast<GenerateFn>(GetProcAddress(lib, "forge_llama_generate"));
    auto release = reinterpret_cast<FreeFn>(GetProcAddress(lib, "forge_llama_free"));
#else
#ifdef __APPLE__
    const char* name = "libforge_llama.dylib";
#else
    const char* name = "libforge_llama.so";
#endif
    void* lib = dlopen(name, RTLD_NOW);
    if (!lib) {
        // Also try the directory of the running executable via a relative name.
        lib = dlopen((std::string("./") + name).c_str(), RTLD_NOW);
    }
    if (!lib) {
        error = "forge_llama module was not found";
        return {};
    }
    auto generate = reinterpret_cast<GenerateFn>(dlsym(lib, "forge_llama_generate"));
    auto release = reinterpret_cast<FreeFn>(dlsym(lib, "forge_llama_free"));
#endif
    if (!generate || !release) {
        error = "forge_llama module is missing its entry points";
        return {};
    }
    char plugin_error[256]{};
    char* text = generate(model_path.c_str(), prompt.c_str(), plugin_error, sizeof(plugin_error));
    if (!text) {
        error = plugin_error[0] ? plugin_error : "llama generation failed";
        return {};
    }
    std::string out(text);
    release(text);
    return out;
}
#endif

std::string ai_complete(const std::string& prompt, const AiOptions& options, std::string& error) {
    if (g_mock) return g_mock(prompt);
    if (options.no_ai || !options.enabled) {
        error = "AI disabled";
        return {};
    }
    auto endpoint = options.endpoint.empty() ? env_or("FORGE_LLM_BASE_URL", "") : options.endpoint;
    if (!endpoint.empty()) {
        // Optional override. Temperature 0 is required by the guardrail policy.
        auto body_path = std::filesystem::temp_directory_path() / "forge-llm-req.json";
        std::string model = options.model.empty() ? env_or("FORGE_LLM_MODEL", "qwen2.5-coder") : options.model;
        std::string body = std::string("{\"model\":\"") + model +
                           "\",\"temperature\":0,\"seed\":1,\"messages\":[{\"role\":\"user\",\"content\":" ;
        // Minimal JSON string escape.
        body += "\"";
        for (char c : prompt) {
            if (c == '"' || c == '\\') body.push_back('\\');
            if (c == '\n') { body += "\\n"; continue; }
            body.push_back(c);
        }
        body += "\"}]}";
        write_text(body_path, body);
        auto out_path = std::filesystem::temp_directory_path() / "forge-llm-resp.json";
        std::string cmd = "curl -sS --fail -H \"Content-Type: application/json\" -d @\"" + body_path.string() +
                          "\" \"" + endpoint + "/chat/completions\" -o \"" + out_path.string() + "\"";
        if (std::system(cmd.c_str()) != 0) {
            error = "OpenAI-compatible endpoint request failed";
            return {};
        }
        return read_text(out_path);
    }
    auto st = ai_status();
    if (!st.model_present) {
        error = "No local model. Run: forge ai setup";
        return {};
    }
#ifdef FORGE_WITH_LLAMA
    return llama_generate(st.model_path, prompt, error);
#else
    error = "This build has no in-process llama.cpp. Set FORGE_LLM_BASE_URL or rebuild with FORGE_WITH_LLAMA=ON.";
    return {};
#endif
}

}  // namespace forge
