#include "CommitStore.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
using minigit::Checkpoint;
using minigit::CommitStore;

namespace {

void require(bool condition, const std::string& explanation) {
    if (!condition) {
        throw std::runtime_error(explanation);
    }
}

struct TemporaryDirectory {
    fs::path root;

    TemporaryDirectory() {
        const fs::path base = fs::temp_directory_path();
        const auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
        for (int attempt = 0; attempt < 100; ++attempt) {
            const fs::path candidate = base /
                ("minigit-commitstore-" + std::to_string(tick) + "-" + std::to_string(attempt));
            if (fs::create_directory(candidate)) {
                root = candidate;
                return;
            }
        }
        throw std::runtime_error("Could not reserve a temporary test directory");
    }

    ~TemporaryDirectory() {
        if (!root.empty()) {
            std::error_code error;
            fs::remove_all(root, error);
        }
    }

    TemporaryDirectory(const TemporaryDirectory&) = delete;
    TemporaryDirectory& operator=(const TemporaryDirectory&) = delete;
};

void writeBytes(const fs::path& path, const std::string& contents) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    require(static_cast<bool>(output), "Could not open test file for writing: " + path.string());
    output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    output.close();
    require(static_cast<bool>(output), "Could not write test file: " + path.string());
}

std::string readBytes(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    require(static_cast<bool>(input), "Could not read test file: " + path.string());
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

template <typename Action>
void expectFailure(Action action, const std::string& explanation) {
    try {
        action();
    } catch (const std::exception&) {
        return;
    }
    throw std::runtime_error(explanation);
}

Checkpoint makeCheckpoint(const std::string& id, const std::string& parent = "") {
    Checkpoint checkpoint;
    checkpoint.id = id;
    checkpoint.parentId = parent;
    checkpoint.message = "Checkpoint " + id;
    checkpoint.time = "2026-12-17 14:30:00";
    checkpoint.index = {"notes.txt", "docs/guide.txt", "assets/binary.dat"};
    checkpoint.files = {
        {"notes.txt", "first line\nsecond line\r\n"},
        {"docs/guide.txt", "Nested content with \\\\ and \"quotes\""},
        {"assets/binary.dat", std::string("\x00\x01\x7F\xFF", 4)}
    };
    return checkpoint;
}

void testConstructorAndMissingCheckpoint() {
    TemporaryDirectory temp;
    const fs::path commits = temp.root / "commits";
    const CommitStore store(commits);
    require(!fs::exists(commits), "Constructor unexpectedly created the commits directory");
    require(!store.exists("1"), "Nonexistent checkpoint reported as present");
    expectFailure([&] { (void)store.load("1"); }, "Loading a missing checkpoint succeeded");
    require(!fs::exists(commits), "Read of missing checkpoint modified the filesystem");
}

void testSaveLoadRoundTrip() {
    TemporaryDirectory temp;
    const CommitStore store(temp.root / "commits");
    const Checkpoint original = makeCheckpoint("1");
    store.save(original);
    require(store.exists("1"), "Saved checkpoint not found");
    require(fs::is_regular_file(temp.root / "commits" / "1.commit"),
            "Expected .commit file is missing");

    const Checkpoint loaded = store.load("1");
    require(loaded.id == original.id, "Checkpoint ID changed during save/load");
    require(loaded.parentId == original.parentId, "Parent ID changed during save/load");
    require(loaded.message == original.message, "Message changed during save/load");
    require(loaded.time == original.time, "Timestamp changed during save/load");
    require(loaded.index == original.index, "Saved index changed during save/load");
    require(loaded.files == original.files,
            "Complete snapshot, nested paths, or exact binary bytes changed during save/load");
}

void testStoredCheckpointAccessors() {
    TemporaryDirectory temp;
    const CommitStore store(temp.root / "commits");
    const Checkpoint original = makeCheckpoint("1");
    store.save(original);
    const Checkpoint loaded = store.load("1");

    require(loaded.getId() == loaded.id, "getId() disagrees with stored ID");
    require(loaded.getMessage() == loaded.message, "getMessage() disagrees with stored message");
    require(loaded.getParentId() == loaded.parentId, "getParentId() disagrees with stored parent");
    require(loaded.getTimestamp() == loaded.time, "getTimestamp() disagrees with stored time");
    require(loaded.getSnapshot().size() == loaded.files.size(),
            "getSnapshot() disagrees with persisted snapshot");
    for (const auto& [path, content] : loaded.files) {
        require(loaded.contains(path), "contains() cannot find saved file " + path);
        require(loaded.getContent(path) == content,
                "getContent() disagrees with persisted file " + path);
    }
}

void testFullSnapshotsAndUnchangedEarlierCommit() {
    TemporaryDirectory temp;
    const fs::path commits = temp.root / ".minigit" / "commits";
    const CommitStore store(commits);
    const Checkpoint first = makeCheckpoint("1");
    store.save(first);
    const std::string firstBytes = readBytes(commits / "1.commit");

    Checkpoint second = makeCheckpoint("2", "1");
    second.index = {"docs/guide.txt"};
    second.files["docs/guide.txt"] = "updated nested content";
    store.save(second);

    require(store.load("2").files == second.files,
            "Second commit did not retain all previously recorded files");
    require(store.load("2").parentId == "1", "Second commit lost its parent");
    require(store.load("1").files == first.files, "First snapshot changed after later save");
    require(readBytes(commits / "1.commit") == firstBytes,
            "Saving a new checkpoint modified the earlier checkpoint file");
}

void testStoreDoesNotTouchHeadIndexOrStage() {
    TemporaryDirectory temp;
    const fs::path metadata = temp.root / ".minigit";
    const fs::path head = metadata / "HEAD";
    const fs::path index = metadata / "index";
    const fs::path staged = metadata / "Stage" / "notes.txt";
    const fs::path working = temp.root / "notes.txt";
    writeBytes(head, "0");
    writeBytes(index, "notes.txt\n");
    writeBytes(staged, "staged content");
    writeBytes(working, "working content");
    const CommitStore store(metadata / "commits");
    store.save(makeCheckpoint("1"));
    (void)store.load("1");
    require(readBytes(head) == "0", "CommitStore modified HEAD");
    require(readBytes(index) == "notes.txt\n", "CommitStore cleared the staging index");
    require(readBytes(staged) == "staged content", "CommitStore modified staged data");
    require(readBytes(working) == "working content", "CommitStore modified working tree");
}

void testDuplicateSavePreservesExistingData() {
    TemporaryDirectory temp;
    const fs::path commits = temp.root / "commits";
    const CommitStore store(commits);
    store.save(makeCheckpoint("1"));
    const std::string before = readBytes(commits / "1.commit");
    Checkpoint replacement = makeCheckpoint("1");
    replacement.message = "must never overwrite";
    expectFailure([&] { store.save(replacement); }, "Duplicate checkpoint was overwritten");
    require(readBytes(commits / "1.commit") == before,
            "Failed duplicate save altered existing checkpoint bytes");
}

void testInvalidIdsCannotBeSaved() {
    TemporaryDirectory temp;
    const CommitStore store(temp.root / "commits");
    for (const char* id : {"", "-1", "abc", "1/2", "../2", "1 2", "0", "01"}) {
        Checkpoint invalid = makeCheckpoint(id);
        expectFailure([&] { store.save(invalid); },
                      std::string("Invalid checkpoint ID was accepted: [") + id + "]");
    }
    require(!fs::exists(temp.root / "commits" / "0.commit"),
            "Invalid zero ID was persisted");
}

void testCorruptAndTruncatedCheckpointRejected() {
    TemporaryDirectory temp;
    const fs::path commits = temp.root / "commits";
    const CommitStore store(commits);
    store.save(makeCheckpoint("1"));
    const fs::path file = commits / "1.commit";
    const std::string valid = readBytes(file);

    writeBytes(file, "not a checkpoint");
    expectFailure([&] { (void)store.load("1"); }, "Malformed metadata was accepted");
    writeBytes(file, "\"1\"\n\"\"\n\"message\"\n\"timestamp\"\n2\n\"one.txt\"\n");
    expectFailure([&] { (void)store.load("1"); }, "Truncated snapshot index was accepted");
    writeBytes(file, "\"1\"\n\"\"\n\"message\"\n\"timestamp\"\n0\n1\n\"x.txt\"\n");
    expectFailure([&] { (void)store.load("1"); }, "Truncated file contents were accepted");
    writeBytes(file, valid);
    require(store.load("1").files == makeCheckpoint("1").files,
            "Restoring valid checkpoint bytes did not restore normal behavior");
}

void testCheckpointIdCannotEscapeCommitDirectory() {
    TemporaryDirectory temp;
    const fs::path commits = temp.root / "commits";
    const CommitStore store(commits);
    store.save(makeCheckpoint("1"));

    const fs::path outside = temp.root / "outside.commit";
    writeBytes(outside, readBytes(commits / "1.commit"));
    const std::string outsideBefore = readBytes(outside);
    expectFailure([&] { (void)store.load("../outside"); },
                  "Path-traversal ID loaded a checkpoint outside the commit directory");
    require(readBytes(outside) == outsideBefore,
            "Invalid load altered a file outside the commit directory");
}

void testMismatchedEmbeddedIdRejected() {
    TemporaryDirectory temp;
    const fs::path commits = temp.root / "commits";
    const CommitStore store(commits);
    store.save(makeCheckpoint("1"));
    store.save(makeCheckpoint("2", "1"));
    writeBytes(commits / "1.commit", readBytes(commits / "2.commit"));
    expectFailure([&] { (void)store.load("1"); },
                  "load(1) accepted a record that claims to be checkpoint 2");
}

} // namespace

