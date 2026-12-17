#include "CommitStore.hpp"
#include "FileSystem.hpp"
#include "IndexTable.hpp"
#include <algorithm>
#include <map>
#include <stdexcept>
#include <system_error>

namespace minigit {
namespace fs = std::filesystem;
namespace {

bool validId(const std::string& id) {
    return !id.empty() && id != "0" &&
        std::all_of(id.begin(), id.end(), [](unsigned char c) { return c >= '0' && c <= '9'; });
}

std::string readMetadata(const fs::path& path, bool mayBeEmpty = false) {
    std::string value = FileSystem{}.readBytes(path);
    if (!value.empty() && value.back() == '\n') {
        value.pop_back();
        if (!value.empty() && value.back() == '\r') value.pop_back();
    }
    if (value.empty() && !mayBeEmpty)
        throw std::runtime_error("Checkpoint metadata is empty: " + path.string());
    return value;
}

std::string snapshotPath(const std::string& value) {
    const fs::path path(value);
    if (value.empty() || value.find('\0') != std::string::npos ||
        path.is_absolute() || path.has_root_name() || path.has_root_directory())
        throw std::invalid_argument("Invalid path in checkpoint index: " + value);
    for (const auto& part : path)
        if (part == "." || part == "..")
            throw std::invalid_argument("Invalid path in checkpoint index: " + value);
    return path.generic_string();
}

} // namespace

CommitStore::CommitStore(const fs::path& commitsPath, const fs::path& headPath)
    : commitsPath(commitsPath), headPath(headPath) {
}

Checkpoint CommitStore::getLatestCheckpoint() const {
    const std::string id = readMetadata(headPath);
    if (id == "0") throw std::runtime_error("Repository has no checkpoints");
    if (!validId(id)) throw std::runtime_error("HEAD contains an invalid checkpoint ID: " + id);
    return getCheckpoint(id);
}

Checkpoint CommitStore::getCheckpoint(const std::string& id) const {
    if (!validId(id)) throw std::invalid_argument("Invalid checkpoint ID: " + id);

    const fs::path directory = commitsPath / id;
    std::error_code error;
    if (!fs::is_directory(fs::symlink_status(directory, error)) || error)
        throw std::runtime_error("Checkpoint does not exist: " + id);

    const std::string message = readMetadata(directory / "message.txt");
    const std::string parent = readMetadata(directory / "parent.txt", true);
    const std::string timestamp = readMetadata(directory / "time.txt");
    const auto paths = IndexTable(directory / "index.txt").read();

    std::map<std::string, std::string> snapshot;
    FileSystem files;
    for (const std::string& path : paths) {
        const std::string key = snapshotPath(path);
        const std::string contents = files.readBytes(directory / "files" / fs::path(key));
        if (!snapshot.emplace(key, contents).second)
            throw std::runtime_error("Duplicate path in checkpoint index: " + path);
    }
    return Checkpoint(id, message, parent, timestamp, snapshot);
}

} // namespace minigit
