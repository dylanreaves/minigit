
#include "Checkpoint.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>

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
    // Test 1: Construct a checkpoint with metadata and a complete snapshot.
    const std::map<std::string, std::string> snapshot = {
        {"notes.txt", "Hello world"},
        {"docs/guide.txt", "Project documentation"}
    };

    minigit::Checkpoint first("1", "Initial checkpoint", "", "2026-12-05T12:00:00", snapshot);

    if (!check(
        first.getId() == "1" &&
        first.getMessage() == "Initial checkpoint" &&
        first.getParentId().empty() &&
        first.getTimestamp() == "2026-12-05T12:00:00",
        "constructor stores checkpoint metadata"
    )) return 1;

    // Test 2: Verify the complete snapshot was preserved.
    if (!check(first.getSnapshot() == snapshot, 
        "constructor preserves the provided snapshot"
    )) return 1;

    // Test 3: The first checkpoint should not have a parent.
    if (!check(!first.hasParent(), 
        "first checkpoint has no parent"
    )) return 1;

    // Test 4: Later checkpoints should have a parent.
    minigit::Checkpoint second("2", "Updated files", "1", "2026-12-05T13:00:00", snapshot);

    if (!check(second.hasParent() && second.getParentId() == "1", 
        "later checkpoint references its parent"
    )) return 1;

    // Test 5: contains() finds existing and nested paths.
    if (!check(first.contains("notes.txt") && first.contains("docs/guide.txt"),
        "contains finds existing and nested paths"
    )) return 1;

    // Test 6: contains() rejects missing paths.
    if (!check(!first.contains("missing.txt") && !first.contains("guide.txt"),
        "contains rejects missing paths"
    )) return 1;

    // Test 7: getContent() returns the correct file contents.
    if (!check(
        first.getContent("notes.txt") == "Hello world" &&
        first.getContent("docs/guide.txt") == "Project documentation",
        "getContent returns recorded file contents"
    )) return 1;

    // Test 8: Missing snapshot entries should throw an exception.
    bool missingThrew = false;
    try {
        (void)first.getContent("missing.txt");
    } catch (const std::out_of_range&) {
        missingThrew = true;
    }

    if (!check(missingThrew,
        "getContent reports an error for missing files"
    )) return 1;

    // Test 9: Empty snapshots should be supported.
    minigit::Checkpoint empty("3", "Empty snapshot", "2", "2026-12-05T14:00:00", {});

    if (!check(empty.getSnapshot().empty() && !empty.contains("notes.txt"),
        "empty snapshots are handled correctly"
    )) return 1;

    // Test 10: Preserve binary contents, including null bytes.
    const std::string binaryData("\x00\x01\xFF", 3);
    minigit::Checkpoint binary("4", "Binary checkpoint", "3", "2026-12-05T15:00:00",
        {{"binary.dat", binaryData}}
    );

    if (!check(
        binary.getContent("binary.dat") == binaryData &&
        binary.getContent("binary.dat").size() == 3,
        "binary contents are preserved exactly"
    )) return 1;

    // Test 11: Lookup operations should not modify the snapshot.
    if (!check(first.getSnapshot() == snapshot,
        "lookup operations do not modify checkpoint data"
    )) return 1;

    // Test 12: Constructing a Checkpoint should not create files.
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path testPath = fs::temp_directory_path() /
        ("minigit-checkpoint-" + std::to_string(stamp));

    const bool absentBefore = !fs::exists(testPath);

    minigit::Checkpoint noFilesystemChanges("5", "No filesystem changes", "", "",
        {{testPath.string(), "contents"}}
    );

    if (!check(
        absentBefore && !fs::exists(testPath) &&
        noFilesystemChanges.contains(testPath.string()),
        "checkpoint construction does not create files"
    )) return 1;

    return 0;
}
