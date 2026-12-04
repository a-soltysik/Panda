#version 450
#extension GL_GOOGLE_include_directive : require

#include "ShaderInterface.inc"

layout(constant_id = 1) const uint alphaMode = 0u;

layout(set = 0, binding = 0) uniform FrameData
{
    mat4 viewProjection;
    vec4 cameraPosition;
    vec4 ambient;
    uvec4 lightInfo;
    mat4 inverseViewProjection;
    vec4 environment;
} frameData;

layout(set = 0, binding = 1) uniform sampler2DArray shadowMap;
#ifdef HAS_ENVIRONMENT
layout(set = 0, binding = 6) uniform samplerCube
    diffuseIrradianceMap;
layout(set = 0, binding = 7) uniform samplerCube
    specularRadianceMap;
layout(set = 0, binding = 9, std430) readonly buffer BrdfLookup
{
    vec2 values[];
} brdfLookup;
layout(set = 0, binding = 10) uniform sampler2D environmentDepthMap;
#endif
layout(set = 1, binding = 0) uniform sampler2D baseColorMap;
layout(set = 1, binding = 1) uniform sampler2D
    metallicRoughnessMap;
layout(set = 1, binding = 2) uniform sampler2D emissiveMap;
layout(set = 1, binding = 4) uniform sampler2D occlusionMap;
#ifdef HAS_NORMAL_MAP
layout(set = 1, binding = 3) uniform sampler2D normalMap;
#endif
struct MaterialRecord
{
    float metallic;
    float roughness;
    uint isLit;
    uint renderFace;
    float alphaCutoff;
    uint hasBaseColorTexture;
    uint hasMetallicRoughnessTexture;
    uint hasEmissiveTexture;
    vec4 emissiveAndNormalScale;
    uint hasOcclusionTexture;
    float occlusionStrength;
    uint depthTest;
    uint padding;
};

layout(set = 0, binding = 2, std430) readonly buffer MaterialData
{
    MaterialRecord records[];
} materialData;

struct LightRecord
{
    vec4 positionRange;
    vec4 directionOuterConeCos;
    vec4 colorIntensity;
    float innerConeCos;
    uint type;
    uint shadowViewIndex;
    uint shadowViewCount;
};

layout(set = 0, binding = 3, std430) readonly buffer LightData
{
    LightRecord records[];
} lightData;

struct ShadowRecord
{
    mat4 viewProjection;
    vec4 atlasScaleBias;
    vec4 shadowParameters;
};

layout(set = 0, binding = 4, std430) readonly buffer ShadowData
{
    ShadowRecord records[];
} shadowData;

layout(location = 0) in vec3 worldPosition;
layout(location = 1) in vec3 worldNormal;
layout(location = 2) in vec4 baseColor;
layout(location = 3) flat in uint materialIndex;
layout(location = 4) in vec2 textureCoordinates;
#ifdef HAS_NORMAL_MAP
layout(location = 5) in vec4 worldTangent;
#endif
layout(location = 0) out vec4 fragmentColor;

const float pi = 3.14159265359;
const vec3 dielectricF0 = vec3(0.04);

float distributionGgx(float normalHalf, float alphaSquared)
{
    const float denominator = (normalHalf * normalHalf * (alphaSquared - 1.0)) + 1.0;
    return alphaSquared / (pi * denominator * denominator);
}

float geometrySchlick(float normalDirection, float k)
{
    return normalDirection / ((normalDirection * (1.0 - k)) + k);
}

vec3 fresnelSchlick(float viewHalf, vec3 f0)
{
    return f0 + ((1.0 - f0) * pow(1.0 - viewHalf, 5.0));
}

uint pointShadowFace(vec3 directionFromLight)
{
    const vec3 absoluteDirection = abs(directionFromLight);
    if (absoluteDirection.x >= absoluteDirection.y && absoluteDirection.x >= absoluteDirection.z)
    {
        return directionFromLight.x >= 0.0 ? 0u : 1u;
    }
    if (absoluteDirection.y >= absoluteDirection.z)
    {
        return directionFromLight.y >= 0.0 ? 2u : 3u;
    }
    return directionFromLight.z >= 0.0 ? 4u : 5u;
}

