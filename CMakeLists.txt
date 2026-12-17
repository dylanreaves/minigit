cmake_minimum_required(VERSION 3.20)
project(MiniGitWeek1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(minigit_paths 
    src/PathLab.cpp
    src/RepositoryPaths.cpp
    src/FileSystem.cpp
    src/MiniGitRepository.cpp
    src/CommandLineApp.cpp
    src/IndexTable.cpp
    src/CommitStore.cpp
    src/Checkpoint.cpp
)

target_include_directories(minigit_paths PUBLIC include)

add_executable(minigit src/main.cpp)
target_link_libraries(minigit PRIVATE minigit_paths)

include(CTest)

if(BUILD_TESTING)
    add_executable(path_lab_tests tests/PathLabTests.cpp)
    target_link_libraries(path_lab_tests PRIVATE minigit_paths)
    add_test(NAME path_lab_tests COMMAND path_lab_tests)

    add_executable(repository_paths_tests tests/RepositoryPathsTests.cpp)
    target_link_libraries(repository_paths_tests PRIVATE minigit_paths)
    add_test(NAME repository_paths_tests COMMAND repository_paths_tests)

    add_executable(file_system_tests tests/FileSystemTests.cpp)
    target_link_libraries(file_system_tests PRIVATE minigit_paths)
    add_test(NAME file_system_tests COMMAND file_system_tests)

    add_executable(integration_tests tests/InitIntegrationTests.cpp)
    target_link_libraries(integration_tests PRIVATE minigit_paths)
    add_test(NAME integration_tests COMMAND integration_tests)

    add_executable(minigit_repository_tests tests/MiniGitRepositoryTests.cpp)
    target_link_libraries(minigit_repository_tests PRIVATE minigit_paths)
    add_test(NAME minigit_repository_tests COMMAND minigit_repository_tests)

    add_executable(command_line_tests tests/CommandLineTests.cpp)
    target_link_libraries(command_line_tests PRIVATE minigit_paths)
    add_test(NAME command_line_tests COMMAND command_line_tests)

    add_executable(index_table_tests tests/IndexTableTests.cpp)
    target_link_libraries(index_table_tests PRIVATE minigit_paths)
    add_test(NAME index_table_tests COMMAND index_table_tests)

    add_executable(checkpoint_tests tests/CheckpointTests.cpp)
    target_link_libraries(checkpoint_tests PRIVATE minigit_paths)
    add_test(NAME checkpoint_tests COMMAND checkpoint_tests)

    add_executable(add_integration_tests tests/AddIntegrationTests.cpp)
    add_test(NAME add_integration_tests COMMAND add_integration_tests $<TARGET_FILE:minigit>)

    add_executable(commit_integration_tests tests/CommitIntegrationTests.cpp)
    target_link_libraries(commit_integration_tests PRIVATE minigit_paths)
    add_test(NAME commit_integration_tests COMMAND commit_integration_tests $<TARGET_FILE:minigit>)

    add_executable(commit_store_tests tests/CommitStoreTests.cpp)
    target_link_libraries(commit_store_tests PRIVATE minigit_paths)
    add_test(NAME commit_store_tests COMMAND commit_store_tests)
endif()



