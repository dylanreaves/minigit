#pragma once
#include <iostream>
#include <ostream>
#include <string>

namespace minigit {

// Small command-line front end for MiniGit.
// supports: minigit init and minigit add <file> 
class CommandLineApp {
    public:
        // Output streams are injectable so tests can capture messages.
        explicit CommandLineApp(std::ostream& out = std::cout, std::ostream& err = std::cerr);

        // Runs one command. Returns the process exit code (0 = success, 1 = error).
        int run(int argc, char* argv[]);

    private:
        std::ostream& out;
        std::ostream& err;

        int runInit();
        int runAdd(const std::string& filePath);
};

} // namespace minigit