float shadowVisibility(LightRecord light, vec3 normal)
{
    if (light.shadowViewCount == 0u)
    {
        return 1.0;
    }
    uint shadowViewIndex = light.shadowViewIndex;
    if (light.type == uint(PANDA_LIGHT_TYPE_POINT))
    {
        shadowViewIndex += pointShadowFace(worldPosition - light.positionRange.xyz);
    }
    const ShadowRecord shadow = shadowData.records[shadowViewIndex];
    const vec4 lightPosition = shadow.viewProjection * vec4(worldPosition + normal * shadow.shadowParameters.y, 1.0);
    if (abs(lightPosition.w) <= 0.000001)
    {
        return 1.0;
    }
    const vec3 shadowCoordinate = lightPosition.xyz / lightPosition.w;
    if (any(lessThan(shadowCoordinate.xy, vec2(-1.0))) || any(greaterThan(shadowCoordinate.xy, vec2(1.0))) ||
        shadowCoordinate.z < 0.0 || shadowCoordinate.z > 1.0)
    {
        return 1.0;
    }
    const vec2 atlasUv = shadow.atlasScaleBias.zw +
        (shadowCoordinate.xy * 0.5 + 0.5) * shadow.atlasScaleBias.xy;
    const ivec2 atlasSize = textureSize(shadowMap, 0).xy;
    const ivec2 tileMinimum = ivec2(round(shadow.atlasScaleBias.zw * vec2(atlasSize)));
    const ivec2 tileSize = ivec2(round(shadow.atlasScaleBias.xy * vec2(atlasSize)));
    const ivec2 tileMaximum = tileMinimum + tileSize - 1;
    const ivec2 center = clamp(ivec2(atlasUv * vec2(atlasSize)), tileMinimum, tileMaximum);
    float visible = 0.0;
    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            const ivec2 texel = clamp(center + ivec2(x, y), tileMinimum, tileMaximum);
            visible += shadowCoordinate.z - shadow.shadowParameters.x <=
                               texelFetch(shadowMap, ivec3(texel, int(shadow.shadowParameters.z)), 0).r
                           ? 1.0
                           : 0.0;
        }
    }
    return visible / 9.0;
}

#ifdef HAS_ENVIRONMENT
vec2 lookupBrdf(float normalView, float roughness)
{
    const uint lookupSize = uint(PANDA_BRDF_LOOKUP_SIZE);
    const vec2 coordinate = clamp(vec2(normalView, roughness), vec2(0.0), vec2(1.0)) * float(lookupSize - 1u);
    const uvec2 lower = uvec2(floor(coordinate));
    const uvec2 upper = min(lower + uvec2(1u), uvec2(lookupSize - 1u));
    const vec2 fraction = fract(coordinate);
    const vec2 lowerRow = mix(brdfLookup.values[lower.y * lookupSize + lower.x],
                               brdfLookup.values[lower.y * lookupSize + upper.x],
                               fraction.x);
    const vec2 upperRow = mix(brdfLookup.values[upper.y * lookupSize + lower.x],
                               brdfLookup.values[upper.y * lookupSize + upper.x],
                               fraction.x);
    return mix(lowerRow, upperRow, fraction.y);
}

float screenSpaceAmbientOcclusion(vec3 position, vec3 normal)
{
    const ivec2 sampleOffsets[16] = ivec2[](ivec2(-1, 0), ivec2(1, 0), ivec2(0, -1), ivec2(0, 1),
                                            ivec2(-2, -2), ivec2(2, -2), ivec2(-2, 2), ivec2(2, 2),
                                            ivec2(-4, 0), ivec2(4, 0), ivec2(0, -4), ivec2(0, 4),
                                            ivec2(-6, -6), ivec2(6, -6), ivec2(-6, 6), ivec2(6, 6));
    const ivec2 extent = textureSize(environmentDepthMap, 0);
    const ivec2 pixel = ivec2(gl_FragCoord.xy);
    float occlusion = 0.0;
    for (int sampleIndex = 0; sampleIndex < sampleOffsets.length(); ++sampleIndex)
    {
        const ivec2 samplePixel = pixel + sampleOffsets[sampleIndex];
        if (any(lessThan(samplePixel, ivec2(0))) || any(greaterThanEqual(samplePixel, extent)))
        {
            continue;
        }
        const float depth = texelFetch(environmentDepthMap, samplePixel, 0).r;
        if (depth >= 0.999999)
        {
            continue;
        }
        const vec2 uv = (vec2(samplePixel) + 0.5) / vec2(extent);
        const vec4 worldPosition = frameData.inverseViewProjection * vec4(uv * 2.0 - 1.0, depth, 1.0);
        const vec3 delta = worldPosition.xyz / worldPosition.w - position;
        const float distance = length(delta);
        if (distance <= 0.02 || distance >= 0.65)
        {
            continue;
        }
        const float facing = smoothstep(0.0, 0.65, max(dot(normal, delta / distance), 0.0));
        const float rangeWeight = 1.0 - smoothstep(0.1, 0.65, distance);
        occlusion += facing * rangeWeight;
    }
    const float averageOcclusion = occlusion / float(sampleOffsets.length());
    return clamp(1.0 - 1.25 * averageOcclusion, 0.78, 1.0);
}
#endif

