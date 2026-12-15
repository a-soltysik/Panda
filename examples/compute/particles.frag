#version 450

layout(location = 0) in vec3 particleColor;
layout(location = 1) in vec2 particleCoordinates;
layout(location = 2) in float particleAge;
layout(location = 0) out vec4 fragmentColor;

void main()
{
    const float radius = length(particleCoordinates);
    if (radius > 1.0)
    {
        discard;
    }
    const vec3 cool = vec3(0.08, 0.68, 1.0);
    const vec3 warm = vec3(1.0, 0.3, 0.11);
    const vec3 edgeLight = mix(vec3(0.58), vec3(1.0), 1.0 - smoothstep(0.78, 1.0, radius));
    fragmentColor = vec4(mix(cool, warm, particleAge) * particleColor * edgeLight, 1.0);
}
