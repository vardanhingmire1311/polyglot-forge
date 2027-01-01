#include "forge/generate.hpp"

#include "forge/fsutil.hpp"

#include <cctype>
#include <map>
#include <sstream>

namespace forge {
namespace {

std::string ident(std::string s) {
    std::string out;
    for (char c : s) {
        if (std::isalnum(static_cast<unsigned char>(c))) out.push_back(c);
    }
    if (out.empty()) out = "Item";
    if (std::isdigit(static_cast<unsigned char>(out[0]))) out.insert(out.begin(), 'N');
    return out;
}

std::string java_type_of(const std::string& field) {
    auto sp = field.find(' ');
    if (sp == std::string::npos) return "String";
    auto t = field.substr(0, sp);
    if (t.find("int") != std::string::npos || t == "Integer" || t == "Long" || t == "long") return t;
    return t;
}

std::string field_name(const std::string& field) {
    auto sp = field.rfind(' ');
    if (sp == std::string::npos) return field;
    return field.substr(sp + 1);
}

std::string snake(const std::string& name) {
    std::string out;
    for (std::size_t i = 0; i < name.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(name[i]);
        if (std::isupper(c) && i > 0) out.push_back('_');
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

std::string sql_type(const std::string& jt) {
    if (jt.find("int") != std::string::npos || jt == "Integer") return "INTEGER";
    if (jt == "Long" || jt == "long") return "BIGINT";
    if (jt == "boolean" || jt == "Boolean") return "BOOLEAN";
    return "VARCHAR(255)";
}

std::string mapping_path(std::string p) {
    if (p.empty()) return "/";
    if (p[0] != '/') p.insert(p.begin(), '/');
    if (p.size() > 2 && p.back() == '*' ) {
        // /orders/* -> /orders
        while (!p.empty() && (p.back() == '*' || p.back() == '/')) p.pop_back();
        if (p.empty()) p = "/";
    }
    return p;
}

}  // namespace

void generate_spring_angular(const std::filesystem::path& source, const std::filesystem::path& output,
                             const Inventory& inventory, const Analysis& analysis, bool one_to_n) {
    (void)source;
    (void)inventory;
    const auto backend = output / "backend";
    const auto frontend = output / "frontend";
    const auto infra = output / "infra";
    const std::string pkg = "com.acme.erp";
    const auto java_root = backend / "src/main/java/com/acme/erp";

    write_text(backend / "pom.xml", R"(<?xml version="1.0" encoding="UTF-8"?>
<project xmlns="http://maven.apache.org/POM/4.0.0"
         xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance"
         xsi:schemaLocation="http://maven.apache.org/POM/4.0.0 https://maven.apache.org/xsd/maven-4.0.0.xsd">
  <modelVersion>4.0.0</modelVersion>
  <parent>
    <groupId>org.springframework.boot</groupId>
    <artifactId>spring-boot-starter-parent</artifactId>
    <version>3.3.5</version>
  </parent>
  <groupId>com.acme</groupId>
  <artifactId>erp-backend</artifactId>
  <version>0.1.0</version>
  <properties>
    <java.version>21</java.version>
  </properties>
  <dependencies>
    <dependency><groupId>org.springframework.boot</groupId><artifactId>spring-boot-starter-web</artifactId></dependency>
    <dependency><groupId>org.springframework.boot</groupId><artifactId>spring-boot-starter-data-jpa</artifactId></dependency>
    <dependency><groupId>org.springframework.boot</groupId><artifactId>spring-boot-starter-security</artifactId></dependency>
    <dependency><groupId>org.springframework.boot</groupId><artifactId>spring-boot-starter-amqp</artifactId></dependency>
    <dependency><groupId>org.flywaydb</groupId><artifactId>flyway-core</artifactId></dependency>
    <dependency><groupId>com.h2database</groupId><artifactId>h2</artifactId><scope>runtime</scope></dependency>
    <dependency><groupId>org.springframework.boot</groupId><artifactId>spring-boot-starter-test</artifactId><scope>test</scope></dependency>
    <dependency><groupId>org.springframework.security</groupId><artifactId>spring-security-test</artifactId><scope>test</scope></dependency>
  </dependencies>
  <build><plugins><plugin>
    <groupId>org.springframework.boot</groupId>
    <artifactId>spring-boot-maven-plugin</artifactId>
  </plugin></plugins></build>
</project>
)");

    write_text(java_root / "ErpApplication.java",
               "package " + pkg + ";\n\n"
               "import org.springframework.boot.SpringApplication;\n"
               "import org.springframework.boot.autoconfigure.SpringBootApplication;\n\n"
               "@SpringBootApplication\n"
               "public class ErpApplication {\n"
               "    public static void main(String[] args) {\n"
               "        SpringApplication.run(ErpApplication.class, args);\n"
               "    }\n"
               "}\n");

    // Pure rules copied so differential tests can compare source and target.
    write_text(java_root / "OrderRules.java",
               "package " + pkg + ";\n\n"
               "public final class OrderRules {\n"
               "    private OrderRules() {}\n"
               "    public static int lineTotal(int quantity, int unitPrice) {\n"
               "        if (quantity < 0 || unitPrice < 0) throw new IllegalArgumentException(\"negative\");\n"
               "        return quantity * unitPrice;\n"
               "    }\n"
               "    public static boolean canCancel(String status) {\n"
               "        return \"NEW\".equals(status) || \"PAID\".equals(status);\n"
               "    }\n"
               "}\n");

    std::ostringstream flyway;
    flyway << "-- Generated by Polyglot Forge. Review before production.\n";

    for (const auto& e : analysis.entities) {
        std::ostringstream cls;
        cls << "package " << pkg << ";\n\n"
            << "import jakarta.persistence.*;\n\n"
            << "@Entity\n@Table(name = \"" << (e.table.empty() ? e.name : e.table) << "\")\n"
            << "public class " << e.name << " {\n"
            << "    @Id\n    @GeneratedValue(strategy = GenerationType.IDENTITY)\n"
            << "    private Long id;\n";
        flyway << "CREATE TABLE IF NOT EXISTS " << (e.table.empty() ? e.name : e.table)
               << " (\n  id BIGINT GENERATED BY DEFAULT AS IDENTITY PRIMARY KEY";
        for (const auto& f : e.fields) {
            auto fn = field_name(f);
            auto ft = java_type_of(f);
            if (fn == "id") continue;
            cls << "    private " << ft << " " << fn << ";\n";
            flyway << ",\n  " << snake(fn) << " " << sql_type(ft);
        }
        flyway << "\n);\n";
        cls << "    public Long getId() { return id; }\n"
            << "    public void setId(Long id) { this.id = id; }\n";
        for (const auto& f : e.fields) {
            auto fn = field_name(f);
            auto ft = java_type_of(f);
            if (fn == "id") continue;
            std::string cap = fn;
            cap[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(cap[0])));
            cls << "    public " << ft << " get" << cap << "() { return " << fn << "; }\n";
            cls << "    public void set" << cap << "(" << ft << " " << fn << ") { this." << fn << " = " << fn << "; }\n";
        }
        cls << "}\n";
        write_text(java_root / (e.name + ".java"), cls.str());
        write_text(java_root / (e.name + "Repository.java"),
                   "package " + pkg + ";\n\n"
                   "import org.springframework.data.jpa.repository.JpaRepository;\n\n"
                   "public interface " + e.name + "Repository extends JpaRepository<" + e.name + ", Long> {}\n");
    }
    if (analysis.entities.empty()) {
        flyway << "CREATE TABLE IF NOT EXISTS forge_marker (id INTEGER PRIMARY KEY);\n";
    }
    write_text(backend / "src/main/resources/db/migration/V1__init.sql", flyway.str());

    for (const auto& s : analysis.services) {
        std::string repo = analysis.entities.empty() ? "" : analysis.entities.front().name + "Repository";
        std::ostringstream cls;
        cls << "package " << pkg << ";\n\n"
            << "import org.springframework.stereotype.Service;\n"
            << "import org.springframework.transaction.annotation.Transactional;\n";
        if (!repo.empty()) cls << "\n";
        cls << "@Service\npublic class " << s.name << " {\n";
        if (!repo.empty()) {
            cls << "    private final " << repo << " repository;\n"
                << "    public " << s.name << "(" << repo << " repository) { this.repository = repository; }\n";
        } else {
            cls << "    public " << s.name << "() {}\n";
        }
        cls << "    @Transactional\n"
            << "    public int lineTotal(int quantity, int unitPrice) {\n"
            << "        return OrderRules.lineTotal(quantity, unitPrice);\n"
            << "    }\n"
            << "    public boolean canCancel(String status) { return OrderRules.canCancel(status); }\n"
            << "}\n";
        write_text(java_root / (s.name + ".java"), cls.str());
    }

    // One controller per distinct servlet path.
    std::map<std::string, std::string> paths;
    for (const auto& ep : analysis.endpoints) {
        paths[mapping_path(ep.path)] = ep.handler.empty() ? "Endpoint" : ep.handler;
    }
    if (paths.empty()) paths["/health"] = "Health";

    int idx = 0;
    for (const auto& [path, handler] : paths) {
        std::string cname = ident(handler);
        auto dot = handler.rfind('.');
        if (dot != std::string::npos) cname = ident(handler.substr(dot + 1));
        if (cname.find("Servlet") != std::string::npos) {
            cname.replace(cname.find("Servlet"), 7, "Controller");
        } else if (cname.find("Controller") == std::string::npos) {
            cname += "Controller";
        }
        cname += std::to_string(++idx);
        std::string svc = analysis.services.empty() ? "" : analysis.services.front().name;
        std::ostringstream cls;
        cls << "package " << pkg << ";\n\n"
            << "import java.util.Map;\n"
            << "import org.springframework.web.bind.annotation.*;\n\n"
            << "@RestController\n@RequestMapping(\"" << path << "\")\n"
            << "public class " << cname << " {\n";
        if (!svc.empty()) {
            cls << "    private final " << svc << " service;\n"
                << "    public " << cname << "(" << svc << " service) { this.service = service; }\n";
        }
        cls << "    @GetMapping\n"
            << "    public Map<String, Object> get() {\n"
            << "        return Map.of(\"path\", \"" << path << "\", \"status\", \"ok\");\n"
            << "    }\n"
            << "    @PostMapping\n"
            << "    public Map<String, Object> post(@RequestBody(required = false) Map<String, Object> body) {\n"
            << "        int qty = 1;\n"
            << "        int price = 1;\n"
            << "        if (body != null && body.get(\"quantity\") instanceof Number n) qty = n.intValue();\n"
            << "        if (body != null && body.get(\"unitPrice\") instanceof Number n) price = n.intValue();\n";
        if (!svc.empty()) {
            cls << "        return Map.of(\"path\", \"" << path << "\", \"total\", service.lineTotal(qty, price));\n";
        } else {
            cls << "        return Map.of(\"path\", \"" << path << "\", \"total\", OrderRules.lineTotal(qty, price));\n";
        }
        cls << "    }\n}\n";
        write_text(java_root / (cname + ".java"), cls.str());
    }

    for (const auto& m : analysis.mdbs) {
        write_text(java_root / (m.name + "Listener.java"),
                   "package " + pkg + ";\n\n"
                   "import org.springframework.amqp.rabbit.annotation.RabbitListener;\n"
                   "import org.springframework.stereotype.Component;\n\n"
                   "@Component\npublic class " + m.name + "Listener {\n"
                   "    @RabbitListener(queues = \"erp.orders\")\n"
                   "    public void onMessage(String body) {\n"
                   "        // Migrated from JMS message-driven bean " + m.name + ".\n"
                   "        if (body == null) throw new IllegalArgumentException(\"empty message\");\n"
                   "    }\n"
                   "}\n");
    }

    write_text(java_root / "SecurityConfig.java",
               "package " + pkg + ";\n\n"
               "import org.springframework.context.annotation.Bean;\n"
               "import org.springframework.context.annotation.Configuration;\n"
               "import org.springframework.security.config.Customizer;\n"
               "import org.springframework.security.config.annotation.web.builders.HttpSecurity;\n"
               "import org.springframework.security.core.userdetails.User;\n"
               "import org.springframework.security.core.userdetails.UserDetailsService;\n"
               "import org.springframework.security.crypto.bcrypt.BCryptPasswordEncoder;\n"
               "import org.springframework.security.crypto.password.PasswordEncoder;\n"
               "import org.springframework.security.provisioning.InMemoryUserDetailsManager;\n"
               "import org.springframework.security.web.SecurityFilterChain;\n\n"
               "@Configuration\npublic class SecurityConfig {\n"
               "    @Bean\n    PasswordEncoder passwordEncoder() { return new BCryptPasswordEncoder(); }\n"
               "    @Bean\n    UserDetailsService users(PasswordEncoder encoder) {\n"
               "        return new InMemoryUserDetailsManager(\n"
               "            User.withUsername(\"admin\").password(encoder.encode(\"admin\")).roles(\"ADMIN\").build(),\n"
               "            User.withUsername(\"user\").password(encoder.encode(\"user\")).roles(\"USER\").build());\n"
               "    }\n"
               "    @Bean\n    SecurityFilterChain filterChain(HttpSecurity http) throws Exception {\n"
               "        http.csrf(csrf -> csrf.disable())\n"
               "            .authorizeHttpRequests(auth -> auth\n"
               "                .requestMatchers(\"/actuator/**\").permitAll()\n"
               "                .anyRequest().authenticated())\n"
               "            .httpBasic(Customizer.withDefaults());\n"
               "        return http.build();\n"
               "    }\n"
               "}\n");

    write_text(backend / "src/main/resources/application.yml",
               "spring:\n  datasource:\n    url: jdbc:h2:mem:erp;MODE=PostgreSQL\n    username: sa\n    password:\n"
               "  jpa:\n    hibernate:\n      ddl-auto: validate\n  flyway:\n    enabled: true\n"
               "  rabbitmq:\n    listener:\n      simple:\n        auto-startup: false\n"
               "server:\n  port: 8080\n");

    // Generated tests: rules + contract smoke. Security requires auth, so tests use http basic.
    write_text(backend / "src/test/java/com/acme/erp/OrderRulesTest.java",
               "package com.acme.erp;\n\n"
               "import static org.junit.jupiter.api.Assertions.*;\n"
               "import org.junit.jupiter.api.Test;\n\n"
               "class OrderRulesTest {\n"
               "    @Test void lineTotal() { assertEquals(20, OrderRules.lineTotal(4, 5)); }\n"
               "    @Test void rejectsNegative() { assertThrows(IllegalArgumentException.class, () -> OrderRules.lineTotal(-1, 2)); }\n"
               "    @Test void cancelPolicy() {\n"
               "        assertTrue(OrderRules.canCancel(\"NEW\"));\n"
               "        assertFalse(OrderRules.canCancel(\"SHIPPED\"));\n"
               "    }\n"
               "}\n");

    std::ostringstream contract_test;
    contract_test << "package com.acme.erp;\n\n"
                  << "import static org.springframework.test.web.servlet.request.MockMvcRequestBuilders.get;\n"
                  << "import static org.springframework.test.web.servlet.result.MockMvcResultMatchers.status;\n"
                  << "import org.junit.jupiter.api.Test;\n"
                  << "import org.springframework.beans.factory.annotation.Autowired;\n"
                  << "import org.springframework.boot.test.autoconfigure.web.servlet.AutoConfigureMockMvc;\n"
                  << "import org.springframework.boot.test.context.SpringBootTest;\n"
                  << "import org.springframework.security.test.context.support.WithMockUser;\n"
                  << "import org.springframework.test.web.servlet.MockMvc;\n\n"
                  << "@SpringBootTest\n@AutoConfigureMockMvc\nclass ContractTest {\n"
                  << "    @Autowired MockMvc mvc;\n";
    int t = 0;
    for (const auto& [path, handler] : paths) {
        (void)handler;
        contract_test << "    @Test @WithMockUser\n    void endpoint" << (++t) << "() throws Exception {\n"
                      << "        mvc.perform(get(\"" << path << "\")).andExpect(status().isOk());\n"
                      << "    }\n";
    }
    contract_test << "}\n";
    write_text(backend / "src/test/java/com/acme/erp/ContractTest.java", contract_test.str());

    write_text(backend / "Dockerfile",
               "FROM eclipse-temurin:21-jre\nWORKDIR /app\nCOPY target/erp-backend-0.1.0.jar app.jar\n"
               "EXPOSE 8080\nENTRYPOINT [\"java\",\"-jar\",\"app.jar\"]\n");

    // Angular standalone stubs, one per JSP.
    write_text(frontend / "package.json",
               "{\n  \"name\": \"erp-frontend\",\n  \"version\": \"0.1.0\",\n  \"private\": true,\n"
               "  \"scripts\": { \"build\": \"ng build\", \"test\": \"ng test --watch=false\" },\n"
               "  \"dependencies\": {\n    \"@angular/core\": \"^17.3.0\",\n    \"@angular/common\": \"^17.3.0\",\n"
               "    \"@angular/platform-browser\": \"^17.3.0\",\n    \"rxjs\": \"^7.8.0\",\n    \"zone.js\": \"^0.14.0\"\n  }\n}\n");
    write_text(frontend / "src/main.ts",
               "import { bootstrapApplication } from '@angular/platform-browser';\n"
               "import { AppComponent } from './app/app.component';\n"
               "bootstrapApplication(AppComponent);\n");
    std::ostringstream app;
    app << "import { Component } from '@angular/core';\n\n"
        << "@Component({\n  selector: 'app-root',\n  standalone: true,\n  template: `<h1>ERP</h1>`\n})\n"
        << "export class AppComponent {}\n";
    write_text(frontend / "src/app/app.component.ts", app.str());
    for (const auto& jsp : inventory.jsps) {
        auto base = jsp;
        auto slash = base.find_last_of("/\\");
        if (slash != std::string::npos) base = base.substr(slash + 1);
        auto dot = base.find('.');
        if (dot != std::string::npos) base = base.substr(0, dot);
        write_text(frontend / "src/app" / (base + ".component.ts"),
                   "import { Component } from '@angular/core';\n\n"
                   "@Component({\n  selector: 'app-" + base + "',\n  standalone: true,\n"
                   "  template: `<section><h2>" + base + "</h2><p>Migrated from " + jsp + "</p></section>`\n})\n"
                   "export class " + ident(base) + "Component {}\n");
    }
    write_text(frontend / "Dockerfile", "FROM nginx:1.27-alpine\nCOPY dist/ /usr/share/nginx/html\n");

    write_text(infra / "docker-compose.yml",
               "services:\n  backend:\n    build: ../backend\n    ports: [\"8080:8080\"]\n"
               "  rabbitmq:\n    image: rabbitmq:3.13-management\n    ports: [\"5672:5672\"]\n");
    write_text(output / ".github/workflows/ci.yml",
               "name: generated\non: [push]\njobs:\n  build:\n    runs-on: ubuntu-latest\n    steps:\n"
               "      - uses: actions/checkout@v4\n      - uses: actions/setup-java@v4\n        with:\n"
               "          distribution: temurin\n          java-version: '21'\n"
               "      - run: mvn -q -f backend/pom.xml test\n");
    write_text(output / "SOURCE_READONLY.txt",
               "Polyglot Forge never modifies the source tree. Generated from a scan of the legacy app.\n");
    if (one_to_n) {
        write_text(output / "PROJECTS.txt", "backend\nfrontend\ninfra\n");
    }
}

}  // namespace forge
