#include "forge/javaee.hpp"

#include "forge/fsutil.hpp"

#include <map>
#include <regex>
#include <sstream>

namespace forge {
namespace {

std::string slurp(const std::filesystem::path& root, const std::string& rel) {
    return read_text(root / rel);
}

std::vector<std::string> annotations_of(const std::string& text) {
    std::vector<std::string> out;
    std::regex re(R"(@([A-Za-z_][\w]*))");
    for (std::sregex_iterator it(text.begin(), text.end(), re), end; it != end; ++it) {
        out.push_back((*it)[1].str());
    }
    return out;
}

bool has_ann(const std::vector<std::string>& anns, const std::string& name) {
    for (const auto& a : anns) if (a == name) return true;
    return false;
}

std::string class_name(const std::string& text) {
    std::smatch m;
    if (std::regex_search(text, m, std::regex(R"(\b(?:class|interface)\s+([A-Za-z_]\w*))"))) return m[1].str();
    return {};
}

std::string package_name(const std::string& text) {
    std::smatch m;
    if (std::regex_search(text, m, std::regex(R"(package\s+([\w.]+)\s*;)"))) return m[1].str();
    return {};
}

std::vector<std::string> fields_of(const std::string& text) {
    std::vector<std::string> out;
    std::regex re(R"((?:private|protected|public)\s+([\w.<>,\s]+?)\s+([A-Za-z_]\w*)\s*[;=])");
    for (std::sregex_iterator it(text.begin(), text.end(), re), end; it != end; ++it) {
        out.push_back((*it)[1].str() + " " + (*it)[2].str());
    }
    return out;
}

std::string table_of(const std::string& text, const std::string& fallback) {
    std::smatch m;
    if (std::regex_search(text, m, std::regex(R"(@Table\s*\(\s*name\s*=\s*\"([^\"]+)\")"))) return m[1].str();
    return fallback;
}

void parse_web_xml(const std::string& xml, Analysis& analysis) {
    std::regex servlet_re(
        R"(<servlet>[\s\S]*?<servlet-name>\s*([^<]+)\s*</servlet-name>[\s\S]*?<servlet-class>\s*([^<]+)\s*</servlet-class>[\s\S]*?</servlet>)");
    std::regex map_re(
        R"(<servlet-mapping>[\s\S]*?<servlet-name>\s*([^<]+)\s*</servlet-name>[\s\S]*?<url-pattern>\s*([^<]+)\s*</url-pattern>[\s\S]*?</servlet-mapping>)");
    std::map<std::string, std::string> class_by_name;
    for (std::sregex_iterator it(xml.begin(), xml.end(), servlet_re), end; it != end; ++it) {
        class_by_name[(*it)[1].str()] = (*it)[2].str();
    }
    for (std::sregex_iterator it(xml.begin(), xml.end(), map_re), end; it != end; ++it) {
        Endpoint ep;
        ep.handler = class_by_name[(*it)[1].str()];
        ep.path = (*it)[2].str();
        ep.http_method = "GET";
        ep.source_file = "web.xml";
        analysis.endpoints.push_back(ep);
        Endpoint post = ep;
        post.http_method = "POST";
        analysis.endpoints.push_back(post);
    }
    std::regex role_re(R"(<role-name>\s*([^<]+)\s*</role-name>)");
    for (std::sregex_iterator it(xml.begin(), xml.end(), role_re), end; it != end; ++it) {
        analysis.security_roles.push_back((*it)[1].str());
    }
    std::regex cons_re(
        R"(<security-constraint>[\s\S]*?<url-pattern>\s*([^<]+)\s*</url-pattern>[\s\S]*?<role-name>\s*([^<]+)\s*</role-name>[\s\S]*?</security-constraint>)");
    for (std::sregex_iterator it(xml.begin(), xml.end(), cons_re), end; it != end; ++it) {
        analysis.security_rules.push_back((*it)[1].str() + " requires role " + (*it)[2].str());
    }
    std::smatch login;
    if (std::regex_search(xml, login, std::regex(R"(<auth-method>\s*([^<]+)\s*</auth-method>)"))) {
        analysis.login_config = login[1].str();
    }
}

}  // namespace

Analysis analyze_javaee(const std::filesystem::path& root, const Inventory& inventory) {
    Analysis analysis;
    for (const auto& file : inventory.files) {
        if (file.language != "java" && file.language != "jsp" && file.language != "javaee") continue;
        std::string text = slurp(root, file.path);
        if (file.path.size() >= 7 && file.path.substr(file.path.size() - 7) == "web.xml") {
            parse_web_xml(text, analysis);
            continue;
        }
        if (file.language != "java") continue;
        JavaType type;
        type.file = file.path;
        type.package_name = package_name(text);
        type.name = class_name(text);
        type.annotations = annotations_of(text);
        type.fields = fields_of(text);
        if (type.name.empty()) continue;
        if (has_ann(type.annotations, "Entity")) {
            type.kind = "entity";
            type.table = table_of(text, type.name);
            analysis.entities.push_back(type);
        } else if (has_ann(type.annotations, "MessageDriven")) {
            type.kind = "mdb";
            analysis.mdbs.push_back(type);
        } else if (has_ann(type.annotations, "Stateless") || has_ann(type.annotations, "Stateful") ||
                   has_ann(type.annotations, "Singleton")) {
            type.kind = "service";
            analysis.services.push_back(type);
        } else if (text.find("HttpServlet") != std::string::npos || has_ann(type.annotations, "WebServlet")) {
            type.kind = "servlet";
            analysis.controllers.push_back(type);
        } else if (type.name.find("Dao") != std::string::npos || type.name.find("Repository") != std::string::npos) {
            type.kind = "repository";
            analysis.repositories.push_back(type);
        } else if (type.name.size() > 3 && type.name.substr(type.name.size() - 3) == "Dto") {
            type.kind = "dto";
            analysis.dtos.push_back(type);
        }
    }
    // Attach servlet endpoints discovered in web.xml to controllers when possible.
    for (auto& ep : analysis.endpoints) {
        for (auto& c : analysis.controllers) {
            if (!ep.handler.empty() && ep.handler.find(c.name) != std::string::npos) {
                ep.source_file = c.file;
                c.endpoints.push_back(ep);
            }
        }
    }
    if (analysis.endpoints.empty()) {
        analysis.notes.push_back("No servlet mappings found in web.xml.");
    }
    return analysis;
}

std::string dependency_graph_mmd(const Analysis& analysis) {
    std::ostringstream out;
    out << "graph TD\n";
    for (const auto& c : analysis.controllers) {
        out << "  " << c.name << "[Servlet " << c.name << "]\n";
        for (const auto& s : analysis.services) out << "  " << c.name << " --> " << s.name << "\n";
    }
    for (const auto& s : analysis.services) {
        out << "  " << s.name << "[EJB " << s.name << "]\n";
        for (const auto& r : analysis.repositories) out << "  " << s.name << " --> " << r.name << "\n";
        for (const auto& e : analysis.entities) out << "  " << s.name << " --> " << e.name << "\n";
    }
    for (const auto& m : analysis.mdbs) out << "  " << m.name << "[MDB " << m.name << "]\n";
    if (analysis.controllers.empty() && analysis.services.empty()) out << "  empty[No Java EE components]\n";
    return out.str();
}

}  // namespace forge
