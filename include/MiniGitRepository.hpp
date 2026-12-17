
#pragma once

#include "RepositoryPaths.hpp"
#include "FileSystem.hpp"
#include "IndexTable.hpp"

#include <string>
#include <ostream>

namespace minigit {

class MiniGitRepository {
private:
    RepositoryPaths& paths;
    FileSystem& fileSystem;
    IndexTable& indexTable;

public:
    MiniGitRepository(
        RepositoryPaths& paths,
        FileSystem& fileSystem,
        IndexTable& indexTable
    );

    void init();
    void addFile(const std::string& filePath);
    void commit(const std::string& message);
    void log(std::ostream& out);
};

} // namespace minigit
