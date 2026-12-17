
#pragma once

#include <string>
#include <vector>
#include <unordered_map>

namespace minigit {

struct Checkpoint {
    std::string id;
    std::string parentId;
    std::string message;
    std::string time;
    std::vector<std::string> index;
    std::unordered_map<std::string, std::string> files;
};

}
