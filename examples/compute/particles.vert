#version 450

struct Particle
{
    vec4 positionAndSize;
    vec4 velocityAndAge;
    vec4 initialVelocityAndLife;
};

layout(set = 2, binding = 0, std430) readonly buffer ParticleStateBuffer
{
    Particle particles[];
}

particleBuffer;

layout(set = 2, binding = 1, std140) uniform DrawParameters
{
    float aspectRatio;
}

drawParameters;

layout(set = 0, binding = 0) uniform FrameData
{
    mat4 viewProjection;
}

frameData;

layout(push_constant) uniform DrawData
{
    mat4 modelMatrix;
    mat3x4 normalColumns;
    vec4 tint;
}

drawData;

layout(location = 0) out vec3 particleColor;
layout(location = 1) out vec2 particleCoordinates;
layout(location = 2) out float particleAge;

const vec2 corners[6] =
    vec2[6](vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, 1.0));

void main()
{
    const Particle particle = particleBuffer.particles[gl_InstanceIndex];
    vec4 clipPosition = frameData.viewProjection * vec4(particle.positionAndSize.xyz, 1.0);
    const vec2 particleSize = vec2(particle.positionAndSize.w / drawParameters.aspectRatio, particle.positionAndSize.w);
    clipPosition.xy += corners[gl_VertexIndex] * particleSize * clipPosition.w;
    gl_Position = clipPosition;
    particleColor = drawData.tint.rgb;
    particleCoordinates = corners[gl_VertexIndex];
    particleAge = clamp(particle.velocityAndAge.w / particle.initialVelocityAndLife.w, 0.0, 1.0);
}
