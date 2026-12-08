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

void IndexTable::write(const std::vector<std::string>& entries) const {
    // Truncate: the supplied entries replace the previous index contents.
    // std::ofstream does not create missing parent directories.
    std::ofstream output(indexPath, std::ios::binary | std::ios::trunc);
    if (!output.is_open()) {
        throw std::runtime_error("Cannot write index: " + indexPath.string());
    }

    // One project-relative path per line, in the given order.
    // "\n" is used on every platform so read() sees the same format everywhere.
    for (const std::string& entry : entries) {
        output << entry << '\n';
    }

    output.close();
    if (!output) {
        throw std::runtime_error("Cannot finish writing index: " + indexPath.string());
    }
}

void IndexTable::clear() const {
    if (!std::filesystem::exists(indexPath)) {
        throw std::runtime_error(
            "Cannot clear missing index: " + indexPath.string()
        );
    }

    write({});
}

} // namespace minigit