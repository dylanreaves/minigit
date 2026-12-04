#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <cstdlib>

namespace fs = std::filesystem;

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "MiniGit executable path required\n";
        return 1;
    }

    const std::string executable = "\"" + std::string(argv[1]) + "\"";
    const auto stamp =
        std::chrono::steady_clock::now().time_since_epoch().count();

    fs::path temp = fs::temp_directory_path() /
        ("minigit-add-test-" + std::to_string(stamp));

    fs::create_directories(temp);

    fs::path original = fs::current_path();

    auto cleanup = [&]() {
        fs::current_path(original);
        fs::remove_all(temp);
    };

    fs::path project = temp / "project";
    fs::create_directories(project);

    fs::current_path(project);

    // Initialize repository.
    if (std::system((executable + " init").c_str()) != 0) {
        std::cerr << "FAILED: minigit init\n";
        cleanup();
        return 1;
    }

    // Create ordinary test file.
    std::ofstream("notes.txt") << "MiniGit staging test";

    // Stage ordinary file.
    if (std::system((executable + " add notes.txt").c_str())) {
        std::cerr << "FAILED: staging ordinary file\n";
        cleanup();
        return 1;
    }

    if (!fs::is_regular_file(".minigit/Stage/notes.txt")) {
        std::cerr << "FAILED: staged file missing\n";
        cleanup();
        return 1;
    }

    // Test nested file.
    fs::create_directories("docs");
    std::ofstream("docs/guide.txt") << "Nested test";

    if (std::system((executable + " add docs/guide.txt").c_str())) {
        std::cerr << "FAILED: staging nested file\n";
        cleanup();
        return 1;
    }
        if (!fs::is_regular_file(".minigit/Stage/docs/guide.txt")) {
        std::cerr << "FAILED: nested staged file missing\n";
        cleanup();
        return 1;
    }

    // Test nonexistent file.
    if (std::system((executable + " add missing.txt").c_str())==0) {
        std::cerr << "FAILED: nonexistent file was accepted\n";
        cleanup();
        return 1;
    }

    std::cout << "All ADD-5 integration tests passed!\n";

    cleanup();
    return 0;
}