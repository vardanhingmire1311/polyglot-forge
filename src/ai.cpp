#include "forge/ai.hpp"

#include "forge/fsutil.hpp"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <cstdint>
#include <vector>

#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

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
    if (st.model_present) {
        auto stem = path.stem().string();
        if (!stem.empty()) st.model_id = stem;
    }
    st.endpoint_configured = std::getenv("FORGE_LLM_BASE_URL") != nullptr;
    st.detail = st.model_present ? ("local GGUF ready: " + st.model_id) : "no local model; run forge ai setup";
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

std::size_t ai_prompt_char_budget() {
    auto hw = detect_hardware();
    std::size_t ctx = hw.ram_mb >= 16000 ? 16384 : 8192;
    if (hw.ram_mb > 0 && hw.ram_mb < 6000) ctx = 4096;
    // One character can be one token. Leave room for the instruction and the reply.
    return ctx > 512 ? ctx - 512 : 512;
}

#ifdef FORGE_WITH_LLAMA
static std::string llama_generate(const std::string& model_path, const std::string& prompt, std::string& error);
#endif

int llama_worker_main(int argc, char** argv) {
    if (argc < 2 || std::string(argv[1]) != "--llama-worker") return -1;
    if (argc < 6) return 2;
    std::string error;
#ifdef FORGE_WITH_LLAMA
    auto text = llama_generate(argv[2], read_text(argv[3]), error);
#else
    error = "This build has no in-process llama.cpp";
    std::string text;
#endif
    if (text.empty()) {
        write_text(argv[5], error.empty() ? "llama generation failed" : error);
        return 1;
    }
    write_text(argv[4], text);
    return 0;
}

#ifdef FORGE_WITH_LLAMA
static std::filesystem::path current_executable() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return std::filesystem::path(buf);
#elif defined(__APPLE__)
    char buf[4096]{};
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) == 0) return std::filesystem::path(buf);
    return {};
#else
    std::error_code ec;
    auto path = std::filesystem::read_symlink("/proc/self/exe", ec);
    return ec ? std::filesystem::path{} : path;
#endif
}

static std::filesystem::path find_worker() {
    if (const char* forced = std::getenv("FORGE_WORKER")) {
        if (forced[0] && std::filesystem::exists(forced)) return forced;
    }
    auto self = current_executable();
    auto dir = self.parent_path();
#ifdef _WIN32
    const char* names[] = {"forge.exe", "forge-gui.exe"};
#else
    const char* names[] = {"forge", "forge-gui"};
#endif
    for (const char* name : names) {
        auto candidate = dir / name;
        if (std::filesystem::exists(candidate)) return candidate;
    }
    auto stem = self.filename().string();
    if (stem.find("forge") != std::string::npos) return self;
    return {};
}

static int run_worker(const std::filesystem::path& worker, const std::filesystem::path& model,
                      const std::filesystem::path& prompt, const std::filesystem::path& out,
                      const std::filesystem::path& err) {
#ifdef _WIN32
    std::wstring cmd = L"\"" + worker.wstring() + L"\" --llama-worker \"" + model.wstring() + L"\" \"" +
                       prompt.wstring() + L"\" \"" + out.wstring() + L"\" \"" + err.wstring() + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::wstring cwd = worker.parent_path().wstring();
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                        cwd.empty() ? nullptr : cwd.c_str(), &si, &pi)) {
        return -1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return static_cast<int>(code);
#else
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        auto dir = worker.parent_path().string();
        if (!dir.empty() && chdir(dir.c_str()) != 0) _exit(127);
        execl(worker.c_str(), worker.c_str(), "--llama-worker", model.c_str(), prompt.c_str(), out.c_str(),
              err.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) return -1;
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return 1;
#endif
}

static std::string llama_generate_isolated(const std::string& model_path, const std::string& prompt, std::string& error) {
    auto worker = find_worker();
    if (worker.empty() || std::getenv("FORGE_LLAMA_INPROCESS")) {
        return llama_generate(model_path, prompt, error);
    }
    auto dir = std::filesystem::temp_directory_path();
    auto stamp = std::to_string(static_cast<unsigned long long>(
#ifdef _WIN32
        GetCurrentProcessId()
#else
        getpid()
#endif
        ));
    auto prompt_path = dir / ("forge-llama-prompt-" + stamp + ".txt");
    auto out_path = dir / ("forge-llama-out-" + stamp + ".txt");
    auto err_path = dir / ("forge-llama-err-" + stamp + ".txt");
    write_text(prompt_path, prompt);
    std::filesystem::remove(out_path);
    std::filesystem::remove(err_path);
    int code = run_worker(worker, model_path, prompt_path, out_path, err_path);
    std::filesystem::remove(prompt_path);
    if (code != 0 || !std::filesystem::exists(out_path)) {
        error = std::filesystem::exists(err_path) ? read_text(err_path) : "";
        if (error.empty()) {
            error = "inference worker exited with code " + std::to_string(code) +
                    "; the unit was left for review and the app stayed up";
        }
        std::filesystem::remove(out_path);
        std::filesystem::remove(err_path);
        return {};
    }
    auto text = read_text(out_path);
    std::filesystem::remove(out_path);
    std::filesystem::remove(err_path);
    if (text.empty()) error = "inference worker returned empty output";
    return text;
}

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
        auto beside = current_executable().parent_path() / name;
        lib = dlopen(beside.c_str(), RTLD_NOW);
    }
    if (!lib) {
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
    return llama_generate_isolated(st.model_path, prompt, error);
#else
    error = "This build has no in-process llama.cpp. Set FORGE_LLM_BASE_URL or rebuild with FORGE_WITH_LLAMA=ON.";
    return {};
#endif
}

}  // namespace forge
