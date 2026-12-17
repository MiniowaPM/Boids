#pragma once
#include <sim_params.hpp>
#include <app_state.hpp>

typedef struct GLFWwindow GLFWwindow;

class Gui {
public:
    int static init(GLFWwindow* window);
    void static beginFrame();
    void static drawControlPanel(SimParams& params, AppState& state, int fps, int numBoids, int fbWidth, int fbHeight);
    void static endFrame(bool renderDrawData);
    void static shutdown();
};