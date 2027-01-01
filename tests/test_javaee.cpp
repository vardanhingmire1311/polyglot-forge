#include "forge/pipeline.hpp"
#include "forge/scan.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

TEST(JavaEe, ExampleScanAndMigrateBackend) {
    std::filesystem::path source = std::filesystem::path(FORGE_SOURCE_DIR) / "examples" / "legacy-erp";
    ASSERT_TRUE(std::filesystem::exists(source));
    auto inv = forge::scan_tree(source, true);
    EXPECT_TRUE(inv.languages.count("java"));
    auto analysis = forge::analyze_inventory(inv, source);
    EXPECT_FALSE(analysis.entities.empty());
    EXPECT_FALSE(analysis.services.empty());
    EXPECT_FALSE(analysis.controllers.empty());
    EXPECT_FALSE(analysis.endpoints.empty());
    EXPECT_FALSE(analysis.mdbs.empty());

    auto out = std::filesystem::temp_directory_path() / "forge-e2e-erp";
    std::filesystem::remove_all(out);
    forge::AiOptions ai;
    ai.no_ai = true;
    auto result = forge::migrate_project(source, "spring-angular", out, true, ai);
    EXPECT_TRUE(std::filesystem::exists(out / "backend" / "pom.xml"));
    EXPECT_TRUE(std::filesystem::exists(out / "frontend" / "src" / "app" / "orders.component.ts"));
    EXPECT_TRUE(std::filesystem::exists(out / "PARITY_MATRIX.csv"));
    EXPECT_TRUE(std::filesystem::exists(out / "MIGRATION_REPORT.html"));
    // Source must be untouched.
    EXPECT_TRUE(std::filesystem::exists(source / "src/main/java/com/acme/erp/OrderServlet.java"));
    // Honest gate: frontend stubs stay needs-review, so migrate must not claim full verification.
    EXPECT_FALSE(result.all_verified);
    EXPECT_EQ(result.exit_code, 2);
    bool backend_verified = false;
    bool contract_verified = false;
    bool differential_verified = false;
    for (const auto& u : result.units) {
        if (u.name == "backend" && u.status == "verified") backend_verified = true;
        if (u.name == "api-contract" && u.status == "verified") contract_verified = true;
        if (u.name == "differential-OrderRules" && u.status == "verified") differential_verified = true;
        if (u.status != "verified") {
            EXPECT_FALSE(u.reason.empty());
        }
    }
    EXPECT_TRUE(backend_verified) << "generated backend must compile and pass its tests when Maven is present";
    EXPECT_TRUE(contract_verified);
    EXPECT_TRUE(differential_verified);
    std::ifstream parity(out / "PARITY_MATRIX.csv");
    std::string csv((std::istreambuf_iterator<char>(parity)), std::istreambuf_iterator<char>());
    EXPECT_NE(csv.find("differential"), std::string::npos);
    EXPECT_NE(csv.find("match"), std::string::npos);
}
