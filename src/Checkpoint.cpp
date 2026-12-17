
#include "Checkpoint.hpp"
#include <stdexcept>

namespace minigit {

Checkpoint::Checkpoint(
    const std::string& id,
    const std::string& message,
    const std::string& parentId,
    const std::string& timestamp,
    const std::map<std::string, std::string>& snapshot
)
    : id(id),
      parentId(parentId),
      message(message),
      time(timestamp),
      files(snapshot) {
    for (const auto& entry : files) {
        index.push_back(entry.first);
    }
}

bool Checkpoint::hasParent() const {
    return !parentId.empty();
}

bool Checkpoint::contains(const std::string& path) const {
    return files.find(path) != files.end();
}

std::string Checkpoint::getContent(const std::string& path) const {
    const auto it = files.find(path);
    if (it == files.end()) {
        throw std::out_of_range("Checkpoint does not contain file: " + path);
    }
    return it->second;
}

const std::string& Checkpoint::getId() const {
    return id;
}

const std::string& Checkpoint::getMessage() const {
    return message;
}

const std::string& Checkpoint::getParentId() const {
    return parentId;
}

const std::string& Checkpoint::getTimestamp() const {
    return time;
}

const std::map<std::string, std::string>& Checkpoint::getSnapshot() const {
    return files;
}

} // namespace minigit
