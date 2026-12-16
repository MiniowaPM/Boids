#version 430 core

layout(location = 0) in vec2 position;

struct Boid {
    vec2 position;
    vec2 velocity;
};

uniform mat4 projection;
uniform float boidSize;
layout(std430, binding = 0) readonly buffer BoidsBuffer { Boid boids[]; };

void main()
{
    Boid b = boids[gl_InstanceID];
    float speed = length(b.velocity);
    vec2 dir = vec2(1.0, 0.0);

    if (speed > 0.0001){
        dir = b.velocity / speed;
    }
    
    vec2 scaledPosition = position * boidSize;
    vec2 rotatedPosition = vec2(scaledPosition.x * dir.x - scaledPosition.y * dir.y, scaledPosition.x * dir.y + scaledPosition.y * dir.x);
    vec2 finalPosition = rotatedPosition + b.position;
    gl_Position = projection * vec4(finalPosition, 0.0, 1.0);
}