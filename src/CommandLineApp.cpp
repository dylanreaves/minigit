
#include "CommandLineApp.hpp"
#include "FileSystem.hpp"
#include "MiniGitRepository.hpp"
#include "RepositoryPaths.hpp"
#include "IndexTable.hpp"

#include <exception>
#include <filesystem>
#include <string>

namespace minigit {

CommandLineApp::CommandLineApp(std::ostream& out, std::ostream& err)
    : out(out), err(err) {
}

int CommandLineApp::run(int argc, char* argv[]) {
    if (argc < 2) {
        err << "usage: minigit init | minigit add <file> | minigit commit -m <message> | minigit log\n";
        return 1;
    }

    const std::string command = argv[1];

    if (command == "init") {
        if (argc != 2) {
            err << "usage: minigit init\n";
            return 1;
        }
        return runInit();
    }

    if (command == "add") {
        if (argc != 3) {
            err << "usage: minigit add <file>\n";
            return 1;
        }
        return runAdd(argv[2]);
    }

    if (command == "commit") {
        if (argc != 4 || std::string(argv[2]) != "-m") {
            err << "usage: minigit commit -m <message>\n";
            return 1;
        }
        return runCommit(argv[3]);
    }

    if (command == "log") {
        if (argc != 2) {
            err << "usage: minigit log\n";
            return 1;
        }
        return runLog();
    }

    err << "minigit: unknown command '" << command << "'\n";
    err << "usage: minigit init | minigit add <file> | minigit commit -m <message> | minigit log\n";
    return 1;
}

int CommandLineApp::runInit() {
    try {
        RepositoryPaths paths(std::filesystem::current_path());
        FileSystem fileSystem;
        IndexTable indexTable(paths.indexFile());
        MiniGitRepository repository(paths, fileSystem, indexTable);

        repository.init();

        out << "Initialized MiniGit repository in "
            << paths.minigitDirectory().string() << '\n';
        return 0;
    } catch (const std::exception& error) {
        err << "error: " << error.what() << '\n';
        return 1;
    }
}

int CommandLineApp::runAdd(const std::string& filePath) {
    try {
        RepositoryPaths paths(std::filesystem::current_path());
        FileSystem fileSystem;
        IndexTable indexTable(paths.indexFile());
        MiniGitRepository repository(paths, fileSystem, indexTable);

        repository.addFile(filePath);

        out << "Successfully staged file: " << filePath << '\n';
        return 0;
    } catch (const std::exception& error) {
        err << "error: " << error.what() << '\n';
        return 1;
    }
}

int CommandLineApp::runCommit(const std::string& message) {
    try {
        RepositoryPaths paths(std::filesystem::current_path());
        FileSystem fileSystem;
        IndexTable indexTable(paths.indexFile());

        MiniGitRepository repository(paths, fileSystem, indexTable);
        repository.commit(message);

        out << "Successfully created commit: " << message << '\n';
        return 0;
    } catch (const std::exception& error) {
        err << "error: " << error.what() << '\n';
        return 1;
    }
}

int CommandLineApp::runLog() {
    try {
        RepositoryPaths paths(std::filesystem::current_path());
        FileSystem fileSystem;
        IndexTable indexTable(paths.indexFile());

        MiniGitRepository repository(paths, fileSystem, indexTable);
        repository.log(out);

        return 0;
    } catch (const std::exception& error) {
        err << "error: " << error.what() << '\n';
        return 1;
    }
}

} // namespace minigit
