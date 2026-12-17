#pragma once
#include <glm/glm.hpp>

struct SimParams
{
public:
    float visualRange = 65.0f;
    float protectedRange = 22.0f;
    float separationWeight = 1.6f;
    float alignmentWeight = 1.1f;
    float cohesionWeight = 1.0f;
    float minSpeed = 120.0f;
    float maxSpeed = 240.0f;
    float maxSteeringForce = 260.0f;
    float boidSize = 6.0f;
    glm::vec3 boidColor = glm::vec3(0.22f, 0.74f, 0.97f);
    float initialSpeed = 180.0f;
};