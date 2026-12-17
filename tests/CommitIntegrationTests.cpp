#include "CommitStore.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace {

void require(bool condition, const std::string& description) {
    if (!condition) {
        throw std::runtime_error(description);
    }
}

std::string readBytes(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    require(static_cast<bool>(input), "Cannot read " + path.string());
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

void writeBytes(const fs::path& path, const std::string& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    require(static_cast<bool>(output), "Cannot write " + path.string());
    output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    require(static_cast<bool>(output), "Failed writing " + path.string());
}

class TemporaryProject {
public:
    TemporaryProject() : original_(fs::current_path()) {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        for (int attempt = 0; attempt < 20; ++attempt) {
            root_ = fs::temp_directory_path() /
                ("minigit-commit-integration-" + std::to_string(stamp) + "-" +
                 std::to_string(attempt));
            if (fs::create_directory(root_)) {
                fs::current_path(root_);
                return;
            }
        }
        throw std::runtime_error("Could not reserve a temporary test directory");
    }

    ~TemporaryProject() {
        // Windows cannot delete a directory while it is the current directory.
        std::error_code ec;
        fs::current_path(original_, ec);
        fs::remove_all(root_, ec);
    }

    TemporaryProject(const TemporaryProject&) = delete;
    TemporaryProject& operator=(const TemporaryProject&) = delete;

    const fs::path& root() const { return root_; }

private:
    fs::path original_;
    fs::path root_;
};

// Launch the actual compiled MiniGit executable and capture its output.
// On Windows, CreateProcessW avoids cmd.exe's special quoting rules for
// commands containing quoted paths and redirections.
#ifndef _WIN32
std::string shellQuote(const std::string& value) {
    require(value.find('"') == std::string::npos,
            "Unsupported quote character in integration-test command");
    return "\"" + value + "\"";
}
#endif

struct CommandResult {
    int exitCode;
    std::string output;
    std::string error;
};

CommandResult run(const fs::path& executable,
                  const fs::path& projectRoot,
                  const std::vector<std::string>& arguments) {
    const fs::path stdoutPath = projectRoot / "integration-stdout.txt";
    const fs::path stderrPath = projectRoot / "integration-stderr.txt";

#ifdef _WIN32
    // Keep the child process' stdout/stderr separate, while handling Windows
    // executable paths with spaces reliably (no cmd.exe or shell redirection).
    SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE stdoutHandle = CreateFileW(stdoutPath.c_str(), GENERIC_WRITE,
                                      FILE_SHARE_READ, &inherit, CREATE_ALWAYS,
                                      FILE_ATTRIBUTE_NORMAL, nullptr);
    require(stdoutHandle != INVALID_HANDLE_VALUE,
            "Cannot open test stdout: Windows error " + std::to_string(GetLastError()));
    HANDLE stderrHandle = CreateFileW(stderrPath.c_str(), GENERIC_WRITE,
                                      FILE_SHARE_READ, &inherit, CREATE_ALWAYS,
                                      FILE_ATTRIBUTE_NORMAL, nullptr);
    if (stderrHandle == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        CloseHandle(stdoutHandle);
        throw std::runtime_error("Cannot open test stderr: Windows error " +
                                 std::to_string(error));
    }

    std::wstring commandLine = L"\"" + executable.wstring() + L"\"";
    for (const auto& argument : arguments) {
        require(argument.find('"') == std::string::npos,
                "Unexpected quoted argument in integration test");
        // All tested arguments use ASCII. Empty and space-containing arguments
        // are deliberately quoted so CreateProcessW passes them as one argv.
        commandLine += L" \"" + std::wstring(argument.begin(), argument.end()) + L"\"";
    }
    std::vector<wchar_t> mutableCommand(commandLine.begin(), commandLine.end());
    mutableCommand.push_back(L'\0');

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput = stdoutHandle;
    startup.hStdError = stderrHandle;
    PROCESS_INFORMATION process{};

    const BOOL launched = CreateProcessW(executable.c_str(), mutableCommand.data(),
                                         nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                         nullptr, projectRoot.c_str(),
                                         &startup, &process);
    const DWORD launchError = launched ? ERROR_SUCCESS : GetLastError();
    CloseHandle(stdoutHandle);
    CloseHandle(stderrHandle);
    require(launched != 0,
            "Cannot start MiniGit: Windows error " + std::to_string(launchError));

    const DWORD waitStatus = WaitForSingleObject(process.hProcess, INFINITE);
    DWORD exitCode = 1;
    const bool completed = waitStatus == WAIT_OBJECT_0 &&
                           GetExitCodeProcess(process.hProcess, &exitCode);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    require(completed, "Failed waiting for MiniGit child process");
    return {static_cast<int>(exitCode), readBytes(stdoutPath), readBytes(stderrPath)};
#else
    std::string command = shellQuote(executable.string());
    for (const auto& argument : arguments) {
        command += " " + shellQuote(argument);
    }
    command += " >" + shellQuote(stdoutPath.string());
    command += " 2>" + shellQuote(stderrPath.string());
    const int code = std::system(command.c_str());
    require(code != -1, "Could not launch MiniGit executable");
    return {code, readBytes(stdoutPath), readBytes(stderrPath)};
#endif
}

CommandResult expectSuccess(const fs::path& executable,
                            const fs::path& root,
                            const std::vector<std::string>& args) {
    const auto result = run(executable, root, args);
    require(result.exitCode == 0 && result.error.empty(),
            "Expected successful minigit command; stdout=[" + result.output +
            "] stderr=[" + result.error + "]");
    return result;
}

void expectFailure(const fs::path& executable,
                   const fs::path& root,
                   const std::vector<std::string>& args) {
    const auto result = run(executable, root, args);
    require(result.exitCode != 0 && !result.error.empty(),
            "Expected rejected minigit command; stdout=[" + result.output +
            "] stderr=[" + result.error + "]");
}

void expectText(const fs::path& path, const std::string& expected) {
    require(readBytes(path) == expected,
            "Unexpected contents in " + path.string());
}

void testCompleteWorkflow(const fs::path& executable, const fs::path& root) {
    const auto metadata = root / ".minigit";
    const auto commits = metadata / "commits";

    // Commands must not create metadata outside an initialized repository.
    expectFailure(executable, root, {"log"});
    expectFailure(executable, root, {"commit", "-m", "not initialized"});
    require(!fs::exists(metadata), "Failed commands created a repository");

    expectSuccess(executable, root, {"init"});
    expectText(metadata / "HEAD", "0");
    expectText(metadata / "index", "");
    require(fs::is_directory(metadata / "Stage") && fs::is_directory(commits),
            "init did not create Stage and commits directories");

    const auto emptyLog = expectSuccess(executable, root, {"log"});
    require(emptyLog.output.find("No commits yet.") != std::string::npos,
            "Empty repository log did not report no commits");
    expectFailure(executable, root, {"commit", "-m", "nothing staged"});
    expectText(metadata / "HEAD", "0");

    // Stage three files, including a nested path and actual binary bytes.
    const std::string binary("\x00\x01\xFF", 3);
    writeBytes(root / "notes.txt", "staged notes v1");
    writeBytes(root / "docs" / "guide.txt", "guide v1");
    writeBytes(root / "binary.dat", binary);
    expectSuccess(executable, root, {"add", "notes.txt"});
    expectSuccess(executable, root, {"add", "docs/guide.txt"});
    expectSuccess(executable, root, {"add", "binary.dat"});

    // A working-tree edit after staging must not affect the committed snapshot.
    writeBytes(root / "notes.txt", "unstaged edit");
    expectFailure(executable, root, {"commit", "-m", ""});
    expectFailure(executable, root, {"commit", "-m", "   "});
    expectText(metadata / "HEAD", "0");
    require(fs::exists(metadata / "Stage" / "notes.txt"),
            "Rejected commit removed staged files");

    expectSuccess(executable, root, {"commit", "-m", "initial commit"});
    expectText(metadata / "HEAD", "1");
    expectText(metadata / "index", "");
    require(!fs::exists(metadata / "Stage" / "notes.txt") &&
            !fs::exists(metadata / "Stage" / "docs" / "guide.txt") &&
            !fs::exists(metadata / "Stage" / "binary.dat"),
            "Committed staged files were not cleared");
    expectText(root / "notes.txt", "unstaged edit");
    expectText(root / "binary.dat", binary);
    require(fs::is_regular_file(commits / "1.commit"),
            "First persisted commit missing");

    // Read the record produced by the CLI, from a separate test process.
    // The current implementation uses .commit files and public Checkpoint::files.
    minigit::CommitStore store(commits);
    const auto first = store.load("1");
    require(first.id == "1" && first.parentId.empty() &&
            first.message == "initial commit" && !first.time.empty(),
            "First checkpoint metadata incorrect");
    require(first.files.size() == 3 &&
            first.files.at("notes.txt") == "staged notes v1" &&
            first.files.at("docs/guide.txt") == "guide v1" &&
            first.files.at("binary.dat") == binary,
            "First checkpoint did not preserve its complete exact snapshot");
    const auto firstRecordBefore = readBytes(commits / "1.commit");

    // The second checkpoint changes one file but must retain the others.
    writeBytes(root / "notes.txt", "notes v2");
    writeBytes(root / "untracked.txt", "not selected");
    expectSuccess(executable, root, {"add", "notes.txt"});
    expectSuccess(executable, root, {"commit", "-m", "second commit"});
    expectText(metadata / "HEAD", "2");
    expectText(metadata / "index", "");
    require(fs::is_regular_file(commits / "2.commit"),
            "Second persisted commit missing");
    const auto second = store.load("2");
    require(second.id == "2" && second.parentId == "1" &&
            second.message == "second commit", "Second checkpoint metadata incorrect");
    require(second.files.size() == 3 &&
            second.files.at("notes.txt") == "notes v2" &&
            second.files.at("docs/guide.txt") == "guide v1" &&
            second.files.at("binary.dat") == binary &&
            second.files.find("untracked.txt") == second.files.end(),
            "Second checkpoint did not retain the complete snapshot");
    require(readBytes(commits / "1.commit") == firstRecordBefore,
            "Second commit modified the first checkpoint");
    expectText(root / "untracked.txt", "not selected");

    // New CLI processes must follow parent history in newest-first order.
    const auto history = expectSuccess(executable, root, {"log"});
    const auto newPos = history.output.find("Commit: 2");
    const auto oldPos = history.output.find("Commit: 1");
    require(newPos != std::string::npos && oldPos != std::string::npos &&
            newPos < oldPos &&
            history.output.find("Message: second commit") != std::string::npos &&
            history.output.find("Message: initial commit") != std::string::npos &&
            history.output.find("Date:") != std::string::npos,
            "Log did not show both persisted checkpoints newest first");

    // Failed operations must not advance HEAD or erase existing history.
    expectFailure(executable, root, {"commit", "-m", "nothing staged"});
    expectFailure(executable, root, {"commit"});
    expectFailure(executable, root, {"log", "extra"});
    expectText(metadata / "HEAD", "2");
    require(!fs::exists(commits / "3.commit"),
            "Rejected operation unexpectedly created commit 3");

    // Reinitialization must not replace an existing repository.
    expectSuccess(executable, root, {"init"});
    expectText(metadata / "HEAD", "2");
    require(readBytes(commits / "1.commit") == firstRecordBefore,
            "Repeated init modified existing checkpoint history");

    // A missing staged file is a failed commit, not a partial success.
    writeBytes(root / "missing-stage.txt", "selected data");
    expectSuccess(executable, root, {"add", "missing-stage.txt"});
    fs::remove(metadata / "Stage" / "missing-stage.txt");
    expectFailure(executable, root, {"commit", "-m", "missing staged file"});
    expectText(metadata / "HEAD", "2");
    expectText(metadata / "index", "missing-stage.txt\n");
    require(!fs::exists(commits / "3.commit"),
            "Failed commit incorrectly persisted checkpoint 3");

    // Corrupt HEAD must be rejected without silent repair.
    writeBytes(metadata / "HEAD", "not-an-id");
    expectFailure(executable, root, {"log"});
    expectText(metadata / "HEAD", "not-an-id");
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        require(argc == 2, "Usage: commit_integration_tests <minigit executable>");
        const fs::path executable = fs::absolute(argv[1]);
        require(fs::is_regular_file(executable), "MiniGit executable not found");

        TemporaryProject project;
        testCompleteWorkflow(executable, project.root());
        std::cout << "PASS: MiniGit end-to-end commit/log integration\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
