
#pragma once

#include "Checkpoint.hpp"

#include <filesystem>
#include <string>

namespace minigit {

class CommitStore {
private:
    std::filesystem::path commitsPath;

public:
    explicit CommitStore(const std::filesystem::path& commitsPath);

    void save(const Checkpoint& checkpoint) const;
    Checkpoint load(const std::string& id) const;
    bool exists(const std::string& id) const;
};

}
