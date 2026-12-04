#include "CommandLineApp.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

bool check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        return false;
    }

    std::cout << "PASS: " << message << '\n';
    return true;
}

// Runs the app with the given arguments, as if typed after "minigit".
// Captured output goes into out/err.
int runApp(const std::vector<std::string>& args, std::string& out, std::string& err) {
    std::vector<std::string> storage;
    storage.push_back("minigit");
    storage.insert(storage.end(), args.begin(), args.end());

    std::vector<char*> argv;
    for (std::string& arg : storage) {
        argv.push_back(arg.data());
    }
    argv.push_back(nullptr);

    std::ostringstream outStream;
    std::ostringstream errStream;
    minigit::CommandLineApp app(outStream, errStream);
    const int code = app.run(static_cast<int>(storage.size()), argv.data());

    out = outStream.str();
    err = errStream.str();
    return code;
}

int main() {
    // Create a unique temporary directory.
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tempRoot = fs::temp_directory_path() / ("minigit-cli-" + std::to_string(stamp));
    const fs::path originalDirectory = fs::current_path();

    // Restore the working directory first (Windows cannot delete the
    // current directory), then remove the temporary files.
    struct Cleanup {
        fs::path original;
        fs::path path;
        ~Cleanup() {
            std::error_code ec;
            fs::current_path(original, ec);
            fs::remove_all(path, ec);
        }
    } cleanup{originalDirectory, tempRoot};

    const fs::path project = tempRoot / "project";
    const fs::path badProject = tempRoot / "bad-project";
    fs::create_directories(project);
    fs::create_directories(badProject);
    std::ofstream(badProject / ".minigit") << "not a directory";

    std::string out;
    std::string err;

    // Test 1: "minigit init" in a valid project succeeds with exit code 0.
    fs::current_path(project);
    const int initCode = runApp({"init"}, out, err);
    if (!check(initCode == 0, "init in a valid project returns exit code 0")) return 1;

    // Test 2: init uses the current working directory as the project root.
    if (!check(fs::is_directory(project / ".minigit") &&
               fs::is_directory(project / ".minigit" / "Stage") &&
               fs::is_directory(project / ".minigit" / "commits") &&
               fs::is_regular_file(project / ".minigit" / "HEAD") &&
               fs::is_regular_file(project / ".minigit" / "index"),
               "init creates the repository in the current working directory")) return 1;

    if (!check(!out.empty() && err.empty(), "successful init prints a message and no error")) return 1;

    // Test 3: No command is an error.
    fs::current_path(tempRoot);
    if (!check(runApp({}, out, err) == 1 && !err.empty(),
               "running without a command returns 1 with an error message")) return 1;

    // Test 4: An unsupported command is an error.
    if (!check(runApp({"commit"}, out, err) == 1 && err.find("commit") != std::string::npos,
               "unsupported command returns 1 and names the command")) return 1;

    // Test 5: Extra arguments are rejected and nothing is created.
    if (!check(runApp({"init", "extra"}, out, err) == 1 && !err.empty() &&
               !fs::exists(tempRoot / ".minigit"),
               "extra arguments are rejected without initializing")) return 1;

    // Test 6: A filesystem failure (a file named .minigit) returns nonzero without crashing.
    fs::current_path(badProject);
    if (!check(runApp({"init"}, out, err) != 0 && err.find("error") != std::string::npos &&
               fs::is_regular_file(badProject / ".minigit"),
               "initialization failure returns nonzero and reports the error")) return 1;

    
    // ADD-4 command-line tests.

    // Test 7: Successfully add an ordinary file.
    fs::current_path(project);
    std::ofstream(project / "ordinary.txt") << "ordinary file";

    int ordinaryCode = runApp({"add", "ordinary.txt"}, out, err);
    if (!check(ordinaryCode == 0 &&
               fs::is_regular_file(project / ".minigit" / "Stage" / "ordinary.txt"),
               "add successfully stages an ordinary file")) return 1;

    // Test 8: Successfully add a file with a nested path.
    fs::create_directories(project / "docs");
    std::ofstream(project / "docs" / "guide.txt") << "nested file";

    int nestedCode = runApp({"add", "docs/guide.txt"}, out, err);
    if (!check(nestedCode == 0 &&
               fs::is_regular_file(project / ".minigit" / "Stage" / "docs" / "guide.txt"),
               "add successfully stages a nested file")) return 1;

    // Test 9: Successful staging returns exit code 0.
    std::ofstream(project / "success.txt") << "success";
    if (!check(runApp({"add", "success.txt"}, out, err) == 0,
               "successful add returns exit code 0")) return 1;

    // Test 10: Reject add without a file argument.
    if (!check(runApp({"add"}, out, err) == 1 && !err.empty(),
               "add without a file argument returns 1")) return 1;

    // Test 11: Reject add with too many arguments.
    if (!check(runApp({"add", "ordinary.txt", "extra"}, out, err) == 1 &&
               !err.empty(),
               "add with too many arguments returns 1")) return 1;

    // Test 12: Reject nonexistent files.
    if (!check(runApp({"add", "missing.txt"}, out, err) == 1 &&
               !err.empty(),
               "add rejects nonexistent files")) return 1;

    // Test 13: Reject add outside an initialized repository.
    const fs::path outsideProject = tempRoot / "outside-project";
    fs::create_directories(outsideProject);
    std::ofstream(outsideProject / "outside.txt") << "outside";

    fs::current_path(outsideProject);
    if (!check(runApp({"add", "outside.txt"}, out, err) == 1 &&
               !err.empty(),
               "add outside an initialized repository is rejected")) return 1;

    // Test 14: Failed add commands return exit code 1.
    fs::current_path(project);
    std::ofstream(tempRoot / "outside-file.txt") << "outside";

    if (!check(runApp({"add", "../outside-file.txt"}, out, err) == 1 &&
               !err.empty(),
               "failed add returns exit code 1")) return 1;

    // Test 15: Existing init command still works.
    const fs::path initProject = tempRoot / "init-again";
    fs::create_directories(initProject);
    fs::current_path(initProject);

    if (!check(runApp({"init"}, out, err) == 0 &&
               fs::is_directory(initProject / ".minigit"),
               "init command still works")) return 1;


    return 0;
}