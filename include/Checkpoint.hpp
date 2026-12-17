
#pragma once

#include <map>
#include <string>
#include <vector>
#include <unordered_map>
#include <stdexcept>

namespace minigit {

class Checkpoint {
public:
    // Fields used by commit storage
    std::string id;
    std::string parentId;
    std::string message;
    std::string time;
    std::vector<std::string> index;
    std::unordered_map<std::string, std::string> files;

    // Default constructor
    Checkpoint() = default;

    // Constructor used by the existing Checkpoint implementation
    Checkpoint(
        const std::string& id,
        const std::string& message,
        const std::string& parentId,
        const std::string& timestamp,
        const std::map<std::string, std::string>& snapshot
    );

    bool hasParent() const;
    bool contains(const std::string& path) const;
    std::string getContent(const std::string& path) const;

    const std::string& getId() const;
    const std::string& getMessage() const;
    const std::string& getParentId() const;
    const std::string& getTimestamp() const;
    const std::map<std::string, std::string>& getSnapshot() const;

private:
    std::string timestamp;
    std::map<std::string, std::string> snapshot;
};

} // namespace minigit
