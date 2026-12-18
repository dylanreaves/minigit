# MiniGit

MiniGit is a simplified command-line version control system developed in C++17 as part of our CSC 350 Software Engineering project.

The application supports repository initialization, file staging, commits, and commit history. It was developed to explore how version control systems manage files and record changes, while practicing software design, testing, and collaborative development.

## Features

| Command | Description |
|---|---|
| `minigit init` | Initializes a new repository in the current directory. |
| `minigit add <file>` | Stages a file for the next commit. |
| `minigit commit -m "<message>"` | Creates a checkpoint containing a snapshot of recorded files. |
| `minigit log` | Displays commit history from newest to oldest. |

MiniGit stores repository data locally inside a `.minigit` directory. Each commit records a complete snapshot, allowing previously committed files to be preserved across multiple commits.

## Getting Started

### Requirements

- C++17-compatible compiler (MSVC, GCC, or Clang)
- CMake 3.20 or newer
- Windows or Linux

### Build

Clone the repository and configure the project:

```bash
git clone https://github.com/dylanreaves/minigit.git
cd minigit

cmake -S . -B build
cmake --build build --config Release
```

The executable is located at:

- **Windows (Visual Studio):** `build/Release/minigit.exe`
- **Linux (single-configuration build):** `build/minigit`

### Usage

MiniGit operates on the current working directory. Run the executable from the directory containing the files you want to manage.

The following examples assume `minigit` is available on your PATH. Otherwise, use the full path to the compiled executable above.

**1. Initialize a repository**

```bash
minigit init
```

This creates a `.minigit` directory containing the repository metadata and storage folders.

**2. Stage a file**

```bash
minigit add notes.txt
```

The file is copied into the staging area and recorded in the staging index.

**3. Create a commit**

```bash
minigit commit -m "Initial commit"
```

MiniGit saves a checkpoint containing the staged changes and any files preserved from earlier commits.

**4. View commit history**

```bash
minigit log
```

The command displays the commit ID, timestamp, and message for each recorded checkpoint, starting with the newest.

## Architecture

MiniGit separates repository operations into several C++ classes:

| Class | Responsibility |
|---|---|
| `RepositoryPaths` | Manages repository paths and validates file locations. |
| `FileSystem` | Handles filesystem operations. |
| `IndexTable` | Maintains the list of staged files. |
| `Checkpoint` | Represents commit metadata and file snapshots. |
| `CommitStore` | Saves and retrieves checkpoints. |
| `MiniGitRepository` | Coordinates repository operations. |
| `CommandLineApp` | Processes commands and reports results. |

`CommandLineApp` passes commands to `MiniGitRepository`, which uses the supporting classes to manage staging, checkpoint storage, and commit history.

For details about the `.minigit` directory and checkpoint serialization, see [Storage Format](docs/storage-format.md).

## Testing

The project uses CMake and CTest for automated testing.

Run the complete test suite from the repository root:

```bash
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The test suite covers repository initialization, file staging, checkpoint persistence, commit history, and error handling.

GitHub Actions runs the tests on Windows and Ubuntu to verify cross-platform compatibility.

## Limitations

MiniGit is an educational implementation of basic version control functionality. Features such as status, branching, merging, checkout and remote repositories were outside the scope of this project.

Unlike Git, MiniGit stores complete snapshots in numbered `.commit` files. It does not implement Git's object storage format or automatic recovery from interrupted commits.