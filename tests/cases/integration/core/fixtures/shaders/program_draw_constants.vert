#version 450

layout(location = 0) in vec3 position;

layout(push_constant, std430) uniform DrawConstants
{
    layout(offset = 0) mat4 modelMatrix;
    layout(offset = 64) mat3x4 normalColumns;
    layout(offset = 112) vec4 tint;
} drawConstants;

void main()
{
    gl_Position = drawConstants.modelMatrix * vec4(position, 1.0) + drawConstants.normalColumns[0] +
                  drawConstants.tint;
}
