int forge_gui_main(int argc, char** argv);

#include <cstring>
#include <string>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace {

int run_worker_if_requested(int argc, char** argv) {
    if (argc < 2 || std::strcmp(argv[1], "--llama-worker") != 0) return -1;
#ifdef _WIN32
    HMODULE engine = LoadLibraryA("forge_engine.dll");
    if (!engine) return 1;
    using Fn = int (*)(int, char**);
    auto fn = reinterpret_cast<Fn>(GetProcAddress(engine, "forge_llama_worker"));
#else
#ifdef __APPLE__
    const char* name = "libforge_engine.dylib";
#else
    const char* name = "libforge_engine.so";
#endif
    void* engine = dlopen(name, RTLD_NOW);
    if (!engine) engine = dlopen((std::string("./") + name).c_str(), RTLD_NOW);
    if (!engine) return 1;
    using Fn = int (*)(int, char**);
    auto fn = reinterpret_cast<Fn>(dlsym(engine, "forge_llama_worker"));
#endif
    if (!fn) return 1;
    return fn(argc, argv);
}

}  // namespace

int main(int argc, char** argv) {
    int worker = run_worker_if_requested(argc, argv);
    if (worker >= 0) return worker;
    return forge_gui_main(argc, argv);
}

#ifdef _WIN32
#include <windows.h>
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    int worker = run_worker_if_requested(__argc, __argv);
    if (worker >= 0) return worker;
    return forge_gui_main(__argc, __argv);
}
#endif
