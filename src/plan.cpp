#include "forge/pipeline.hpp"

#include "forge/fsutil.hpp"
#include "forge/javaee.hpp"
#include "forge/registry.hpp"
#include "forge/scan.hpp"

#include <sstream>

namespace forge {

static std::string yn(bool v) { return v ? "yes" : "no"; }

PlanResult write_plan(const std::filesystem::path& source, const std::string& target,
                      const std::filesystem::path& output) {
    auto inv = scan_tree(source, true);
    auto analysis = analyze_inventory(inv, source);
    std::ostringstream md;
    md << "# Migration blueprint\n\n";
    md << "- Source: `" << source.string() << "`\n";
    md << "- Target: `" << target << "`\n";
    md << "- Languages detected: " << inv.languages.size() << "\n\n";
    md << "## Target architecture\n\n```mermaid\n";
    md << "graph LR\n  Legacy --> Forge\n  Forge --> Backend[Spring Boot 3]\n  Forge --> Frontend[Angular 17]\n  Forge --> Infra\n```\n\n";
    md << "## Detected languages\n\n| Language | Files | LOC |\n|---|---:|---:|\n";
    for (const auto& [id, st] : inv.languages) {
        md << "| " << id << " | " << st.files << " | " << st.loc << " |\n";
    }
    md << "\n## Component mapping\n\n| Source | Target |\n|---|---|\n";
    md << "| @Stateless EJB | @Service |\n| Servlet | @RestController |\n| @Entity | Spring Data JPA entity |\n";
    md << "| @MessageDriven | RabbitMQ @RabbitListener |\n| JSP | Angular standalone component |\n";
    md << "| web.xml security | Spring Security |\n\n";
    md << "## Library mapping\n\n| Source | OSS replacement |\n|---|---|\n";
    md << "| Java EE / javax.* | Jakarta EE + Spring Boot 3 |\n| JBoss | Embedded Tomcat |\n";
    md << "| JMS broker | RabbitMQ |\n| JSP | Angular |\n| container security | Spring Security |\n\n";
    md << "## Database migration\n\nFlyway `V1__init.sql` is generated from JPA entities. Review types before production.\n\n";
    md << "## API contract preservation\n\nEvery servlet URL pattern in web.xml is emitted as GET and POST mappings. ";
    md << "Validation fails the migration if a source endpoint is missing from the target.\n\n";
    md << "## Transform support\n\n| Path | Status |\n|---|---|\n";
    md << "| Java EE -> Spring Boot 3 + Angular | implemented, rule-based |\n";
    md << "| Python 2 -> 3 | implemented, rule-based |\n";
    md << "| JavaScript -> TypeScript | implemented, rule-based |\n";
    md << "| Java -> Kotlin | implemented, rule-based for simple classes |\n";
    md << "| PHP 5/7 -> 8 | implemented, rule-based subset |\n";
    md << "| AngularJS -> Angular | implemented, component stubs |\n";
    md << "| Any other pair | local AI if a model is installed, otherwise plan only |\n\n";
    md << "## Risk register\n\n";
    md << "| Risk | Mitigation |\n|---|---|\n";
    md << "| Hand-written servlet logic is stubbed | needs-review until tests prove behavior |\n";
    md << "| Security realms in web.xml are simplified | human review of SecurityConfig |\n";
    md << "| AI output can drift | compile-and-retry, symbol parity, temperature 0 |\n\n";
    md << "## Effort\n\nRough estimate: " << (inv.loc_total / 400 + 3) << " engineer-days for review and hardening. ";
    md << "This is a planning number, not a commitment.\n\n";
    md << "## Folder layout\n\n```\nbackend/\nfrontend/\ninfra/\n```\n\n";
    md << "## Assumptions\n\n- Source tree is read-only.\n- JDK 21 and Maven are used to verify the backend.\n";
    md << "- A unit is verified only after compile, tests, and contract checks pass.\n\n";
    md << "## Language catalog support\n\nRegistered languages: " << language_count() << ".\n\n";
    md << "| Id | Plan | Rule transform | LLM |\n|---|---|---|---|\n";
    for (const auto& lang : all_languages()) {
        md << "| " << lang.id << " | " << yn(lang.support.plan) << " | " << yn(lang.support.rule_transform)
           << " | " << yn(lang.support.llm_transform) << " |\n";
    }
    PlanResult result;
    result.markdown = md.str();
    write_text(output / "blueprint.md", result.markdown);
    write_text(output / "dependency-graph.mmd", dependency_graph_mmd(analysis));
    return result;
}

}  // namespace forge
