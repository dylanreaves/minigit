#include "MiniGitRepository.hpp"
#include <filesystem>
#include <stdexcept>

namespace minigit {
    namespace fs = std::filesystem;

MiniGitRepository::MiniGitRepository(
    RepositoryPaths& paths,
    FileSystem& fileSystem,
    IndexTable& indexTable
)
        : paths(paths), fileSystem(fileSystem), indexTable(indexTable) {
    }

void MiniGitRepository::init() {
        // The project root must be an existing directory.
    if (!fs::is_directory(paths.projectRoot())) {
        throw std::runtime_error(
            "Cannot initialize: project root is not a directory: " +
            paths.projectRoot().string()
        );
    }

    // An existing .minigit directory means the repository is already initialized.
    // A .minigit that is not a directory (for example a file) is an error.
    const fs::path metadata = paths.minigitDirectory();
    if (fileSystem.exists(metadata)) {
        if (fs::is_directory(metadata)) {
            if (!fileSystem.exists(paths.headFile())) {
                fileSystem.writeText(paths.headFile(), "0");
            }

            if (!fileSystem.exists(paths.indexFile())) {
                fileSystem.writeText(paths.indexFile(), "");
            }

            return;
        }
        throw std::runtime_error("Cannot initialize: " + metadata.string() +
         " exists but is not a directory");
    }

    // Create .minigit/Stage and .minigit/commits (this also creates .minigit).
    fileSystem.createDirectories(paths.stageDirectory());
    fileSystem.createDirectories(paths.commitsDirectory());

    // HEAD starts at commit 0; the index starts empty.
    fileSystem.writeText(paths.headFile(), "0");
    fileSystem.writeText(paths.indexFile(), "");
}
void MiniGitRepository::addFile(const std::string& filePath) {
    if (!fileSystem.exists(paths.minigitDirectory())) {
        throw std::runtime_error("Not a MiniGit repository. Run minigit init first.");
    }
    std::string relativePath = paths.safeRelativeFile(filePath);
    std::filesystem::path relative(relativePath);

    if (!relative.empty() && *relative.begin() == ".minigit") {
        throw std::runtime_error("Cannot add repository metadata");
    }

    std::filesystem::path source = paths.projectRoot() / relativePath;
    std::filesystem::path destination = paths.stageDirectory() / relativePath;

    if (!fileSystem.exists(source)) {
        throw std::runtime_error("File does not exist: " + relativePath);
    }

    fileSystem.createDirectories(destination.parent_path());
    
    if (fileSystem.exists(destination)) {
        fileSystem.remove(destination);
    }
    fileSystem.copy(source, destination);
    std::vector<std::string> entries = indexTable.read();

    if (!IndexTable::contains(entries, relativePath)) {
        entries.push_back(relativePath);
    }

    indexTable.write(entries);
} 




} // namespace minigit