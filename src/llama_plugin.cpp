#include "forge/llama_plugin.hpp"

#include "llama.h"

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern "C" char* forge_llama_generate(const char* model_path, const char* prompt, char* error, int error_len) {
    auto fail = [&](const char* message) -> char* {
        if (error && error_len > 0) {
            std::strncpy(error, message, static_cast<std::size_t>(error_len - 1));
            error[error_len - 1] = '\0';
        }
        return nullptr;
    };
    if (!model_path || !prompt) return fail("missing model or prompt");

    llama_backend_init();
    llama_model_params mparams = llama_model_default_params();
    llama_model* model = llama_model_load_from_file(model_path, mparams);
    if (!model) {
        llama_backend_free();
        return fail("failed to load GGUF model");
    }
    llama_context_params cparams = llama_context_default_params();
    cparams.n_ctx = 2048;
    llama_context* ctx = llama_init_from_model(model, cparams);
    if (!ctx) {
        llama_model_free(model);
        llama_backend_free();
        return fail("failed to create llama context");
    }
    const llama_vocab* vocab = llama_model_get_vocab(model);
    std::string input(prompt);
    std::vector<llama_token> tokens(input.size() + 8);
    int32_t n = llama_tokenize(vocab, input.c_str(), static_cast<int32_t>(input.size()),
                               tokens.data(), static_cast<int32_t>(tokens.size()), true, false);
    if (n < 0) {
        tokens.resize(static_cast<std::size_t>(-n));
        n = llama_tokenize(vocab, input.c_str(), static_cast<int32_t>(input.size()),
                           tokens.data(), static_cast<int32_t>(tokens.size()), true, false);
    }
    if (n <= 0) {
        llama_free(ctx);
        llama_model_free(model);
        llama_backend_free();
        return fail("tokenization failed");
    }
    tokens.resize(static_cast<std::size_t>(n));

    llama_batch_ext* batch = llama_batch_ext_init(ctx);
    for (llama_token tok : tokens) llama_batch_ext_add_token(batch, 0, tok);
    llama_batch_ext_set_output_logits(batch, n - 1, true);
    if (llama_process(ctx, LLAMA_PROCESS_TYPE_DECODE, batch) != 0) {
        llama_batch_ext_free(batch);
        llama_free(ctx);
        llama_model_free(model);
        llama_backend_free();
        return fail("prompt decode failed");
    }

    llama_sampler* sampler = llama_sampler_chain_init(llama_sampler_chain_default_params());
    llama_sampler_chain_add(sampler, llama_sampler_init_greedy());
    std::string out;
    const llama_token eos = llama_vocab_eos(vocab);
    for (int i = 0; i < 256; ++i) {
        llama_token next = llama_sampler_sample(sampler, ctx, -1);
        if (next == eos) break;
        char buf[128];
        int32_t len = llama_token_to_piece(vocab, next, buf, sizeof(buf), 0, false);
        if (len > 0) out.append(buf, static_cast<std::size_t>(len));
        llama_batch_ext_clear(batch);
        int32_t idx = llama_batch_ext_add_token(batch, 0, next);
        llama_batch_ext_set_output_logits(batch, idx, true);
        if (llama_process(ctx, LLAMA_PROCESS_TYPE_DECODE, batch) != 0) break;
    }
    llama_sampler_free(sampler);
    llama_batch_ext_free(batch);
    llama_free(ctx);
    llama_model_free(model);
    llama_backend_free();

    char* heap = static_cast<char*>(std::malloc(out.size() + 1));
    if (!heap) return fail("out of memory");
    std::memcpy(heap, out.c_str(), out.size() + 1);
    return heap;
}

extern "C" void forge_llama_free(char* text) {
    std::free(text);
}
