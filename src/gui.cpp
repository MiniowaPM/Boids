#include <gui.hpp>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h> 
#include <glm/gtc/type_ptr.hpp>

int Gui::init(GLFWwindow* window){
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    if (!ImGui_ImplGlfw_InitForOpenGL(window, true)){
        return -1;
    }
    if (!ImGui_ImplOpenGL3_Init("#version 430")){
        return -1;
    }
    return 0;
};

void Gui::beginFrame(){
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
}

void Gui::drawControlPanel(SimParams& params, AppState& state, int fps, int numBoids, int fbWidth, int fbHeight){
    if (!ImGui::Begin("BoidsGPU Control")) {
        ImGui::End();
        return;
    }

    ImGui::SeparatorText("App parameters");
    ImGui::Text("Boids count: %d", numBoids);
    ImGui::Text("Frames per Second: %d", fps);
    ImGui::Text("Window resolution: %d x %d", fbWidth, fbHeight);
    const char* isPausedText = state.isPaused ? "PAUSED" : "RUNNING";
    ImGui::SeparatorText("Status");
    ImGui::Text("State: %s", isPausedText);
    if (ImGui::Button(isPausedText)){
        state.isPaused = ! state.isPaused;
        state.titleDirty = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset")){
        state.resetRequested = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Default")){
        params = SimParams{};
    }

    ImGui::SeparatorText("Algorithm settings");
    ImGui::SliderFloat("Visual Range", &params.visualRange, 10.0f, 200.0f);
    ImGui::SliderFloat("Protected Range", &params.protectedRange, 5.0f, 100.0f);
    ImGui::SliderFloat("Separation Weight", &params.separationWeight, 0.0f, 5.0f);
    ImGui::SliderFloat("Alignment Weight", &params.alignmentWeight, 0.0f, 5.0f);
    ImGui::SliderFloat("Cohesion Weight", &params.cohesionWeight, 0.0f, 5.0f);

    ImGui::SeparatorText("Physics settings");
    ImGui::SliderFloat("Min Speed", &params.minSpeed, 10.0f, 500.0f);
    ImGui::SliderFloat("Max Speed", &params.maxSpeed, 20.0f, 600.0f);
    ImGui::SliderFloat("Max Steering Force", &params.maxSteeringForce, 20.0f, 1000.0f);
    ImGui::SliderFloat("Initial Speed (on Reset)", &params.initialSpeed, 10.0f, 500.0f);

    ImGui::SeparatorText("Visual settings");
    ImGui::SliderFloat("Boid Size", &params.boidSize, 1.0f, 20.0f);
    ImGui::ColorEdit3("Boid Color", glm::value_ptr(params.boidColor));
    
    ImGui::End();
}

void Gui::endFrame(bool renderDrawData){
    ImGui::Render();
    if (renderDrawData == true){
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }
}

void Gui::shutdown(){
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}