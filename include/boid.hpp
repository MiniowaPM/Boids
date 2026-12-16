#pragma once

#include <glm/glm.hpp>
#include <random>

struct Boid
{
public:
    glm::vec2 position;
    glm::vec2 velocity;

    Boid(glm::vec2 position, glm::vec2 velocity);
    static Boid randomizeBoid(std::mt19937 &rng, float initialSpeed, int fbWidth, int fbHeight);
};

static_assert(sizeof(Boid) == 16);
