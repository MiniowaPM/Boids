#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <iostream>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <shader.hpp>
#include <boid.hpp>

void APIENTRY glDebugCallback(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const GLchar *message, const void *userParam)
{
    std::cerr << "OpenGL Debug Message: " << message << std::endl;
}

int NUM_BOID = 50;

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

    std::vector<GLuint> shaderIds = shader::compileRenderShader(vertexShaderString, fragmentShaderString);

    GLuint programId = shader::linkProgram(shaderIds);

    if (programId == 0)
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

    std::mt19937 rng(std::random_device{}());
    std::vector<Boid> boids;
    boids.reserve(NUM_BOID);
    for (int i = 0; i < NUM_BOID; i++)
    {
        boids.push_back(Boid::randomizeBoid(rng, 10, fbWidth, fbHeight));
    }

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

    while (!glfwWindowShouldClose(window))
    {
        glClear(GL_COLOR_BUFFER_BIT);

        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        {
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        }

        glfwGetFramebufferSize(window, &fbWidth, &fbHeight);

        if (fbWidth > 0 && fbHeight > 0)
        {
            glm::mat4 projection = glm::ortho(0.0f, static_cast<float>(fbWidth), 0.0f, static_cast<float>(fbHeight));

            glUseProgram(programId);

            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ssbo[readIdx]);

            glUniformMatrix4fv(projectionId, 1, GL_FALSE, glm::value_ptr(projection));
            glUniform1f(boidSizeId, 10.0f);
            glUniform3f(boidColorId, 0.22f, 0.74f, 0.97f);

            glBindVertexArray(vao);
            glDrawArraysInstanced(GL_TRIANGLES, 0, 3, static_cast<GLsizei>(NUM_BOID));
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vbo);
    glDeleteBuffers(2, ssbo);
    glDeleteProgram(programId);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}