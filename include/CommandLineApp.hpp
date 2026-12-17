
#pragma once

#include <iostream>
#include <ostream>
#include <string>

namespace minigit {

class CommandLineApp {
public:
    explicit CommandLineApp(
        std::ostream& out = std::cout,
        std::ostream& err = std::cerr
    );

    int run(int argc, char* argv[]);

private:
    std::ostream& out;
    std::ostream& err;

    int runInit();
    int runAdd(const std::string& filePath);
    int runCommit(const std::string& message);
    int runLog();
};

} // namespace minigit
