#pragma once

#include "camera.h"
#include "scene.h"
#include "window.h"

namespace lior {

class ArenaPlayer {
public:
    Scene scene;
    Camera camera;
    std::string title;
    void init();
    void update(const Window& window, float dt);
    void draw(unsigned long long texture);

private:
    bool captured = false;
    int totalCollect = 0;
    int collected = 0;
    int gameCamera = -1;
    void syncCamera(const Entity& entity);
};

} // namespace lior
