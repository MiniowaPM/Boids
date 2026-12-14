#version 430 core

layout(location = 0) in vec2 position;

uniform mat4 projection;
uniform vec2 boidPosition;
uniform float boidSize;

void main()
{
    vec2 scaledPosition = position * boidSize;
    vec2 finalPosition = scaledPosition + boidPosition;
    gl_Position = projection * vec4(finalPosition, 0.0, 1.0);
}