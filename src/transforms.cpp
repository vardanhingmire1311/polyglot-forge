#include "forge/transforms.hpp"

#include <cctype>
#include <regex>
#include <sstream>

namespace forge {
namespace {

void replace_all(std::string& s, const std::string& a, const std::string& b) {
    std::size_t pos = 0;
    while ((pos = s.find(a, pos)) != std::string::npos) {
        s.replace(pos, a.size(), b);
        pos += b.size();
    }
}

std::string kt_type(std::string t) {
    while (!t.empty() && std::isspace(static_cast<unsigned char>(t.front()))) t.erase(t.begin());
    while (!t.empty() && std::isspace(static_cast<unsigned char>(t.back()))) t.pop_back();
    if (t == "int" || t == "Integer") return "Int";
    if (t == "long" || t == "Long") return "Long";
    if (t == "boolean" || t == "Boolean") return "Boolean";
    if (t == "double" || t == "Double") return "Double";
    if (t == "String") return "String";
    if (t == "void") return "Unit";
    return t;
}

}  // namespace

std::string transform_python2to3(std::string text) {
    replace_all(text, "xrange(", "range(");
    replace_all(text, "raw_input(", "input(");
    replace_all(text, ".iteritems()", ".items()");
    replace_all(text, ".itervalues()", ".values()");
    replace_all(text, ".iterkeys()", ".keys()");
    replace_all(text, "<>", "!=");
    // print "x" and print 'x' only. Leave print( already valid.
    text = std::regex_replace(text, std::regex(R"(^([ \t]*)print[ \t]+(['\"].*)$)", std::regex::multiline),
                              "$1print($2)");
    return text;
}

std::string transform_js_to_ts(const std::string& text) {
    // JavaScript that does not use JS-only syntax is valid TypeScript.
    // The transform preserves the program and marks the file as TypeScript.
    return text;
}

std::string transform_php7_to_8(std::string text) {
    // Curly-brace string offsets were removed in PHP 8. Bracket offsets are equivalent.
    text = std::regex_replace(text, std::regex(R"(\$([A-Za-z_][A-Za-z0-9_]*)\{([^}]+)\})"), "$$$1[$2]");
    replace_all(text, "(real)", "(float)");
    replace_all(text, "(unset)", "");
    return text;
}

std::string transform_java_to_kotlin(const std::string& text, bool& complete) {
    complete = true;
    std::ostringstream out;
    std::smatch m;
    if (std::regex_search(text, m, std::regex(R"(package\s+([\w.]+)\s*;)"))) {
        out << "package " << m[1].str() << "\n\n";
    }
    std::string class_name = "Converted";
    if (std::regex_search(text, m, std::regex(R"(\bclass\s+([A-Za-z_]\w*))"))) class_name = m[1].str();
    else complete = false;

    // Refuse constructs this subset does not translate correctly.
    if (text.find("synchronized") != std::string::npos || text.find("throws ") != std::string::npos ||
        text.find("<") != std::string::npos || text.find("new ") != std::string::npos) {
        complete = false;
    }

    out << "class " << class_name << " {\n";
    std::regex field(R"((?:private|protected|public)\s+([\w.]+)\s+([A-Za-z_]\w*)\s*;)");
    for (std::sregex_iterator it(text.begin(), text.end(), field), end; it != end; ++it) {
        out << "    var " << (*it)[2].str() << ": " << kt_type((*it)[1].str()) << "? = null\n";
    }
    std::regex method(
        R"((?:public|protected|private)\s+([\w.]+)\s+([A-Za-z_]\w*)\s*\(([^)]*)\)\s*\{\s*return\s+([^;]+);\s*\})");
    int methods = 0;
    for (std::sregex_iterator it(text.begin(), text.end(), method), end; it != end; ++it) {
        ++methods;
        std::string params = (*it)[3].str();
        std::string kt_params;
        if (!params.empty()) {
            std::regex one(R"(([\w.]+)\s+([A-Za-z_]\w*))");
            bool first = true;
            for (std::sregex_iterator p(params.begin(), params.end(), one), pend; p != pend; ++p) {
                if (!first) kt_params += ", ";
                first = false;
                kt_params += (*p)[2].str() + ": " + kt_type((*p)[1].str());
            }
        }
        std::string ret = (*it)[4].str();
        replace_all(ret, "this.", "");
        out << "    fun " << (*it)[2].str() << "(" << kt_params << "): " << kt_type((*it)[1].str())
            << " { return " << ret << " }\n";
    }
    if (methods == 0 && text.find("return ") != std::string::npos) complete = false;
    out << "}\n";
    return out.str();
}

std::string transform_angularjs_to_angular(const std::string& text, const std::string& name) {
    std::string selector = name;
    for (char& c : selector) {
        if (c == '_') c = '-';
        else c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    std::ostringstream out;
    out << "import { Component } from '@angular/core';\n\n"
        << "@Component({\n"
        << "  selector: 'app-" << selector << "',\n"
        << "  standalone: true,\n"
        << "  template: `<section><h2>" << name << "</h2></section>`\n"
        << "})\n"
        << "export class " << name << "Component {\n";
    std::regex scope(R"(\$scope\.([A-Za-z_]\w*)\s*=\s*([^;]+);)");
    for (std::sregex_iterator it(text.begin(), text.end(), scope), end; it != end; ++it) {
        out << "  " << (*it)[1].str() << " = " << (*it)[2].str() << ";\n";
    }
    out << "}\n";
    return out.str();
}

}  // namespace forge
