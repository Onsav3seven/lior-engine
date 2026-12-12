#include "scene_document.h"

#include <array>
#include <fstream>
#include <iterator>
#include <windows.h>

namespace lior {

bool readSceneFile(const std::filesystem::path& path, std::string& json, std::string& error) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        error = "Nao foi possivel abrir o arquivo de cena.";
        return false;
    }
    json.assign(std::istreambuf_iterator<char>(input), {});
    if (input.bad() || json.empty()) {
        error = "O arquivo de cena esta vazio ou nao pode ser lido.";
        return false;
    }
    return true;
}

bool writeSceneFile(const std::filesystem::path& path, const std::string& json, std::string& error) {
    std::array<wchar_t, MAX_PATH> temp{};
    const auto parent = path.has_parent_path() ? path.parent_path() : std::filesystem::path(L".");
    if (!GetTempFileNameW(parent.c_str(), L"LIO", 0, temp.data())) {
        error = "Nao foi possivel criar um arquivo temporario na pasta da cena.";
        return false;
    }
    std::ofstream output(std::filesystem::path(temp.data()), std::ios::binary);
    output << json << '\n';
    output.close();
    const bool saved = output && MoveFileExW(temp.data(), path.c_str(),
                                             MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!saved) {
        DeleteFileW(temp.data());
        error = "Nao foi possivel salvar a cena. Confira a pasta e as permissoes.";
    }
    return saved;
}

}
