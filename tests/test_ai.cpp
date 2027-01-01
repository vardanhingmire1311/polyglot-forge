#include "forge/ai.hpp"
#include "forge/pipeline.hpp"

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

static std::string fake_llm(const std::string& prompt) {
    (void)prompt;
    return "public class Translated {}\n";
}

static int g_mock_calls = 0;
static std::size_t g_mock_longest = 0;

static std::string counting_llm(const std::string& prompt) {
    g_mock_calls += 1;
    if (prompt.size() > g_mock_longest) g_mock_longest = prompt.size();
    return "translated chunk\n";
}

TEST(Ai, MockedTransformDoesNotNeedAModel) {
    forge::set_mock_llm(fake_llm);
    forge::AiOptions opt;
    std::string error;
    auto out = forge::ai_complete("translate", opt, error);
    EXPECT_EQ(out, "public class Translated {}\n");
    forge::set_mock_llm(nullptr);
}

TEST(Ai, MissingModelPrintsSetupHintPath) {
    auto st = forge::ai_status();
    if (!st.model_present) {
        EXPECT_NE(st.detail.find("forge ai setup"), std::string::npos);
    }
}

TEST(Ai, StatusReportsCpuFeaturesAndBackend) {
    auto st = forge::ai_status();
    EXPECT_FALSE(st.cpu_features.empty());
    EXPECT_FALSE(st.cpu_variant.empty());
#if defined(__x86_64__) || defined(_M_X64)
    EXPECT_NE(st.cpu_features.find("x86_64"), std::string::npos);
    // A CPU without AVX-512 must not be assigned an AVX-512 backend.
    if (st.cpu_features.find("avx512f") == std::string::npos) {
        EXPECT_EQ(st.cpu_variant.find("AVX-512"), std::string::npos);
    }
    if (st.cpu_features.find("avx2") != std::string::npos && st.cpu_features.find("avx512f") == std::string::npos) {
        EXPECT_EQ(st.cpu_variant, "haswell");
    }
#endif
}

TEST(Ai, StatusModelIdMatchesTheFileOnDisk) {
    auto dir = forge::model_dir();
    std::filesystem::create_directories(dir);
    auto small = dir / "qwen2.5-coder-1.5b-instruct-q4_k_m.gguf";
    auto preferred = dir / (forge::choose_model_id(forge::detect_hardware()) + ".gguf");
    bool created = false;
    if (!std::filesystem::exists(preferred) && !std::filesystem::exists(small)) {
        std::ofstream(small) << "gguf";
        created = true;
    }
    auto st = forge::ai_status();
    if (st.model_present) {
        EXPECT_EQ(st.model_id, std::filesystem::path(st.model_path).stem().string());
        EXPECT_NE(st.detail.find(st.model_id), std::string::npos);
    }
    if (created) std::filesystem::remove(small);
}

TEST(Ai, LongPromptIsChunkedAndMarkedNeedsReview) {
    g_mock_calls = 0;
    g_mock_longest = 0;
    forge::set_mock_llm(counting_llm);

    auto source = std::filesystem::temp_directory_path() / "forge-ai-long-src";
    auto output = std::filesystem::temp_directory_path() / "forge-ai-long-out";
    std::filesystem::remove_all(source);
    std::filesystem::remove_all(output);
    std::filesystem::create_directories(source);
    std::ofstream py(source / "strategy.py");
    py << "def signal(price):\n    return price\n";
    // Longer than n_batch (512 tokens) and the previous 2048-token context.
    for (int i = 0; i < 4000; ++i) py << "value_" << i << " = " << i << "\n";
    py.close();

    forge::AiOptions ai;
    auto result = forge::migrate_project(source, "spring-angular", output, false, ai);
    forge::set_mock_llm(nullptr);

    EXPECT_GE(g_mock_calls, 2);
    EXPECT_LE(g_mock_longest, forge::ai_prompt_char_budget() + 256);
    ASSERT_FALSE(result.units.empty());
    bool saw = false;
    for (const auto& unit : result.units) {
        if (unit.name.find("strategy.py") == std::string::npos) continue;
        saw = true;
        EXPECT_EQ(unit.status, "needs-review");
        EXPECT_NE(unit.reason.find("cannot be verified"), std::string::npos);
        EXPECT_NE(unit.reason.find("Spring Boot + Angular"), std::string::npos);
    }
    EXPECT_TRUE(saw);
    EXPECT_FALSE(result.all_verified);
}

