#include "MiniGitRepository.hpp"
#include <filesystem>
#include <stdexcept>

namespace minigit {
    namespace fs = std::filesystem;

MiniGitRepository::MiniGitRepository(RepositoryPaths& paths,FileSystem& fileSystem, IndexTable& indexTable)
    : paths(paths), fileSystem(fileSystem), indexTable(indexTable) {
}

void MiniGitRepository::init() {
    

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
void MiniGitRepository::addFile(const std::string& filePath) {
    std::string relativePath = paths.safeRelativeFile(filePath);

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
}


void MiniGitRepository::addFile(const std::string& argument) {
    namespace fs = std::filesystem;

    // 1. Verify that the repository has been initialized.
    if (!fs::is_directory(paths.minigitDirectory()) ||
        !fs::is_directory(paths.stageDirectory()) ||
        !fs::is_directory(paths.commitsDirectory()) ||
        !fs::is_regular_file(paths.headFile()) ||
        !fs::is_regular_file(paths.indexFile())) {
        throw std::runtime_error("Cannot add file: repository is not initialized");
    }

    // 2. Validate and normalize the user-provided path.
    const std::string relativePath = paths.safeRelativeFile(argument);
    const fs::path relative(relativePath);

    // Users must not stage MiniGit's own metadata.
    if (*relative.begin() == ".minigit") {
        throw std::invalid_argument("Cannot stage files inside .minigit");
    }

    // 3. Locate and validate the source file.
    const fs::path source = paths.projectRoot() / relative;
    if (!fs::is_regular_file(source)) {
        throw std::runtime_error("Cannot add file: not a regular file: " + source.string());
    }

    // Resolve symlinks to prevent reaching outside the
    // project or indirectly accessing .minigit.
    const fs::path resolvedRoot = fs::canonical(paths.projectRoot());
    const fs::path resolvedSource = fs::canonical(source);
    const fs::path resolvedRelative = resolvedSource.lexically_relative(resolvedRoot);

    if (resolvedRelative.empty() ||
        resolvedRelative.is_absolute() ||
        *resolvedRelative.begin() == ".." ||
        *resolvedRelative.begin() == ".minigit") {
        throw std::invalid_argument("Cannot add file outside the working tree");
    }

    // 4. Read the existing index before changing Stage/.
    std::vector<std::string> entries = indexTable.read();
    const fs::path destination = paths.stageFile(relativePath);

    // Preserve nested directories such as docs/guide.txt.
    fileSystem.createDirectories(destination.parent_path());

    // FileSystem::copy() does not overwrite.
    // Remove the previous staged copy when re-adding.
    if (fileSystem.exists(destination)) {
        fileSystem.remove(destination);
    }

    // Copy the source file into Stage/.
    fileSystem.copy(source, destination);

    // 5. Only add new entries after successful staging.
    if (!IndexTable::contains(entries, relativePath)) {
        entries.push_back(relativePath);
        indexTable.write(entries);
    }
}


} // namespace minigit