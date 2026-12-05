#version 450

struct Particle
{
    vec4 positionAndSize;
    vec4 velocityAndAge;
    vec4 color;
    vec4 initialVelocityAndLife;
};

layout(set = 2, binding = 0, std430) readonly buffer ParticleStateBuffer
{
    Particle particles[];
}

particleBuffer;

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

const vec2 corners[6] =
    vec2[6](vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, 1.0));

void main()
{
    const Particle particle = particleBuffer.particles[gl_InstanceIndex];
    vec4 clipPosition = frameData.viewProjection * vec4(particle.positionAndSize.xyz, 1.0);
    clipPosition.xy += corners[gl_VertexIndex] * particle.positionAndSize.w * clipPosition.w;
    gl_Position = clipPosition;
    particleColor = particle.color.rgb * drawData.tint.rgb;
}
