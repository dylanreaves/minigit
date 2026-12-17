
#include "CommitStore.hpp"

#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <cctype>
#include <filesystem>

namespace minigit {

namespace {
void validateCommitId(const std::string& id) {
    if (id.empty() || id.front() == '0') {
        throw std::invalid_argument("Invalid checkpoint ID");
    }
    for (unsigned char character : id) {
        if (character < '0' || character > '9') {
            throw std::invalid_argument("Invalid checkpoint ID");
        }
    }
}
} // namespace

CommitStore::CommitStore(const std::filesystem::path& commitsPath)
    : commitsPath(commitsPath) {
}

bool CommitStore::exists(const std::string& id) const {
    validateCommitId(id);
    return std::filesystem::is_regular_file(commitsPath / (id + ".commit"));
}

void CommitStore::save(const Checkpoint& checkpoint) const {

    validateCommitId(checkpoint.id);

    std::filesystem::create_directories(commitsPath);

    const auto filePath = commitsPath / (checkpoint.id + ".commit");

    if (exists(checkpoint.id)) {
        throw std::runtime_error("Checkpoint already exists");
    }

    std::ofstream output(filePath);
    if (!output) {
        throw std::runtime_error("Could not save checkpoint");
    }

    output << std::quoted(checkpoint.id) << '\n';
    output << std::quoted(checkpoint.parentId) << '\n';
    output << std::quoted(checkpoint.message) << '\n';
    output << std::quoted(checkpoint.time) << '\n';

    output << checkpoint.index.size() << '\n';

    for (const auto& entry : checkpoint.index) {
        output << std::quoted(entry) << '\n';
    }

    output << checkpoint.files.size() << '\n';

    for (const auto& [path, content] : checkpoint.files) {
        output << std::quoted(path) << '\n';
        output << std::quoted(content) << '\n';
    }

    if (!output) {
        output.close();
        std::filesystem::remove(filePath);
        throw std::runtime_error("Failed while saving checkpoint");
    }
}

Checkpoint CommitStore::load(const std::string& id) const {
    validateCommitId(id);

    if (!exists(id)) {
        throw std::runtime_error("Checkpoint not found: " + id);
    }

    std::ifstream input(commitsPath / (id + ".commit"));

    Checkpoint checkpoint;
    std::size_t indexCount;
    std::size_t fileCount;

    if (!(input >> std::quoted(checkpoint.id)
                >> std::quoted(checkpoint.parentId)
                >> std::quoted(checkpoint.message)
                >> std::quoted(checkpoint.time)
                >> indexCount)) {

        throw std::runtime_error("Invalid checkpoint file");
    }

    if (checkpoint.id != id) {
        throw std::runtime_error("Checkpoint ID does not match requested ID");
    }

    for (std::size_t i = 0; i < indexCount; ++i) {
        std::string entry;

        if (!(input >> std::quoted(entry))) {
            throw std::runtime_error("Invalid checkpoint index");
        }

        checkpoint.index.push_back(entry);
    }

    if (!(input >> fileCount)) {
        throw std::runtime_error("Invalid checkpoint file count");
    }

    for (std::size_t i = 0; i < fileCount; ++i) {
        std::string path;
        std::string content;

        if (!(input >> std::quoted(path) >> std::quoted(content))) {
            throw std::runtime_error("Invalid checkpoint file contents");
        }

        checkpoint.files[path] = content;
    }

    return checkpoint;
}

}