int main() {
    struct TestCase {
        const char* name;
        void (*run)();
    };
    const std::vector<TestCase> cases = {
        {"constructor and missing checkpoint", testConstructorAndMissingCheckpoint},
        {"save/load round trip, nested paths and binary bytes", testSaveLoadRoundTrip},
        {"Checkpoint accessors after loading", testStoredCheckpointAccessors},
        {"complete snapshots and immutable older checkpoint", testFullSnapshotsAndUnchangedEarlierCommit},
        {"save/load do not change HEAD, index, Stage or working tree", testStoreDoesNotTouchHeadIndexOrStage},
        {"duplicate save does not overwrite", testDuplicateSavePreservesExistingData},
        {"invalid checkpoint identifiers", testInvalidIdsCannotBeSaved},
        {"corrupt and truncated records", testCorruptAndTruncatedCheckpointRejected},
        {"mismatched embedded checkpoint ID", testMismatchedEmbeddedIdRejected},
        {"reject checkpoint ID path traversal", testCheckpointIdCannotEscapeCommitDirectory}
    };

    int failures = 0;
    for (const TestCase& test : cases) {
        try {
            test.run();
            std::cout << "PASS: " << test.name << '\n';
        } catch (const std::exception& error) {
            ++failures;
            std::cerr << "FAIL: " << test.name << ": " << error.what() << '\n';
        }
    }
    if (failures != 0) {
        std::cerr << failures << " CommitStore test(s) failed\n";
        return 1;
    }
    std::cout << "All CommitStore tests passed\n";
    return 0;
}
