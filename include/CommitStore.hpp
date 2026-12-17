#pragma once
#include <filesystem>
#include "Checkpoint.hpp"

namespace minigit
{

    // The class stores the locations of the commits directory and HEAD file.
    class CommitStore
    {
    private:
        std::filesystem::path commitsPath;
        std::filesystem::path headPath;

    public:
        explicit CommitStore(
            const std::filesystem::path &commitsPath,
            const std::filesystem::path &headPath);

        Checkpoint getLatestCheckpoint() const;

        Checkpoint getCheckpoint(const std::string &id) const;

        bool saveCommit(const Checkpoint &checkpoint);
        void updateHead(const std::string &id);
    };

}