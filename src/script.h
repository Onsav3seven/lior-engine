#pragma once
// Scripts Lua das entidades — executados durante o Play.
// Arquivos ficam em scripts/ (ao lado do .exe). API simples:
//   function onStart(e) end          -- uma vez ao iniciar o Play
//   function onUpdate(e, dt) end     -- a cada frame
//   function onStop(e) end           -- ao parar o Play
//   e.pos.x / e.rot.y / e.scl / e.color / e.vars / e.name / e.fov
//   print(msg)  time()  find("Nome")  input.down("w")  input.pressed("space")
#include <string>
#include <vector>

namespace lior {

class Scene;

namespace script {

// Ciclo de vida (ligado ao Play/Stop do editor)
bool start(Scene& scene, std::string* err);
void update(Scene& scene, float dt);
void stop(Scene& scene);
bool active();
void setPointerInput(float dx, float dy, bool fire);
const std::string& hudText();
float shotFlash();

// Arquivos (usados pelo painel Scripts e pelo Inspector; nao exigem Play)
std::string scriptsDirectory();                       // cria a pasta se nao existir
std::vector<std::string> listScripts();               // nomes .lua ordenados
std::string readScript(const std::string& name, std::string* err);
bool writeScript(const std::string& name, const std::string& content, std::string* err);
bool deleteScript(const std::string& name);
// Cria arquivo com o modelo de script. Retorna o nome criado ("" + err em falha).
std::string newScript(const std::string& name, std::string* err);

} // namespace script
} // namespace lior
