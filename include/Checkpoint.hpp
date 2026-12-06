#pragma once
#include <map>
#include <string>
#include <stdexcept>

namespace minigit {

class Checkpoint {
    private:
        std::string id;
        std::string message;
        std::string parentId;
        std::string timestamp;
        std::map<std::string, std::string> snapshot;

    public:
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
    };

} // namespace minigit

