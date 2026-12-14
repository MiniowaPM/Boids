#include "shader.hpp"

#include <fstream>
#include <sstream>
#include <iostream>

std::string shader::loadShaderSource(const std::string &filePath)
{
    std::ifstream shaderFile(filePath);
    if (!shaderFile.is_open())
    {
        std::cerr << "Failed to open shader file: " << filePath << std::endl;
        return "";
    }

    std::stringstream buffer;
    buffer << shaderFile.rdbuf();
    shaderFile.close();

    return buffer.str();
}

std::vector<GLuint> shader::compileRenderShader(const std::string &vertexSource, const std::string &fragmentSource)
{
    GLuint vertexShaderId = glCreateShader(GL_VERTEX_SHADER);
    const char *vertexCStr = vertexSource.c_str();
    glShaderSource(vertexShaderId, 1, &vertexCStr, nullptr);
    glCompileShader(vertexShaderId);

    GLuint fragmentShaderId = glCreateShader(GL_FRAGMENT_SHADER);
    const char *fragmentCStr = fragmentSource.c_str();
    glShaderSource(fragmentShaderId, 1, &fragmentCStr, nullptr);
    glCompileShader(fragmentShaderId);

    GLint success;
    glGetShaderiv(vertexShaderId, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        char infoLog[512];
        glGetShaderInfoLog(vertexShaderId, 512, nullptr, infoLog);
        glDeleteShader(fragmentShaderId);
        glDeleteShader(vertexShaderId);
        std::cerr << "Error compiling vertex shader: " << infoLog << std::endl;
        return {};
    }

    glGetShaderiv(fragmentShaderId, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        char infoLog[512];
        glGetShaderInfoLog(fragmentShaderId, 512, nullptr, infoLog);
        glDeleteShader(fragmentShaderId);
        glDeleteShader(vertexShaderId);
        std::cerr << "Error compiling fragment shader: " << infoLog << std::endl;
        return {};
    }

    return {vertexShaderId, fragmentShaderId};
}

GLuint shader::compileComputeShader(const std::string &computeSource)
{
    GLuint computeShaderId = glCreateShader(GL_COMPUTE_SHADER);
    const char *computeCStr = computeSource.c_str();
    glShaderSource(computeShaderId, 1, &computeCStr, nullptr);
    glCompileShader(computeShaderId);

    GLint success;
    glGetShaderiv(computeShaderId, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        char infoLog[512];
        glGetShaderInfoLog(computeShaderId, 512, nullptr, infoLog);
        glDeleteShader(computeShaderId);
        std::cerr << "Error compiling compute shader: " << infoLog << std::endl;
        return 0;
    }

    return computeShaderId;
}

GLuint shader::linkProgram(const std::vector<GLuint> &shaderIds)
{
    if (shaderIds.empty())
    {
        std::cerr << "No shaders provided for linking." << std::endl;
        return 0;
    }

    GLuint programId = glCreateProgram();

    for (GLuint shaderId : shaderIds)
    {
        if (shaderId == 0)
        {
            std::cerr << "Invalid shader ID provided for linking." << std::endl;
            glDeleteProgram(programId);
            return 0;
        }

        glAttachShader(programId, shaderId);
    }
    glLinkProgram(programId);

    GLint success;
    glGetProgramiv(programId, GL_LINK_STATUS, &success);
    if (!success)
    {
        char infoLog[512];
        glGetProgramInfoLog(programId, 512, nullptr, infoLog);
        glDeleteProgram(programId);
        std::cerr << "Error linking shader program: " << infoLog << std::endl;
        return 0;
    }

    for (GLuint shaderId : shaderIds)
    {
        glDetachShader(programId, shaderId);
        glDeleteShader(shaderId);
    }

    return programId;
}