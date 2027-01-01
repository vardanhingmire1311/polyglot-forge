#include "forge/fsutil.hpp"

#include <chrono>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace forge {

static const char* kSkip[] = {
    ".git", ".svn", ".hg", ".venv", "venv", "node_modules", "target", "build",
    "dist", "__pycache__", ".idea", ".gradle", "migrated", ".forge", "out"};

static bool skip_dir(const std::string& name) {
    if (!name.empty() && name[0] == '.') return true;
    for (auto* s : kSkip) {
        if (name == s) return true;
    }
    return false;
}

std::vector<fs::path> walk_files(const fs::path& root) {
    std::vector<fs::path> out;
    std::error_code ec;
    if (!fs::exists(root, ec)) return out;
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec);
    fs::recursive_directory_iterator end;
    for (; it != end; it.increment(ec)) {
        if (ec) continue;
        const auto& p = it->path();
        if (it->is_directory(ec)) {
            if (skip_dir(p.filename().string())) {
                it.disable_recursion_pending();
            }
            continue;
        }
        if (it->is_regular_file(ec)) out.push_back(p);
    }
    return out;
}

std::string read_text(const fs::path& path, std::size_t limit) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::string data;
    if (limit > 0) {
        data.resize(limit);
        in.read(data.data(), static_cast<std::streamsize>(limit));
        data.resize(static_cast<std::size_t>(in.gcount()));
    } else {
        std::ostringstream ss;
        ss << in.rdbuf();
        data = ss.str();
    }
    return data;
}

void write_text(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("cannot write " + path.string());
    out << text;
}

int count_loc(const std::string& text) {
    int loc = 0;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        auto start = line.find_first_not_of(" \t\r");
        if (start == std::string::npos) continue;
        auto t = line.substr(start);
        if (t.rfind("//", 0) == 0 || t.rfind("#", 0) == 0 || t.rfind("--", 0) == 0 ||
            t.rfind("/*", 0) == 0 || t.rfind("*", 0) == 0 || t.rfind("<!--", 0) == 0) {
            continue;
        }
        ++loc;
    }
    return loc;
}

std::string project_name(const fs::path& path) {
    auto n = fs::absolute(path).filename().string();
    return n.empty() ? "project" : n;
}

fs::path default_output(const std::string& name, const std::string& stack) {
    return fs::current_path() / "migrated" / (name + "-" + stack);
}

void ensure_output_outside_source(const fs::path& source, const fs::path& output) {
    auto src = fs::weakly_canonical(source);
    auto out = fs::weakly_canonical(output);
    auto src_s = src.string();
    auto out_s = out.string();
    if (out == src) {
        throw std::runtime_error("refusing to write output onto the source directory");
    }
    if (out_s.size() > src_s.size() && out_s.compare(0, src_s.size(), src_s) == 0 &&
        (out_s[src_s.size()] == '/' || out_s[src_s.size()] == '\\')) {
        throw std::runtime_error("refusing to write output inside the source tree: " + out_s);
    }
}

std::string now_iso() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm);
    return buf;
}

std::string to_lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

bool ends_with(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::string rel_utf8(const fs::path& root, const fs::path& path) {
    std::error_code ec;
    auto rel = fs::relative(path, root, ec);
    auto s = (ec ? path : rel).generic_string();
    return s;
}

}  // namespace forge