TEST(Ai, InferenceFailureStaysNeedsReview) {
    forge::set_mock_llm([](const std::string&) -> std::string { return {}; });
    auto source = std::filesystem::temp_directory_path() / "forge-ai-fail-src";
    auto output = std::filesystem::temp_directory_path() / "forge-ai-fail-out";
    std::filesystem::remove_all(source);
    std::filesystem::remove_all(output);
    std::filesystem::create_directories(source);
    std::ofstream(source / "app.py") << "print('hi')\n";

    forge::AiOptions ai;
    auto result = forge::migrate_project(source, "spring-angular", output, false, ai);
    forge::set_mock_llm(nullptr);

    ASSERT_FALSE(result.units.empty());
    EXPECT_EQ(result.units.front().status, "needs-review");
    EXPECT_NE(result.units.front().reason.find("AI could not translate"), std::string::npos);
}

static int run_worker(const std::filesystem::path& model, const std::filesystem::path& prompt,
                      const std::filesystem::path& out, const std::filesystem::path& err) {
#ifdef _WIN32
    std::string cmd = "\"\"" + (std::filesystem::path(FORGE_BINARY_DIR) / "forge.exe").string() +
                      "\" --llama-worker \"" + model.string() + "\" \"" + prompt.string() + "\" \"" +
                      out.string() + "\" \"" + err.string() + "\"\"";
    return std::system(cmd.c_str());
#else
    auto forge = std::filesystem::path(FORGE_BINARY_DIR) / "forge";
    pid_t pid = fork();
    if (pid == 0) {
        execl(forge.c_str(), forge.c_str(), "--llama-worker", model.c_str(), prompt.c_str(), out.c_str(),
              err.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return 128;
#endif
}

TEST(Ai, WorkerRejectsAMissingModelWithoutAborting) {
    auto dir = std::filesystem::temp_directory_path();
    auto prompt = dir / "forge-worker-prompt.txt";
    auto out = dir / "forge-worker-out.txt";
    auto err = dir / "forge-worker-err.txt";
    std::ofstream(prompt) << "hello";
    std::filesystem::remove(out);
    std::filesystem::remove(err);
    int code = run_worker(dir / "missing-model.gguf", prompt, out, err);
    EXPECT_NE(code, 0);
    EXPECT_TRUE(std::filesystem::exists(err));
}

TEST(Ai, RealModelLongPrompt) {
    const char* model = std::getenv("FORGE_TEST_GGUF");
    if (!model || !std::filesystem::exists(model)) {
        GTEST_SKIP() << "FORGE_TEST_GGUF is not set";
    }
    std::string prompt = "Reply with the word pong only.\n";
    // Well past n_batch 512 and the old n_ctx 2048.
    for (int i = 0; i < 900; ++i) prompt += "alpha beta gamma delta ";
    auto dir = std::filesystem::temp_directory_path();
    auto prompt_path = dir / "forge-real-prompt.txt";
    auto out = dir / "forge-real-out.txt";
    auto err = dir / "forge-real-err.txt";
    std::ofstream(prompt_path) << prompt;
    std::filesystem::remove(out);
    std::filesystem::remove(err);
    int code = run_worker(model, prompt_path, out, err);
    ASSERT_EQ(code, 0) << (std::filesystem::exists(err) ? std::ifstream(err).rdbuf() : nullptr);
    ASSERT_TRUE(std::filesystem::exists(out));
    std::ifstream in(out);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_FALSE(text.empty());
}

TEST(Ai, OptionalOllamaIntegration) {
    // Runs only when a local OpenAI-compatible server is already up.
    if (std::system("curl -sf http://127.0.0.1:11434/api/tags >/dev/null 2>&1") != 0) {
        GTEST_SKIP() << "Ollama is not reachable";
    }
    forge::AiOptions opt;
    opt.endpoint = "http://127.0.0.1:11434/v1";
    opt.model = "qwen2.5-coder";
    std::string error;
    auto out = forge::ai_complete("Return the word pong only.", opt, error);
    EXPECT_FALSE(out.empty()) << error;
}
