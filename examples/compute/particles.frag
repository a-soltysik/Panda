#version 450

layout(location = 0) in vec3 particleColor;
layout(location = 0) out vec4 fragmentColor;

void main()
{
    fragmentColor = vec4(particleColor, 1.0);
}