vec3 evaluateDirectLighting(vec3 baseColor,
                            vec3 normal,
                            vec3 geometricNormal,
                            float metallic,
                            float roughness)
{
    const vec3 viewDirection = normalize(frameData.cameraPosition.xyz - worldPosition);
    const float normalView = max(dot(normal, viewDirection), 0.001);
    const float alpha = roughness * roughness;
    const float alphaSquared = alpha * alpha;
    const float geometryK = (roughness + 1.0) * (roughness + 1.0) / 8.0;
    vec3 direct = vec3(0.0);
    for (uint lightIndex = 0u; lightIndex < frameData.lightInfo.x; ++lightIndex)
    {
        const LightRecord light = lightData.records[lightIndex];
        vec3 lightDirection;
        float attenuation = 1.0;
        if (light.type == uint(PANDA_LIGHT_TYPE_DIRECTIONAL))
        {
            lightDirection = normalize(-light.directionOuterConeCos.xyz);
        }
        else
        {
            const vec3 toLight = light.positionRange.xyz - worldPosition;
            const float distanceSquared = dot(toLight, toLight);
            if (distanceSquared <= 0.000000000001)
            {
                continue;
            }
            const float lightDistance = sqrt(distanceSquared);
            if (lightDistance >= light.positionRange.w)
            {
                continue;
            }
            lightDirection = toLight / lightDistance;
            const float distanceRatio = lightDistance / light.positionRange.w;
            attenuation = max(1.0 - pow(distanceRatio, 4.0), 0.0) / distanceSquared;
            if (light.type == uint(PANDA_LIGHT_TYPE_SPOT))
            {
                const float coneCosine = dot(-lightDirection, normalize(light.directionOuterConeCos.xyz));
                const float coneWidth = light.innerConeCos - light.directionOuterConeCos.w;
                const float coneAttenuation = clamp((coneCosine - light.directionOuterConeCos.w) / coneWidth, 0.0, 1.0);
                attenuation *= coneAttenuation * coneAttenuation;
            }
        }
        const vec3 halfDirection = normalize(viewDirection + lightDirection);
        const float normalLight = max(dot(normal, lightDirection), 0.0);
        const float normalHalf = max(dot(normal, halfDirection), 0.0);
        const float viewHalf = max(dot(viewDirection, halfDirection), 0.0);
        const vec3 fresnel = fresnelSchlick(viewHalf, mix(dielectricF0, baseColor, metallic));
        const float distribution = distributionGgx(normalHalf, alphaSquared);
        const float geometry = geometrySchlick(normalView, geometryK) * geometrySchlick(normalLight, geometryK);
        const vec3 specular = (distribution * geometry * fresnel) / max(4.0 * normalView * normalLight, 0.001);
        const vec3 diffuse = (1.0 - fresnel) * (1.0 - metallic) * baseColor / pi;
        const float visibility = shadowVisibility(light, geometricNormal);
        direct += (diffuse + specular) * light.colorIntensity.rgb * light.colorIntensity.w * normalLight *
            attenuation * visibility;
    }
    return direct;
}

