#include "MiniGitRepository.hpp"
#include <filesystem>
#include <stdexcept>

namespace minigit {

MiniGitRepository::MiniGitRepository(RepositoryPaths& paths,FileSystem& fileSystem)
    : paths(paths), fileSystem(fileSystem) {
}

void MiniGitRepository::init() {
    namespace fs = std::filesystem;

    // The project root must be an existing directory.
    if (!fs::is_directory(paths.projectRoot())) {
        throw std::runtime_error("Cannot initialize: project root is not a directory: " +
                                 paths.projectRoot().string());
    }

    // An existing .minigit directory means the repository is already initialized.
    // A .minigit that is not a directory (for example a file) is an error.
    const fs::path metadata = paths.minigitDirectory();
    if (fileSystem.exists(metadata)) {
        if (fs::is_directory(metadata)) {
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

} // namespace minigit