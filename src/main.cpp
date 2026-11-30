#include "CommandLineApp.hpp"

int main(int argc, char* argv[]) {
    minigit::CommandLineApp app;
    return app.run(argc, argv);
}