void main()
{
    const MaterialRecord material = materialData.records[materialIndex];
    const vec3 emissive = material.emissiveAndNormalScale.rgb *
        (material.hasEmissiveTexture != 0u ? texture(emissiveMap, textureCoordinates).rgb : vec3(1.0));
    const vec4 mappedBaseColor = baseColor *
        (material.hasBaseColorTexture != 0u ? texture(baseColorMap, textureCoordinates) : vec4(1.0));
    if (alphaMode == 1u && mappedBaseColor.a < material.alphaCutoff)
    {
        discard;
    }
    const float opacity = alphaMode == 2u ? clamp(mappedBaseColor.a, 0.0, 1.0) : mappedBaseColor.a;
    if (material.isLit == 0u)
    {
        fragmentColor = vec4(mappedBaseColor.rgb + emissive, opacity);
        return;
    }
    vec3 normal = normalize(worldNormal);
    if (material.renderFace != 0u && !gl_FrontFacing)
    {
        normal = -normal;
    }
    const vec3 geometricNormal = normal;
#ifdef HAS_NORMAL_MAP
    vec3 tangent = worldTangent.xyz - normal * dot(normal, worldTangent.xyz);
    const float tangentLengthSquared = dot(tangent, tangent);
    if (tangentLengthSquared > 0.00000001 && abs(worldTangent.w) > 0.5)
    {
        tangent *= inversesqrt(tangentLengthSquared);
        const vec3 bitangent = cross(normal, tangent) * worldTangent.w;
        vec3 mappedNormal = (texture(normalMap, textureCoordinates).xyz * 2.0) - 1.0;
        mappedNormal *= vec3(material.emissiveAndNormalScale.w, material.emissiveAndNormalScale.w, 1.0);
        const float largestComponent = max(max(abs(mappedNormal.x), abs(mappedNormal.y)), abs(mappedNormal.z));
        if (largestComponent > 0.0)
        {
            mappedNormal /= largestComponent;
            normal = normalize(mat3(tangent, bitangent, normal) * mappedNormal);
        }
    }
#endif
    const vec4 mappedMetallicRoughness =
        material.hasMetallicRoughnessTexture != 0u ? texture(metallicRoughnessMap, textureCoordinates) : vec4(1.0);
    const float metallic = clamp(material.metallic * mappedMetallicRoughness.b, 0.0, 1.0);
    const float roughness = clamp(material.roughness * mappedMetallicRoughness.g, 0.045, 1.0);
    const vec3 direct = evaluateDirectLighting(mappedBaseColor.rgb, normal, geometricNormal, metallic, roughness);
    const float occlusionSample =
        material.hasOcclusionTexture != 0u ? texture(occlusionMap, textureCoordinates).r : 1.0;
    const float ambientOcclusion = mix(1.0, occlusionSample, clamp(material.occlusionStrength, 0.0, 1.0));
#ifdef HAS_ENVIRONMENT
    const vec3 viewDirection = normalize(frameData.cameraPosition.xyz - worldPosition);
    const float normalView = max(dot(normal, viewDirection), 0.0);
    const vec3 f0 = mix(dielectricF0, mappedBaseColor.rgb, metallic);
    const vec3 fresnel = fresnelSchlick(normalView, f0);
    const vec3 diffuseWeight = (1.0 - fresnel) * (1.0 - metallic);
    const vec3 irradiance = texture(diffuseIrradianceMap, normal).rgb;
    const vec3 diffuseEnvironment = diffuseWeight * mappedBaseColor.rgb * irradiance / pi;
    const vec3 reflectionDirection = reflect(-viewDirection, normal);
    const float specularLod = roughness * float(textureQueryLevels(specularRadianceMap) - 1);
    const vec2 brdf = lookupBrdf(normalView, roughness);
    const vec3 specularEnvironment =
        textureLod(specularRadianceMap, reflectionDirection, specularLod).rgb * (f0 * brdf.x + brdf.y);
    float screenOcclusion = 1.0;
    if (frameData.environment.x > 0.0 && frameData.environment.y > 0.0 && material.depthTest != 0u && alphaMode != 2u)
    {
        screenOcclusion = screenSpaceAmbientOcclusion(worldPosition, normal);
    }
    const float diffuseOcclusion = ambientOcclusion * screenOcclusion;
    const float specularOcclusion = clamp(
        pow(normalView + diffuseOcclusion, exp2(-16.0 * roughness - 1.0)) - 1.0 + diffuseOcclusion, 0.0, 1.0);
    const vec3 ambient = (diffuseEnvironment * diffuseOcclusion + specularEnvironment * specularOcclusion) *
        frameData.environment.x;
#else
    const vec3 ambient = mappedBaseColor.rgb * frameData.ambient.rgb * frameData.ambient.w * ambientOcclusion;
#endif
    fragmentColor = vec4(ambient + direct + emissive, opacity);
}
