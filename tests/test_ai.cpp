#include "forge/ai.hpp"
#include "forge/pipeline.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

static std::string fake_llm(const std::string& prompt) {
    (void)prompt;
    return "public class Translated {}\n";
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
