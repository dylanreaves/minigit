#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace minigit {

// Manages the persistent list of project-relative paths staged for the next
// checkpoint. The index file stores one path per line.
class IndexTable {
    private:
        std::filesystem::path indexPath;
    public:
        explicit IndexTable(const std::filesystem::path& indexPath);
        std::vector<std::string> read() const;
        static bool contains(const std::vector<std::string>& entries, const std::string& path);
        void write(const std::vector<std::string>& entries) const;   // ADD-2
        void clear() const;                                           // later milestone
};

} // namespace minigit
