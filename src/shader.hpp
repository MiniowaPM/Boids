#pragma once

#include <string>
#include <vector>
#include <glad/glad.h>

class shader
{
public:
    std::string static loadShaderSource(const std::string &filePath);
    std::vector<GLuint> static compileRenderShader(const std::string &vertexSource, const std::string &fragmentSource);
    GLuint static compileComputeShader(const std::string &computeSource);
    GLuint static linkProgram(const std::vector<GLuint> &shaderIds);
};