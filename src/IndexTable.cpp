#include "IndexTable.hpp"
#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace minigit {

IndexTable::IndexTable(const std::filesystem::path& indexPath)
    : indexPath(indexPath) {
}

std::vector<std::string> IndexTable::read() const {
    std::ifstream input(indexPath, std::ios::binary);
    if (!input.is_open()) {
        throw std::runtime_error("Cannot read index: " + indexPath.string());
    }

    std::vector<std::string> entries;
    std::string line;
    while (std::getline(input, line)) {
        // Accept Windows line endings: drop a trailing carriage return.
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        // Each nonempty line is one project-relative path.
        if (!line.empty()) {
            entries.push_back(line);
        }
    }

    // getline stops at end of file; any other failure is a read error.
    if (input.bad()) {
        throw std::runtime_error("Cannot read index: " + indexPath.string());
    }

    return entries;
}

bool IndexTable::contains(const std::vector<std::string>& entries, const std::string& path) {
    return std::find(entries.begin(), entries.end(), path) != entries.end();
}

} // namespace minigit
