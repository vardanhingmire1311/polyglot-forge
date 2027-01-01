#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace forge {

namespace fs = std::filesystem;

std::vector<fs::path> walk_files(const fs::path& root);
std::string read_text(const fs::path& path, std::size_t limit = 0);
void write_text(const fs::path& path, const std::string& text);
int count_loc(const std::string& text);
std::string project_name(const fs::path& path);
fs::path default_output(const std::string& name, const std::string& stack);
void ensure_output_outside_source(const fs::path& source, const fs::path& output);
std::string now_iso();
std::string to_lower(std::string s);
bool ends_with(const std::string& s, const std::string& suffix);
std::string rel_utf8(const fs::path& root, const fs::path& path);

}  // namespace forge
