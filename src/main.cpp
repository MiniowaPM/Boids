#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <iostream>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <shader.hpp>
#include <boid.hpp>
#include <utility>
#include <sim_params.hpp>
#include <app_state.hpp>
#include <gui.hpp>

void APIENTRY glDebugCallback(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const GLchar *message, const void *userParam)
{
    std::cerr << "OpenGL Debug Message: " << message << std::endl;
}

int NUM_BOID = 10000;

void fillRandomBoids(std::vector<Boid> &boids, std::mt19937 &rng, float initialSpeed, int fbWidth, int fbHeight)
{
    boids.reserve(NUM_BOID);
    boids.clear();
    for (int i = 0; i < NUM_BOID; i++)
    {
        boids.push_back(Boid::randomizeBoid(rng, initialSpeed, fbWidth, fbHeight));
    }
}

int main()
{
    glfwSetErrorCallback([](int error, const char *description)
                         { std::cerr << "GLFW Error (" << error << "): " << description << std::endl; });

    if (!glfwInit())
    {
        return -1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);
    glfwWindowHint(GLFW_SAMPLES, 4);

    GLFWwindow *window = glfwCreateWindow(800, 600, "Boids", nullptr, nullptr);

    if (window == nullptr)
    {
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        std::cerr << "Failed to initialize GLAD" << std::endl;
        glfwTerminate();
        return -1;
    }

    glEnable(GL_DEBUG_OUTPUT);
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    glEnable(GL_MULTISAMPLE);

    glDebugMessageCallback(glDebugCallback, nullptr);

    std::cout << "OpenGL Version: " << reinterpret_cast<const char *>(glGetString(GL_VERSION)) << std::endl;
    std::cout << "OpenGL Renderer: " << reinterpret_cast<const char *>(glGetString(GL_RENDERER)) << std::endl;

    int fbWidth, fbHeight;
    glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
    glViewport(0, 0, fbWidth, fbHeight);
    glfwSetFramebufferSizeCallback(window, [](GLFWwindow *window, int width, int height)
                                   { glViewport(0, 0, width, height); });

    glClearColor(0.06f, 0.09f, 0.15f, 1.0f);

    std::string vertexShaderString = shader::loadShaderSource(std::string(SHADER_DIR) + "/boid.vert");
    std::string fragmentShaderString = shader::loadShaderSource(std::string(SHADER_DIR) + "/boid.frag");
    std::string computeShaderString = shader::loadShaderSource(std::string(SHADER_DIR) + "/boid.comp");

    std::vector<GLuint> shaderIds = shader::compileRenderShader(vertexShaderString, fragmentShaderString);
    GLuint computeShaderId = shader::compileComputeShader(computeShaderString);

    GLuint programId = shader::linkProgram(shaderIds);
    GLuint computeProgramId = shader::linkProgram({computeShaderId});

    if (programId == 0 || computeProgramId == 0)
    {
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    float vertices[6] = {1.0f, 0.0f, -0.6f, 0.5f, -0.6f, -0.5f};

    GLuint vao = 0;
    GLuint vbo = 0;

    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);

    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void *)0);

    glEnableVertexAttribArray(0);

    GLint projectionId = glGetUniformLocation(programId, "projection");
    GLint boidSizeId = glGetUniformLocation(programId, "boidSize");
    GLint boidColorId = glGetUniformLocation(programId, "boidColor");
    GLint deltaTimeId = glGetUniformLocation(computeProgramId, "deltaTime");
    GLint worldSizeId = glGetUniformLocation(computeProgramId, "worldSize");
    GLint numBoidsId = glGetUniformLocation(computeProgramId, "numBoids");
    GLint visualRangeId = glGetUniformLocation(computeProgramId, "visualRange");
    GLint protectedRangeId = glGetUniformLocation(computeProgramId, "protectedRange");
    GLint separationWeightId = glGetUniformLocation(computeProgramId, "separationWeight");
    GLint alignmentWeightId = glGetUniformLocation(computeProgramId, "alignmentWeight");
    GLint cohesionWeightId = glGetUniformLocation(computeProgramId, "cohesionWeight");
    GLint minSpeedId = glGetUniformLocation(computeProgramId, "minSpeed");
    GLint maxSpeedId = glGetUniformLocation(computeProgramId, "maxSpeed");
    GLint maxSteeringForceId = glGetUniformLocation(computeProgramId, "maxSteeringForce");

    std::mt19937 rng(std::random_device{}());
    std::vector<Boid> boids;
    SimParams params;

    fillRandomBoids(boids, rng, params.initialSpeed, fbWidth, fbHeight);

    GLuint ssbo[2] = {0, 0};
    int readIdx = 0;
    int writeIdx = 1;

    glGenBuffers(2, ssbo);
    GLsizeiptr bufferSize = sizeof(Boid) * boids.size();

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssbo[0]);
    glBufferData(GL_SHADER_STORAGE_BUFFER, bufferSize, boids.data(), GL_DYNAMIC_COPY);

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssbo[1]);
    glBufferData(GL_SHADER_STORAGE_BUFFER, bufferSize, nullptr, GL_DYNAMIC_COPY);

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

    AppState appState;

    double lastTime = glfwGetTime();
    int frameCount = 0;
    double fpsLastTime = lastTime;
    int fps = 0;

    glfwSetWindowUserPointer(window, &appState);
    glfwSetKeyCallback(window, [](GLFWwindow *window, int key, int scancode, int action, int mods)
                       {
        auto* state = static_cast<AppState *>(glfwGetWindowUserPointer(window));
        if (!state || action != GLFW_PRESS) {
            return;
        }
        if (key == GLFW_KEY_ESCAPE)
        {
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        }
        if (key == GLFW_KEY_SPACE)
        {
            state->isPaused = !state->isPaused;
            state->titleDirty = true;
        }
        if (key == GLFW_KEY_R)
        {
            state->resetRequested = true; 
        } });

        if (Gui::init(window) != 0){
            return -1;
        };

    while (!glfwWindowShouldClose(window))
    {
        double currentTime = glfwGetTime();

        frameCount++;

        if (currentTime - fpsLastTime >= 0.5)
        {
            appState.titleDirty = true;
            fps = static_cast<int>(frameCount / (currentTime - fpsLastTime));
            frameCount = 0;
            fpsLastTime = currentTime;
        }
        if (appState.titleDirty)
        {
            std::string title = "BoidsGPU | " + std::to_string(NUM_BOID) + " boids";

            if (appState.isPaused)
            {
                title += " | PAUSED";
            }
            else
            {
                title += (" | " + std::to_string(fps) + " FPS");
            }
            glfwSetWindowTitle(window, title.c_str());
            appState.titleDirty = false;
        }
        float deltaTime = static_cast<float>(currentTime - lastTime);
        if (deltaTime > 0.05f)
            deltaTime = 0.05f;

        glClear(GL_COLOR_BUFFER_BIT);

        glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
        Gui::beginFrame();
        Gui::drawControlPanel(params, appState, fps, NUM_BOID, fbWidth, fbHeight);

        if (fbWidth > 0 && fbHeight > 0)
        {
            glm::mat4 projection = glm::ortho(0.0f, static_cast<float>(fbWidth), 0.0f, static_cast<float>(fbHeight));

            if (appState.resetRequested)
            {
                fillRandomBoids(boids, rng, params.initialSpeed, fbWidth, fbHeight);

                glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssbo[readIdx]);
                glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, bufferSize, boids.data());
                glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
                appState.resetRequested = false;
            }

            // Compute Shader config
            if (!appState.isPaused)
            {
                glUseProgram(computeProgramId);
                glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ssbo[readIdx]);
                glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, ssbo[writeIdx]);
                glUniform1f(deltaTimeId, deltaTime);
                glUniform2f(worldSizeId, static_cast<float>(fbWidth), static_cast<float>(fbHeight));
                glUniform1ui(numBoidsId, static_cast<GLuint>(NUM_BOID));
                glUniform1f(visualRangeId, static_cast<float>(params.visualRange));
                glUniform1f(protectedRangeId, static_cast<float>(params.protectedRange));
                glUniform1f(separationWeightId, static_cast<float>(params.separationWeight));
                glUniform1f(alignmentWeightId, static_cast<float>(params.alignmentWeight));
                glUniform1f(cohesionWeightId, static_cast<float>(params.cohesionWeight));
                glUniform1f(minSpeedId, static_cast<float>(params.minSpeed));
                glUniform1f(maxSpeedId, static_cast<float>(params.maxSpeed));
                glUniform1f(maxSteeringForceId, static_cast<float>(params.maxSteeringForce));

                GLuint numGroups = (static_cast<GLuint>(NUM_BOID) + 255) / 256;
                glDispatchCompute(numGroups, 1, 1);
                glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
                std::swap(readIdx, writeIdx);
            }

            // Vertex & Fragment Shader Config
            glUseProgram(programId);
            glUniformMatrix4fv(projectionId, 1, GL_FALSE, glm::value_ptr(projection));
            glUniform1f(boidSizeId, params.boidSize);
            glUniform3f(boidColorId, params.boidColor.x, params.boidColor.y, params.boidColor.z);

            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ssbo[readIdx]);

            glBindVertexArray(vao);
            glDrawArraysInstanced(GL_TRIANGLES, 0, 3, static_cast<GLsizei>(NUM_BOID));
                    }

        lastTime = currentTime;

        Gui::endFrame(fbWidth > 0 && fbHeight > 0);
        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    Gui::shutdown();
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vbo);
    glDeleteBuffers(2, ssbo);
    glDeleteProgram(programId);
    glDeleteProgram(computeProgramId);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}