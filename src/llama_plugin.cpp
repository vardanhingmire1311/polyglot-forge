#include "forge/llama_plugin.hpp"

#include "llama.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <sys/sysctl.h>
#else
#include <sys/sysinfo.h>
#endif

namespace {

void set_error(char* error, int error_len, const std::string& message) {
    if (!error || error_len <= 0) return;
    std::strncpy(error, message.c_str(), static_cast<std::size_t>(error_len - 1));
    error[error_len - 1] = '\0';
}

int ram_mb() {
#ifdef _WIN32
    MEMORYSTATUSEX st;
    st.dwLength = sizeof(st);
    if (GlobalMemoryStatusEx(&st)) return static_cast<int>(st.ullTotalPhys / (1024 * 1024));
    return 0;
#elif defined(__APPLE__)
    int64_t bytes = 0;
    size_t len = sizeof(bytes);
    if (sysctlbyname("hw.memsize", &bytes, &len, nullptr, 0) == 0) {
        return static_cast<int>(bytes / (1024 * 1024));
    }
    return 0;
#else
    struct sysinfo info {};
    if (sysinfo(&info) == 0) {
        return static_cast<int>((static_cast<unsigned long long>(info.totalram) * info.mem_unit) / (1024 * 1024));
    }
    return 0;
#endif
}

uint32_t choose_ctx(const llama_model* model) {
    // Qwen2.5-Coder supports long context. Stay inside RAM: 16k on a 16 GB machine,
    // 8k otherwise, and never above the model's trained context.
    uint32_t want = ram_mb() >= 16000 ? 16384u : 8192u;
    if (ram_mb() > 0 && ram_mb() < 6000) want = 4096;
    int32_t trained = llama_model_n_ctx_train(model);
    if (trained > 0) want = std::min<uint32_t>(want, static_cast<uint32_t>(trained));
    if (want < 2048) want = 2048;
    return want;
}

bool decode_chunk(llama_context* ctx, llama_batch_ext* batch, const llama_token* tokens, int32_t count,
                  llama_pos pos_0, bool logits_on_last) {
    if (count <= 0) return false;
    llama_batch_ext_clear(batch);
    for (int32_t i = 0; i < count; ++i) {
        int32_t idx = llama_batch_ext_add_token(batch, 0, tokens[i]);
        if (idx < 0) return false;
        llama_pos pos = pos_0 + i;
        if (!llama_batch_ext_set_pos(batch, idx, &pos)) return false;
        if (logits_on_last && i == count - 1) {
            if (!llama_batch_ext_set_output_logits(batch, idx, true)) return false;
        }
    }
    return llama_process(ctx, LLAMA_PROCESS_TYPE_DECODE, batch) == 0;
}

}  // namespace

extern "C" char* forge_llama_generate(const char* model_path, const char* prompt, char* error, int error_len) {
    if (!model_path || !model_path[0] || !prompt) {
        set_error(error, error_len, "missing model or prompt");
        return nullptr;
    }

    llama_backend_init();
    llama_model_params mparams = llama_model_default_params();
    llama_model* model = llama_model_load_from_file(model_path, mparams);
    if (!model) {
        llama_backend_free();
        set_error(error, error_len, "failed to load GGUF model");
        return nullptr;
    }

    llama_context_params cparams = llama_context_default_params();
    cparams.n_ctx = choose_ctx(model);
    // Keep the logical batch modest so prompt evaluation is always chunked explicitly.
    cparams.n_batch = 512;
    cparams.n_ubatch = 512;
    llama_context* ctx = llama_init_from_model(model, cparams);
    if (!ctx) {
        llama_model_free(model);
        llama_backend_free();
        set_error(error, error_len, "failed to create llama context");
        return nullptr;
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
        set_error(error, error_len, "tokenization failed");
        return nullptr;
    }
    tokens.resize(static_cast<std::size_t>(n));

    const uint32_t n_ctx = llama_n_ctx(ctx);
    const uint32_t n_batch = std::max<uint32_t>(1, llama_n_batch(ctx));
    const uint32_t reserve = 128;
    if (n_ctx <= reserve || static_cast<uint32_t>(n) > n_ctx - reserve) {
        llama_free(ctx);
        llama_model_free(model);
        llama_backend_free();
        set_error(error, error_len,
                  "prompt has " + std::to_string(n) + " tokens and does not fit context " + std::to_string(n_ctx));
        return nullptr;
    }

    llama_batch_ext* batch = llama_batch_ext_init(ctx);
    if (!batch) {
        llama_free(ctx);
        llama_model_free(model);
        llama_backend_free();
        set_error(error, error_len, "failed to allocate a decode batch");
        return nullptr;
    }

    // Decode in chunks of at most n_batch. Only the last token of the last chunk asks for logits.
    // Submitting the whole prompt at once overflows the batch, drops the tail, and leaves n_outputs=0,
    // which makes llama_sampler_sample abort.
    int32_t offset = 0;
    bool decoded = true;
    while (offset < n) {
        int32_t count = std::min<int32_t>(static_cast<int32_t>(n_batch), n - offset);
        bool last = offset + count == n;
        if (!decode_chunk(ctx, batch, tokens.data() + offset, count, offset, last)) {
            decoded = false;
            break;
        }
        offset += count;
    }
    if (!decoded || llama_get_logits_ith(ctx, -1) == nullptr) {
        llama_batch_ext_free(batch);
        llama_free(ctx);
        llama_model_free(model);
        llama_backend_free();
        set_error(error, error_len, "prompt decode produced no logits");
        return nullptr;
    }

    llama_sampler* sampler = llama_sampler_chain_init(llama_sampler_chain_default_params());
    llama_sampler_chain_add(sampler, llama_sampler_init_greedy());
    std::string out;
    uint32_t max_tokens = 256;
    if (const char* cap = std::getenv("FORGE_LLAMA_MAX_TOKENS")) {
        int parsed = std::atoi(cap);
        if (parsed > 0) max_tokens = static_cast<uint32_t>(parsed);
    }
    const int max_new = static_cast<int>(std::min<uint32_t>(max_tokens, n_ctx - static_cast<uint32_t>(n) - 1));
    llama_pos pos = n;
    for (int i = 0; i < max_new; ++i) {
        if (llama_get_logits_ith(ctx, -1) == nullptr) break;
        llama_token next = llama_sampler_sample(sampler, ctx, -1);
        if (llama_vocab_is_eog(vocab, next)) break;
        char buf[128];
        int32_t len = llama_token_to_piece(vocab, next, buf, sizeof(buf), 0, false);
        if (len > 0) out.append(buf, static_cast<std::size_t>(len));
        if (!decode_chunk(ctx, batch, &next, 1, pos, true)) break;
        pos += 1;
    }

    llama_sampler_free(sampler);
    llama_batch_ext_free(batch);
    llama_free(ctx);
    llama_model_free(model);
    llama_backend_free();

    char* heap = static_cast<char*>(std::malloc(out.size() + 1));
    if (!heap) {
        set_error(error, error_len, "out of memory");
        return nullptr;
    }
    std::memcpy(heap, out.c_str(), out.size() + 1);
    return heap;
}

extern "C" void forge_llama_free(char* text) {
    std::free(text);
}
