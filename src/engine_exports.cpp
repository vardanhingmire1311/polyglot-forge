#include "forge/ai.hpp"
#include "forge/gui_model.hpp"

#ifdef _WIN32
#define FORGE_EXPORT extern "C" __declspec(dllexport)
#else
#define FORGE_EXPORT extern "C" __attribute__((visibility("default")))
#endif

FORGE_EXPORT void forge_gui_refresh_ai(forge::GuiState& state) { forge::gui_refresh_ai(state); }
FORGE_EXPORT bool forge_gui_scan(forge::GuiState& state) { return forge::gui_scan(state); }
FORGE_EXPORT bool forge_gui_plan(forge::GuiState& state) { return forge::gui_plan(state); }
FORGE_EXPORT bool forge_gui_migrate(forge::GuiState& state) { return forge::gui_migrate(state); }
FORGE_EXPORT bool forge_gui_validate(forge::GuiState& state) { return forge::gui_validate(state); }
FORGE_EXPORT bool forge_gui_download_model(forge::GuiState& state, bool force_small) {
    return forge::gui_download_model(state, force_small);
}
FORGE_EXPORT int forge_llama_worker(int argc, char** argv) { return forge::llama_worker_main(argc, argv); }
FORGE_EXPORT void forge_engine_warm() {
    // Touch the language registry on a background thread after the first frame.
    forge::gui_targets();
}
