#include "MiniGitRepository.hpp"
#include "IndexTable.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <system_error>

namespace fs = std::filesystem;

bool check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        return false;
    }

    std::cout << "PASS: " << message << '\n';
    return true;
}

int main() {
    // Create a temporary project directory.
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tempRoot = fs::temp_directory_path() / ("minigit-repository-" + std::to_string(stamp));

    // Remove the temporary directory after testing.
    struct Cleanup {
        fs::path path;

        ~Cleanup() {
            std::error_code ec;
            fs::remove_all(path, ec);
        }
    } cleanup{tempRoot};

    fs::create_directories(tempRoot);

    // Create the supporting objects.
    minigit::RepositoryPaths paths(tempRoot);
    minigit::FileSystem fileSystem;
    minigit::IndexTable indexTable(paths.indexFile());

    // Test 1: Repository is not initialized before construction.
    if (!check(!fileSystem.exists(tempRoot / ".minigit"), "repository initially has no metadata directory")) {
        return 1;
    }

    // Test 2: Construct MiniGitRepository.
    minigit::MiniGitRepository repository(paths, fileSystem, indexTable);
    (void)repository;

    if (!check(true, "MiniGitRepository constructs successfully")) {
        return 1;
    }

    // Test 3: Construction does not initialize the repository.
    if (!check(!fileSystem.exists(tempRoot / ".minigit"), "constructor does not create .minigit")) {
        return 1;
    }

    // Test 4: The original project root remains unchanged.
    if (!check(paths.projectRoot() == tempRoot, "constructor does not modify RepositoryPaths")) {
        return 1;
    }

    // ---- init() tests ----

    // Ordinary project file that init() must not touch.
    const fs::path notes = tempRoot / "notes.txt";
    fileSystem.writeText(notes, "original notes");

    // Test 5: init() succeeds on a fresh project.
    bool initSucceeded = true;
    try {
        repository.init();
    } catch (const std::exception&) {
        initSucceeded = false;
    }
    if (!check(initSucceeded, "init succeeds on a new repository")) {
        return 1;
    }

    // Test 6: Required directories exist.
    if (!check(fs::is_directory(paths.minigitDirectory()) &&
               fs::is_directory(paths.stageDirectory()) &&
               fs::is_directory(paths.commitsDirectory()),
               "init creates .minigit, Stage, and commits directories")) {
        return 1;
    }

    // Test 7: HEAD contains exactly 0.
    if (!check(fs::is_regular_file(paths.headFile()) &&
               fileSystem.readBytes(paths.headFile()) == "0",
               "HEAD contains exactly 0")) {
        return 1;
    }

    // Test 8: index is an empty file.
    if (!check(fs::is_regular_file(paths.indexFile()) &&
               fileSystem.readBytes(paths.indexFile()).empty(),
               "index is an empty file")) {
        return 1;
    }

    // Test 9: Ordinary project files are unchanged.
    if (!check(fileSystem.readBytes(notes) == "original notes",
               "init does not modify ordinary project files")) {
        return 1;
    }

    // Test 10: A second init leaves existing metadata unchanged.
    fileSystem.writeText(paths.headFile(), "3");
    fileSystem.writeText(paths.indexFile(), "notes.txt\n");
    bool secondInitSucceeded = true;
    try {
        repository.init();
    } catch (const std::exception&) {
        secondInitSucceeded = false;
    }
    if (!check(secondInitSucceeded &&
               fileSystem.readBytes(paths.headFile()) == "3" &&
               fileSystem.readBytes(paths.indexFile()) == "notes.txt\n",
               "second init leaves existing metadata unchanged")) {
        return 1;
    }

    // Test 11: A nonexistent project root reports an error.
    minigit::RepositoryPaths missingPaths(tempRoot / "does-not-exist");
    minigit::MiniGitRepository missingRepository(missingPaths, fileSystem, indexTable);
    bool missingRootThrew = false;
    try {
        missingRepository.init();
    } catch (const std::runtime_error&) {
        missingRootThrew = true;
    }
    if (!check(missingRootThrew && !fs::exists(tempRoot / "does-not-exist"),
               "nonexistent project root reports an error")) {
        return 1;
    }

    // Test 12: A file named .minigit is an error, not an initialized repository.
    const fs::path fileProject = tempRoot / "file-project";
    fileSystem.createDirectories(fileProject);
    fileSystem.writeText(fileProject / ".minigit", "not a directory");
    minigit::RepositoryPaths filePaths(fileProject);
    minigit::MiniGitRepository fileRepository(filePaths, fileSystem, indexTable);
    bool fileMinigitThrew = false;
    try {
        fileRepository.init();
    } catch (const std::runtime_error&) {
        fileMinigitThrew = true;
    }
    if (!check(fileMinigitThrew &&
               fs::is_regular_file(fileProject / ".minigit") &&
               fileSystem.readBytes(fileProject / ".minigit") == "not a directory",
               "a file named .minigit is reported as an error")) {
        return 1;
    }

    // Test 13: Test uninitialized repositories and ordinary files
    const fs::path addRoot = tempRoot / "add-project";
    fileSystem.createDirectories(addRoot);

    minigit::RepositoryPaths addPaths(addRoot);
    minigit::IndexTable addIndex(addPaths.indexFile());

    minigit::MiniGitRepository addRepo(addPaths, fileSystem, addIndex);

    // Helper: returns true when staging is rejected.
    const auto rejectsAdd = [&](const std::string& filename) {
        try {
            addRepo.addFile(filename);
        } catch (const std::exception&) {
            return true;
        }
        return false;
    };

    // Adding files requires repository initialization.
    fileSystem.writeText(addRoot / "notes.txt", "hello");

    if (!check(rejectsAdd("notes.txt") && !fs::exists(addPaths.minigitDirectory()),
        "add rejects uninitialized repositories"
    )) return 1;

    addRepo.init();

    // Stage an ordinary text file.
    addRepo.addFile("notes.txt");

    if (!check(fileSystem.readBytes(addPaths.stageFile("notes.txt")) == "hello" &&
        addIndex.read() == std::vector<std::string>{"notes.txt"} &&
        fileSystem.readBytes(addRoot / "notes.txt") == "hello",
        "add stages an ordinary file correctly"
    )) return 1;

    // Test 14: Test nested paths and binary files

    // Nested file staging.
    fileSystem.createDirectories(addRoot / "docs");
    fileSystem.writeText(addRoot / "docs" / "guide.txt", "guide contents");

    addRepo.addFile("docs/guide.txt");

    if (!check(fileSystem.readBytes(addPaths.stageFile("docs/guide.txt")) == "guide contents" &&
        addIndex.read() ==
            (std::vector<std::string>{
                "notes.txt",
                "docs/guide.txt"
            }),
        "add preserves nested file paths"
    )) return 1;

    // Binary file staging.
    const std::string binaryData("\x00\x01\xFF", 3);

    fileSystem.writeText(addRoot / "binary.dat", binaryData);

    addRepo.addFile("binary.dat");

    if (!check(fileSystem.readBytes(addPaths.stageFile("binary.dat")) == binaryData &&
        fileSystem.readBytes(addRoot / "binary.dat") == binaryData,
        "add preserves binary file contents"
    )) return 1;

    // Test 15: Test re-staging without duplicates

    // Modify an already staged file.
    fileSystem.writeText(addRoot / "notes.txt", "updated contents");

    addRepo.addFile("notes.txt");

    const std::vector<std::string> expectedEntries = {
        "notes.txt",
        "docs/guide.txt",
        "binary.dat"
    };

    if (!check(fileSystem.readBytes(addPaths.stageFile("notes.txt")) == "updated contents" &&
        addIndex.read() == expectedEntries &&
        fileSystem.readBytes(addRoot / "notes.txt") == "updated contents",
        "re-staging refreshes copies without duplicates"
    )) return 1;

    // Test 16:

    // Keep the index state for comparison.
    const auto originalEntries = addIndex.read();

    if (!check(rejectsAdd("missing.txt") && addIndex.read() == originalEntries,
        "add rejects nonexistent files"
    )) return 1;

    if (!check(rejectsAdd("docs") && addIndex.read() == originalEntries,
        "add rejects directories"
    )) return 1;

    if (!check(rejectsAdd((addRoot / "notes.txt").string()) && addIndex.read() == originalEntries,
        "add rejects absolute paths"
    )) return 1;

    if (!check(rejectsAdd("../outside.txt") && addIndex.read() == originalEntries,
        "add rejects paths outside the project"
    )) return 1;

    if (!check(rejectsAdd(".minigit/HEAD") && addIndex.read() == originalEntries,
        "add rejects repository metadata"
    )) return 1;

    // Simulate a staging failure with a directory
    // occupying the destination file path.
    fileSystem.writeText(addRoot / "blocked.txt", "original contents");
    fileSystem.createDirectories(addPaths.stageFile("blocked.txt"));

    if (!check(rejectsAdd("blocked.txt") && addIndex.read() == originalEntries &&
        fileSystem.readBytes(addRoot / "blocked.txt") == "original contents",
        "failed staging preserves index and source"
    )) return 1;


    return 0;
}