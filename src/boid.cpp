#include <boid.hpp>
#include <glm/gtc/constants.hpp>
#include <cmath>

Boid::Boid(glm::vec2 position, glm::vec2 velocity)
{
    this->position = position;
    this->velocity = velocity;
}

Boid Boid::randomizeBoid(std::mt19937 &rng, float initialSpeed, int fbWidth, int fbHeight)
{
    glm::vec2 position;
    glm::vec2 velocity;

    std::uniform_real_distribution<float> positionX(0, static_cast<float>(fbWidth));
    std::uniform_real_distribution<float> positionY(0, static_cast<float>(fbHeight));

    std::uniform_real_distribution<float> velocityUniform(0, glm::two_pi<float>());

    float angle = velocityUniform(rng);

    velocity.x = cos(angle) * initialSpeed;
    velocity.y = sin(angle) * initialSpeed;

    position.x = positionX(rng);
    position.y = positionY(rng);

    return Boid(position, velocity);
}
