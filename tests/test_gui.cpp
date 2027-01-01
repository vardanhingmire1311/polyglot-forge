#include "forge/gui_model.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

TEST(Gui, DefaultOutputIsBesideSource) {
    auto out = forge::default_gui_output("/tmp/legacy-erp");
    EXPECT_EQ(out, std::filesystem::path("/tmp/migrated"));
}

TEST(Gui, TargetCatalogHasFlagship) {
    const auto& targets = forge::gui_targets();
    ASSERT_FALSE(targets.empty());
    EXPECT_EQ(targets.front().id, "spring-angular");
}

TEST(Gui, ScanUpdatesSummary) {
    auto source = std::filesystem::temp_directory_path() / "forge-gui-src";
    auto output = std::filesystem::temp_directory_path() / "forge-gui-out";
    std::filesystem::remove_all(source);
    std::filesystem::remove_all(output);
    std::filesystem::create_directories(source);
    std::ofstream(source / "Hello.java") << "public class Hello { public int n() { return 1; } }\n";

    forge::GuiState state;
    state.source = source.string();
    state.output = output.string();
    ASSERT_TRUE(forge::gui_scan(state));
    EXPECT_GE(state.summary.files, 1);
    EXPECT_GT(state.summary.loc, 0);
    EXPECT_FALSE(state.summary.languages.empty());
    EXPECT_TRUE(std::filesystem::exists(output / "inventory.json"));
}

TEST(Gui, MissingSourceIsRejected) {
    forge::GuiState state;
    EXPECT_FALSE(forge::gui_scan(state));
    EXPECT_FALSE(state.log.empty());
}
