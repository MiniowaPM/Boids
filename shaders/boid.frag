#version 430 core

layout(location = 0) out vec4 FragColor;

uniform vec3 boidColor;

void main(){
    FragColor = vec4(boidColor, 1.0);
}