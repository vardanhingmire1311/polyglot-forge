#include "forge/scan.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>

int main() {
    auto root = std::filesystem::temp_directory_path() / "forge-bench-tree";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    for (int i = 0; i < 2000; ++i) {
        std::ofstream out(root / ("File" + std::to_string(i) + ".java"));
        out << "public class File" << i << " {\n  public int value() { return " << i << "; }\n}\n";
    }
    auto start = std::chrono::steady_clock::now();
    auto inv = forge::scan_tree(root, true);
    auto end = std::chrono::steady_clock::now();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
    std::cout << "files=" << inv.file_count << " loc=" << inv.loc_total << " ms=" << ms << "\n";
    return inv.file_count == 2000 ? 0 : 1;
}
