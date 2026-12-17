#include "CommitStore.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <system_error>

namespace fs = std::filesystem;

namespace {

bool check(bool ok, const char* message) {
    std::cout << (ok ? "PASS: " : "FAILED: ") << message << '\n';
    return ok;
}

struct TempDirectory {
    fs::path path = fs::temp_directory_path() /
        ("minigit-commitstore-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    TempDirectory() { fs::create_directories(path); }
    ~TempDirectory() { std::error_code ec; fs::remove_all(path, ec); }
};

void writeFile(const fs::path& path, const std::string& data) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("Cannot create test file: " + path.string());
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    if (!out) throw std::runtime_error("Cannot write test file: " + path.string());
}

std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot read test file: " + path.string());
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void makeCheckpoint(const fs::path& commits, const std::string& id,
                    const std::string& message, const std::string& parent,
                    const std::string& time,
                    const std::map<std::string, std::string>& files) {
    const fs::path dir = commits / id;
    fs::create_directories(dir / "files");
    writeFile(dir / "message.txt", message + "\n");
    writeFile(dir / "parent.txt", parent + "\n");
    writeFile(dir / "time.txt", time + "\n");
    std::string index;
    for (const auto& file : files) {
        index += file.first + "\n";
        const fs::path target = dir / "files" / fs::path(file.first);
        fs::create_directories(target.parent_path());
        writeFile(target, file.second);
    }
    writeFile(dir / "index.txt", index);
}

template <typename Action>
bool throws(Action action) {
    try { action(); } catch (const std::exception&) { return true; }
    return false;
}

} // namespace

int main() {
    TempDirectory temp;
    const fs::path commits = temp.path / "commits", head = temp.path / "HEAD";
    minigit::CommitStore untouched(temp.path / "new" / "commits", temp.path / "new" / "HEAD");
    if (!check(!fs::exists(temp.path / "new"), "constructor does not create files")) return 1;
    (void)untouched;

    fs::create_directories(commits);
    const std::string binary("\0\x01\xFF", 3);
    const std::map<std::string, std::string> files = {
        {"notes.txt", "First checkpoint\n"}, {"docs/guide.txt", "Nested"},
        {"empty.txt", ""}, {"data/binary.dat", binary}
    };
    makeCheckpoint(commits, "1", "Initial checkpoint", "", "2026-12-10T10:00:00", files);
    makeCheckpoint(commits, "2", "Second checkpoint", "1", "2026-12-10T11:00:00",
                   {{"notes.txt", "Updated notes"}});
    writeFile(head, "2\n");

    minigit::CommitStore store(commits, head);
    const fs::path firstDir = commits / "1";
    const std::string savedMessage = readFile(firstDir / "message.txt");
    const std::string savedIndex = readFile(firstDir / "index.txt");
    const std::string savedBinary = readFile(firstDir / "files" / "data" / "binary.dat");
    const std::string savedHead = readFile(head);

    const auto first = store.getCheckpoint("1");
    if (!check(first.getId() == "1" && first.getMessage() == "Initial checkpoint" &&
               first.getParentId().empty() && first.getTimestamp() == "2026-12-10T10:00:00",
               "loads checkpoint metadata")) return 1;
    if (!check(first.getSnapshot() == files, "loads complete nested snapshot")) return 1;
    if (!check(first.getContent("data/binary.dat") == binary &&
               first.contains("empty.txt") && first.getContent("empty.txt").empty(),
               "preserves binary and empty files")) return 1;

    const auto latest = store.getLatestCheckpoint();
    if (!check(latest.getId() == "2" && latest.getMessage() == "Second checkpoint" &&
               latest.getParentId() == "1", "loads checkpoint referenced by HEAD")) return 1;
    if (!check(readFile(firstDir / "message.txt") == savedMessage &&
               readFile(firstDir / "index.txt") == savedIndex &&
               readFile(firstDir / "files" / "data" / "binary.dat") == savedBinary &&
               readFile(head) == savedHead, "retrieval does not modify stored data")) return 1;

    const fs::path outside = temp.path / "outside";
    makeCheckpoint(temp.path, "outside", "Not accessible", "", "2026-12-10T12:00:00", {});
    if (!check(throws([&] { (void)store.getCheckpoint("404"); }), "missing checkpoint errors")) return 1;
    if (!check(throws([&] { (void)store.getCheckpoint("../outside"); }) &&
               fs::exists(outside / "message.txt"), "rejects IDs that escape commits")) return 1;
    if (!check(throws([&] { (void)store.getCheckpoint("abc"); }), "rejects non-numeric IDs")) return 1;

    writeFile(head, "0\n");
    if (!check(throws([&] { (void)store.getLatestCheckpoint(); }), "HEAD 0 means no checkpoints")) return 1;
    minigit::CommitStore noHead(commits, temp.path / "missing-HEAD");
    if (!check(throws([&] { (void)noHead.getLatestCheckpoint(); }), "missing HEAD errors")) return 1;
    writeFile(head, "../outside\n");
    if (!check(throws([&] { (void)store.getLatestCheckpoint(); }), "invalid HEAD ID errors")) return 1;

    const fs::path incomplete = commits / "3";
    fs::create_directories(incomplete);
    writeFile(incomplete / "message.txt", "Incomplete\n");
    writeFile(incomplete / "parent.txt", "2\n");
    if (!check(throws([&] { (void)store.getCheckpoint("3"); }), "missing metadata errors")) return 1;

    const fs::path missingFile = commits / "4";
    fs::create_directories(missingFile / "files");
    writeFile(missingFile / "message.txt", "Missing file\n");
    writeFile(missingFile / "parent.txt", "2\n");
    writeFile(missingFile / "time.txt", "2026-12-10T13:00:00\n");
    writeFile(missingFile / "index.txt", "missing.txt\n");
    if (!check(throws([&] { (void)store.getCheckpoint("4"); }), "missing snapshot file errors")) return 1;

    const fs::path unsafe = commits / "5";
    fs::create_directories(unsafe / "files");
    writeFile(unsafe / "message.txt", "Unsafe index\n");
    writeFile(unsafe / "parent.txt", "2\n");
    writeFile(unsafe / "time.txt", "2026-12-10T14:00:00\n");
    writeFile(unsafe / "index.txt", "../outside.txt\n");
    if (!check(throws([&] { (void)store.getCheckpoint("5"); }), "rejects traversal in index")) return 1;

    return 0;
}
