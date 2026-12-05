#version 450

layout(set = 2, binding = 0, std430) readonly buffer ComputeResult
{
    vec4 color;
} computeResult;

layout(location = 0) out vec4 fragmentColor;

void main()
{
    fragmentColor = computeResult.color;
}
