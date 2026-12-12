#include "scene_document.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
static void require(bool b, const char* s) { if(!b) throw std::runtime_error(s); }
int main() {
  auto dir=std::filesystem::temp_directory_path()/"lior-document-regression";
  std::filesystem::create_directories(dir);
  auto file=dir/"scene.json";
  std::string data,error;
  require(lior::writeSceneFile(file,R"({"entities":[]})",error),"initial save failed");
  require(lior::writeSceneFile(file,R"({"entities":[{"name":"updated"}]})",error),"replace failed");
  require(lior::readSceneFile(file,data,error),"read failed");
  require(data.find("updated")!=std::string::npos,"replacement was not preserved");
  require(!lior::readSceneFile(dir/"missing.json",data,error),"missing file accepted");
  std::ofstream(dir/"empty.json").close();
  require(!lior::readSceneFile(dir/"empty.json",data,error),"empty file accepted");
  require(!lior::writeSceneFile(dir/"absent"/"scene.json","{}",error),"invalid parent accepted");
  std::filesystem::remove(file); std::filesystem::remove(dir/"empty.json");
  std::cout<<"Save, replacement, missing/empty input and failed-write checks passed\n";
}
