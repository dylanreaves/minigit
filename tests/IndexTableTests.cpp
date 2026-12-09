#include "IndexTable.hpp"
#include "FileSystem.hpp"
#include "MiniGitRepository.hpp"
#include "RepositoryPaths.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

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
    const fs::path tempRoot = fs::temp_directory_path() / ("minigit-index-" + std::to_string(stamp));


    struct Cleanup {
        fs::path path;
        ~Cleanup() {
            std::error_code ec;
            fs::remove_all(path, ec);
        }
    } 
        cleanup{tempRoot};

    fs::create_directories(tempRoot);

    minigit::RepositoryPaths paths(tempRoot);
    minigit::FileSystem fileSystem;
    minigit::IndexTable indexTable(paths.indexFile());

    // Test 1: Construction with a path that does not exist yet creates nothing.
    const fs::path missingIndex = tempRoot / "missing-index";
    minigit::IndexTable missingTable(missingIndex);
    if (!check(!fs::exists(missingIndex), "construction does not create the index file")) return 1;

    // Test 2: Reading a missing index file reports an error.
    bool missingThrew = false;
    try {
        (void)missingTable.read();
    } catch (const std::runtime_error&) {
        missingThrew = true;
    }
    if (!check(missingThrew && !fs::exists(missingIndex),
               "read reports an error when the index file is missing")) return 1;

    // Test 3: Construct with a valid index path from an initialized repository.
    minigit::MiniGitRepository repository(paths, fileSystem, indexTable);
    repository.init();
    minigit::IndexTable index(paths.indexFile());
    if (!check(fileSystem.readBytes(paths.indexFile()).empty(),
               "construction with a valid path does not modify the index")) return 1;

    // Test 4: Reading an empty index returns an empty vector.
    if (!check(index.read().empty(), "reading an empty index returns no entries")) return 1;

    // Test 5: A single path.
    fileSystem.writeText(paths.indexFile(), "notes.txt\n");
    if (!check(index.read() == std::vector<std::string>{"notes.txt"},
               "reads an index containing a single path")) return 1;

    // Test 6: Multiple paths, in file order, with nested paths preserved.
    const std::string contents = "notes.txt\ndocs/guide.txt\nsrc/app/main.cpp\n";
    fileSystem.writeText(paths.indexFile(), contents);
    const std::vector<std::string> expected = {"notes.txt", "docs/guide.txt", "src/app/main.cpp"};
    const std::vector<std::string> entries = index.read();
    if (!check(entries == expected, "reads multiple paths in order")) return 1;
    if (!check(entries[1] == "docs/guide.txt" && entries[2] == "src/app/main.cpp",
               "nested project-relative paths are preserved")) return 1;

    // Test 7: Reading does not modify the original file.
    if (!check(fileSystem.readBytes(paths.indexFile()) == contents,
               "reading does not modify the index file")) return 1;

    // Test 8: Blank lines are skipped, Windows line endings are accepted,
    // and a final line without a newline is still read.
    fileSystem.writeText(paths.indexFile(), "notes.txt\r\n\r\ndocs/guide.txt\n\nlast.txt");
    if (!check(index.read() == std::vector<std::string>{"notes.txt", "docs/guide.txt", "last.txt"},
               "blank lines skipped, CRLF and missing final newline handled")) return 1;

    // Test 9: contains() finds an existing entry.
    if (!check(minigit::IndexTable::contains(expected, "docs/guide.txt"),
               "contains returns true for an existing entry")) return 1;

    // Test 10: contains() rejects a missing entry, partial matches, and an empty list.
    if (!check(!minigit::IndexTable::contains(expected, "guide.txt") &&
               !minigit::IndexTable::contains(expected, "docs") &&
               !minigit::IndexTable::contains({}, "notes.txt"),
               "contains returns false for a missing entry")) return 1;

    // ---- write() tests (ADD-2) ----

    // Unrelated file that write() must never touch.
    const fs::path unrelated = tempRoot / "notes.txt";
    fileSystem.writeText(unrelated, "unrelated contents");

    // Test 11: Write a single path.
    index.write({"notes.txt"});
    if (!check(fileSystem.readBytes(paths.indexFile()) == "notes.txt\n",
               "write stores a single path on its own line")) return 1;

    // Test 12: Write multiple paths, including nested ones, in order.
    const std::vector<std::string> written = {"b.txt", "docs/guide.txt", "a.txt", "src/app/main.cpp"};
    index.write(written);
    if (!check(fileSystem.readBytes(paths.indexFile()) ==
                   "b.txt\ndocs/guide.txt\na.txt\nsrc/app/main.cpp\n",
               "write stores multiple and nested paths in order, one per line")) return 1;

    // Test 13: read() returns exactly what write() saved.
    if (!check(index.read() == written, "read returns the same entries after write")) return 1;

    // Test 14: Writing replaces the previous contents.
    index.write({"only.txt"});
    if (!check(index.read() == std::vector<std::string>{"only.txt"} &&
               fileSystem.readBytes(paths.indexFile()) == "only.txt\n",
               "write overwrites the existing index")) return 1;

    // Test 15: An empty vector produces an empty index.
    index.write({});
    if (!check(fileSystem.readBytes(paths.indexFile()).empty() && index.read().empty(),
               "writing an empty vector empties the index")) return 1;

    // Test 16: A missing parent directory is an error and is not created.
    const fs::path missingParent = tempRoot / "no-such-dir";
    minigit::IndexTable orphanTable(missingParent / "index");
    bool missingParentThrew = false;
    try {
        orphanTable.write({"notes.txt"});
    } catch (const std::runtime_error&) {
        missingParentThrew = true;
    }
    if (!check(missingParentThrew && !fs::exists(missingParent),
               "write fails without creating a missing parent directory")) return 1;

    // Test 17: An invalid destination (a directory) reports an error.
    const fs::path directoryTarget = tempRoot / "index-is-a-directory";
    fs::create_directories(directoryTarget);
    minigit::IndexTable directoryTable(directoryTarget);
    bool directoryThrew = false;
    try {
        directoryTable.write({"notes.txt"});
    } catch (const std::runtime_error&) {
        directoryThrew = true;
    }
    if (!check(directoryThrew && fs::is_directory(directoryTarget),
               "write reports an error for an invalid destination")) return 1;

    // Test 18: Unrelated files are unchanged.
    if (!check(fileSystem.readBytes(unrelated) == "unrelated contents",
               "write does not modify unrelated files")) return 1;

    //---- Clear() tests (Commit-4)
    // Test 19: Clear an index containing one path.
    index.write({"notes.txt"});
    index.clear();
    if (!check(index.read().empty() &&
               fs::exists(paths.indexFile()),
               "clear removes one entry but preserves the index file")) return 1;

    // Test 20: Clear multiple paths, including nested paths.
    index.write({"notes.txt", "docs/guide.txt", "src/app/main.cpp"});
    index.clear();
    if (!check(index.read().empty() &&
               fileSystem.readBytes(paths.indexFile()).empty(),
               "clear removes multiple and nested paths")) return 1;

    // Test 21: Clear an already empty index.
    index.clear();
    if (!check(index.read().empty() &&
               fs::exists(paths.indexFile()),
               "clear supports an already empty index")) return 1;

    // Test 22: Clearing a missing index reports an error.
    const fs::path missingClearIndex = tempRoot / "missing-clear-index";
    minigit::IndexTable missingClearTable(missingClearIndex);
    bool clearMissingThrew = false;

    try {
        missingClearTable.clear();
    } catch (const std::runtime_error&) {
        clearMissingThrew = true;
    }

    if (!check(clearMissingThrew && !fs::exists(missingClearIndex),
               "clear reports an error without creating a missing index")) return 1;

    // Test 23: Clearing does not modify unrelated files.
    if (!check(fileSystem.readBytes(unrelated) == "unrelated contents",
               "clear does not modify unrelated files")) return 1;

    return 0;
}