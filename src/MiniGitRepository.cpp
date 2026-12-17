
#include "MiniGitRepository.hpp"
#include "CommitStore.hpp"

#include <filesystem>
#include <stdexcept>
#include <algorithm>
#include <cctype>
#include <vector>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;

namespace minigit {

MiniGitRepository::MiniGitRepository(
    RepositoryPaths& paths,
    FileSystem& fileSystem,
    IndexTable& indexTable
)
    : paths(paths),
      fileSystem(fileSystem),
      indexTable(indexTable) {
}

void MiniGitRepository::init() {

    if (!fs::is_directory(paths.projectRoot())) {
        throw std::runtime_error(
            "Cannot initialize: project root is not a directory: " +
            paths.projectRoot().string()
        );
    }

    const fs::path metadata = paths.minigitDirectory();

    if (fileSystem.exists(metadata)) {
        if (fs::is_directory(metadata)) {
            return;
        }

        throw std::runtime_error(
            "Cannot initialize: " + metadata.string() +
            " exists but is not a directory"
        );
    }

    fileSystem.createDirectories(paths.stageDirectory());
    fileSystem.createDirectories(paths.commitsDirectory());

    fileSystem.writeText(paths.headFile(), "0");
    fileSystem.writeText(paths.indexFile(), "");
}

void MiniGitRepository::addFile(const std::string& argument) {

    if (!fs::is_directory(paths.minigitDirectory()) ||
        !fs::is_directory(paths.stageDirectory()) ||
        !fs::is_directory(paths.commitsDirectory()) ||
        !fs::is_regular_file(paths.headFile()) ||
        !fs::is_regular_file(paths.indexFile())) {

        throw std::runtime_error(
            "Cannot add file: repository is not initialized"
        );
    }

    const std::string relativePath =
        paths.safeRelativeFile(argument);

    const fs::path relative(relativePath);

    if (*relative.begin() == ".minigit") {
        throw std::invalid_argument(
            "Cannot stage files inside .minigit"
        );
    }

    const fs::path source = paths.projectRoot() / relative;

    if (!fs::is_regular_file(source)) {
        throw std::runtime_error(
            "Cannot add file: not a regular file: " +
            source.string()
        );
    }

    const fs::path resolvedRoot =
        fs::canonical(paths.projectRoot());

    const fs::path resolvedSource =
        fs::canonical(source);

    const fs::path resolvedRelative =
        resolvedSource.lexically_relative(resolvedRoot);

    if (resolvedRelative.empty() ||
        resolvedRelative.is_absolute() ||
        *resolvedRelative.begin() == ".." ||
        *resolvedRelative.begin() == ".minigit") {

        throw std::invalid_argument(
            "Cannot add file outside the working tree"
        );
    }

    std::vector<std::string> entries = indexTable.read();

    const fs::path destination =
        paths.stageFile(relativePath);

    fileSystem.createDirectories(destination.parent_path());

    if (fileSystem.exists(destination)) {
        fileSystem.remove(destination);
    }

    fileSystem.copy(source, destination);

    if (!IndexTable::contains(entries, relativePath)) {
        entries.push_back(relativePath);
        indexTable.write(entries);
    }
}

void MiniGitRepository::commit(const std::string& message) {

    // Verify that the repository is initialized.
    if (!fs::is_directory(paths.minigitDirectory()) ||
        !fs::is_directory(paths.stageDirectory()) ||
        !fs::is_directory(paths.commitsDirectory()) ||
        !fs::is_regular_file(paths.headFile()) ||
        !fs::is_regular_file(paths.indexFile())) {

        throw std::runtime_error(
            "Repository is not initialized"
        );
    }

    // Validate the commit message.
    if (message.empty() ||
        std::all_of(
            message.begin(),
            message.end(),
            [](unsigned char c) {
                return std::isspace(c);
            })) {

        throw std::invalid_argument(
            "Commit message cannot be empty"
        );
    }

    // Read staged files.
    const std::vector<std::string> entries =
        indexTable.read();

    if (entries.empty()) {
        throw std::runtime_error("Nothing to commit");
    }

    // Read the current HEAD.
    const std::string headText =
        fileSystem.readBytes(paths.headFile());

    std::size_t previousId;

    try {
        previousId = std::stoull(headText);
    } catch (...) {
        throw std::runtime_error("Invalid HEAD");
    }

    const std::string newId =
        std::to_string(previousId + 1);

    CommitStore store(paths.commitsDirectory());

    Checkpoint checkpoint;

    checkpoint.id = newId;
    checkpoint.parentId =
        (previousId == 0)
        ? ""
        : std::to_string(previousId);

    checkpoint.message = message;
    checkpoint.index = entries;

    // Record commit time.
    const std::time_t now = std::time(nullptr);

    std::ostringstream timeStream;

    timeStream << std::put_time(
        std::localtime(&now),
        "%Y-%m-%d %H:%M:%S"
    );

    checkpoint.time = timeStream.str();

    // Preserve files from the previous commit.
    if (previousId != 0) {
        Checkpoint previous =
            store.load(std::to_string(previousId));

        checkpoint.files = previous.files;
    }

    // Add newly staged file contents.
    for (const std::string& entry : entries) {

        const std::string safePath =
            paths.safeRelativeFile(entry);

        fs::path relative(safePath);

        if (relative.begin() != relative.end() &&
            *relative.begin() == ".minigit") {

            throw std::invalid_argument(
                "Cannot commit metadata files"
            );
        }

        const fs::path stagedFile =
            paths.stageFile(safePath);

        if (!fileSystem.exists(stagedFile)) {
            throw std::runtime_error(
                "Missing staged file: " + safePath
            );
        }

        checkpoint.files[safePath] =
            fileSystem.readBytes(stagedFile);
    }

    // Save the commit before updating HEAD.
    store.save(checkpoint);

    fileSystem.writeText(paths.headFile(), newId);

    // Clear the index after a successful commit.
    indexTable.clear();

    // Remove successfully committed staged copies.
    for (const std::string& entry : entries) {
        std::error_code error;
        fs::remove(paths.stageFile(entry), error);
    }
}

void MiniGitRepository::log(std::ostream& out) {

    if (!fs::is_directory(paths.minigitDirectory()) ||
        !fs::is_directory(paths.commitsDirectory()) ||
        !fs::is_regular_file(paths.headFile())) {

        throw std::runtime_error("Repository is not initialized");
    }

    const std::string headText =
        fileSystem.readBytes(paths.headFile());

    std::size_t currentId;

    try {
        currentId = std::stoull(headText);
    } catch (...) {
        throw std::runtime_error("Invalid HEAD");
    }

    if (currentId == 0) {
        out << "No commits yet.\n";
        return;
    }

    CommitStore store(paths.commitsDirectory());

    while (currentId != 0) {

        Checkpoint checkpoint =
            store.load(std::to_string(currentId));

        out << "Commit: " << checkpoint.id << '\n';
        out << "Date: " << checkpoint.time << '\n';
        out << "Message: " << checkpoint.message << '\n';
        out << "-------------------------\n";

        if (checkpoint.parentId.empty()) {
            break;
        }

        try {
            currentId = std::stoull(checkpoint.parentId);
        } catch (...) {
            throw std::runtime_error("Invalid parent commit ID");
        }
    }
}


} // namespace minigit
