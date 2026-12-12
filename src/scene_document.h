#pragma once

#include <filesystem>
#include <string>

namespace lior {

bool readSceneFile(const std::filesystem::path& path, std::string& json, std::string& error);
bool writeSceneFile(const std::filesystem::path& path, const std::string& json, std::string& error);

}
