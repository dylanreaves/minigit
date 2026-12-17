# MiniGit Storage Format

This document describes how MiniGit stores repository metadata, staged files, and commit history.

## Repository Structure

Running `minigit init` creates the following structure:

```text
.minigit/
├── HEAD
├── index
├── Stage/
└── commits/
    ├── 1.commit
    └── 2.commit
```

| Path | Purpose |
|---|---|
| `HEAD` | Stores the latest commit ID (`0` if no commits exist). |
| `index` | Lists staged file paths, one per line. |
| `Stage/` | Stores copies of staged files, including nested paths. |
| `commits/` | Stores saved checkpoints as numbered `.commit` files. |

## Checkpoint Format

Each commit is stored in a single file named `<id>.commit`.

The file contains the following information, in order:

1. Commit ID
2. Parent commit ID
3. Commit message
4. Timestamp
5. Number of staged paths and their names
6. Number of files in the complete snapshot, followed by their paths and contents

Strings are serialized using C++ `std::quoted`. File contents are stored within the checkpoint rather than as separate files.

Each checkpoint contains a **complete snapshot**, preserving previously committed files alongside newly staged changes.

Commit IDs start at `1` and increase based on `HEAD`. Timestamps use local time in `YYYY-MM-DD HH:MM:SS` format.

## Command Behavior

- **`init`** creates the metadata directories, initializes `HEAD` to `0`, and creates an empty `index`.
- **`add <file>`** copies the file into `Stage/` and records its relative path in `index`.
- **`commit -m "<message>"`** saves a complete checkpoint, updates `HEAD`, clears the staging index, and removes committed staged copies.
- **`log`** reads `HEAD` and follows parent commit IDs to display history from newest to oldest.

Working-tree files are not modified by these commands.

## Limitations

MiniGit is a simplified local version control system. It does not support branching, merging, checkout, or remote repositories.

Checkpoints use individual `.commit` files rather than Git's object storage format. Commit operations are not atomic, and automatic recovery from interrupted writes is not implemented.

## Implementation

The storage logic is implemented in `RepositoryPaths`, `IndexTable`, `Checkpoint`, `CommitStore`, and `MiniGitRepository`.

Automated tests verify checkpoint persistence, complete snapshots, and command integration.