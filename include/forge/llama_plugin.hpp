#pragma once

#ifdef _WIN32
#define FORGE_PLUGIN_API __declspec(dllexport)
#else
#define FORGE_PLUGIN_API __attribute__((visibility("default")))
#endif

extern "C" {

// Returns a heap string allocated with malloc. Caller frees with forge_llama_free.
FORGE_PLUGIN_API char* forge_llama_generate(const char* model_path, const char* prompt, char* error, int error_len);
FORGE_PLUGIN_API void forge_llama_free(char* text);

}
