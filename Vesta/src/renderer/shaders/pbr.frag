#version 430 core

const float PI = 3.14159265359;

const int ALPHA_OPAQUE = 0;
const int ALPHA_MASK = 1;
const int ALPHA_BLEND = 2;

struct DirectionalLight {
	vec3 direction;
	vec3 color;
	float intensity;
	bool castShadows;
};

struct PointLight {
	vec3 position;
	float range;

	vec3 color;
	float intensity;
};

struct Material {
	vec4 baseColor;

	float metallic;
	float roughness;

	vec3 emissive;
	float emissiveStrength;

	float normalScale;
	float occlusionStrength;

	int alphaMode;
	float alphaCutoff;
	bool doubleSided;
};

in vec3 vFragPos;
in vec3 vNormal;
in vec4 vTangent;
in vec4 vFragPosLightSpace;

in vec2 vBaseColorUV;
in vec2 vNormalUV;
in vec2 vMetallicRoughnessUV;
in vec2 vOcclusionUV;
in vec2 vEmissiveUV;

out vec4 FragColor;

uniform vec3 uViewPos;

uniform Material uMaterial;

uniform bool uHasDirectionalLight;
uniform DirectionalLight uDirectionalLight;

uniform int uPointLightCount;

layout(std430, binding = 0) readonly buffer pointLightBuffer {
	PointLight pointLights[];
};

layout(binding = 0) uniform sampler2D uBaseColorMap;
layout(binding = 1) uniform sampler2D uMetallicRoughnessMap;
layout(binding = 2) uniform sampler2D uNormalMap;
layout(binding = 3) uniform sampler2D uOcclusionMap;
layout(binding = 4) uniform sampler2D uEmissiveMap;

uniform sampler2D uShadowMap;
uniform float uShadowTexelSize;
uniform float uShadowDepthRange;

vec3 getNormal() {
	
	vec3 N = normalize(vNormal);
	vec3 T = vTangent.xyz;

	if (dot(T, T) > 1e-10) {
		T = T - N * dot(N, T);

		if (dot(T, T) > 1e-10) {
			T = normalize(T);

			vec3 B = cross(N, T) * sign(vTangent.w);

			mat3 TBN = mat3(T, B, N);

			vec3 tangentNormal = texture(uNormalMap, vNormalUV).rgb * 2.0 - 1.0;

			N = normalize(TBN * tangentNormal);
		}
	}

	if (uMaterial.doubleSided && !gl_FrontFacing)
		N = -N;

	return N;
}

float distributionGGX(vec3 N, vec3 H, float roughness) {
	float a = roughness * roughness;
	float a2 = a * a;

	float NdH = max(dot(N, H), 0.0);
	float NdH2 = NdH * NdH;

	float denominator = NdH2 * (a2 - 1.0) + 1.0;

	return a2 / (PI * denominator * denominator);
}

float geometrySchlickGGX(float NdV, float roughness) {
	float r = roughness + 1.0;
	float k = (r * r) / 8.0;

	return NdV / (NdV * (1.0 - k) + k);
}

float geometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
	float NdV = max(dot(N, V), 0.0);
	float NdL = max(dot(N, L), 0.0);
	
	return geometrySchlickGGX(NdV, roughness) * geometrySchlickGGX(NdL, roughness);
}

vec3 fresnelSchlick(float cosTheta, vec3 F0) {
	return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 calculateLighting(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 baseColor, float metallic, float roughness, vec3 F0) {
	float NdV = max(dot(N, V), 0.0);
	float NdL = max(dot(N, L), 0.0);

	if (NdL <= 0.0 || NdV <= 0.0) {
		return vec3(0.0);
	}

	vec3 H = normalize(V + L);
	float cosTheta = max(dot(H, V), 0.0);

	float D = distributionGGX(N, H, roughness);
	float G = geometrySmith(N, V, L, roughness);
	vec3 F = fresnelSchlick(cosTheta, F0);

	vec3 numerator = D * G * F;
	float denominator = 4.0 * NdV * NdL;

	vec3 specular = numerator / max(denominator, 0.0001);

	vec3 kS = F;
	vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);

	vec3 diffuse = kD * baseColor / PI;

	return (diffuse + specular) * radiance * NdL;
}

float calculateShadow(vec4 fragPosLS, vec3 normal, vec3 lightDir) {
    vec3 projCoords = fragPosLS.xyz / fragPosLS.w;
    projCoords = projCoords * 0.5 + 0.5;

    if (projCoords.z > 1.0)
        return 0.0;

    float currentDepth = projCoords.z;

    float cosTheta = clamp(dot(normal, lightDir), 0.0, 1.0);
    float tanTheta = min(sqrt(1.0 - cosTheta * cosTheta) / max(cosTheta, 0.1), 5.0);
    float biasWorld = uShadowTexelSize * (0.5 + tanTheta);
    float bias = biasWorld / max(uShadowDepthRange, 0.001);

    float shadow = 0.0;
    vec2 texelSize = 1.0 / textureSize(uShadowMap, 0);
    for (int x = -1; x <= 1; x++) {
        for (int y = -1; y <= 1; y++) {
            float pcfDepth = texture(uShadowMap, projCoords.xy + vec2(x, y) * texelSize).r;
            shadow += (currentDepth - bias > pcfDepth) ? 1.0 : 0.0;
        }
    }

    shadow /= 9.0;

    return shadow;
}

float calculateAttenuation(float distSq, float range)
{
    float normalizedDistSq = distSq / (range * range);
	float fade = max(1.0 - normalizedDistSq * normalizedDistSq, 0.0);

	float attenuation = fade * fade / max(distSq, 0.0001);
	return attenuation;
}

void main() {

	vec4 baseColor = uMaterial.baseColor * texture(uBaseColorMap, vBaseColorUV);

	vec4 mr = texture(uMetallicRoughnessMap, vMetallicRoughnessUV);

	float metallic = clamp(uMaterial.metallic * mr.b, 0.0, 1.0);
	float roughness = clamp(uMaterial.roughness * mr.g, 0.045, 1.0);

	float ao = mix(1.0, texture(uOcclusionMap, vOcclusionUV).r, uMaterial.occlusionStrength);

	vec3 emissive = uMaterial.emissive * texture(uEmissiveMap, vEmissiveUV).rgb * uMaterial.emissiveStrength;

	vec3 N = getNormal();
	vec3 V = normalize(uViewPos - vFragPos);

	if (uMaterial.alphaMode == ALPHA_MASK && baseColor.a < uMaterial.alphaCutoff)
		discard;

	// reflectance at normal incidence
	vec3 F0 = mix(vec3(0.04), baseColor.rgb, metallic);

	vec3 lighting = vec3(0.0);
	vec3 ambient = vec3(0.0);

	// directional light
	if (uHasDirectionalLight) {
		DirectionalLight light = uDirectionalLight;

		vec3 L = normalize(-light.direction);

		vec3 radiance = light.color * light.intensity;

		float shadow = light.castShadows ? calculateShadow(vFragPosLightSpace, normalize(vNormal), L) : 0.0f;

		lighting += (1.0 - shadow) * calculateLighting(N, V, L, radiance, baseColor.rgb, metallic, roughness, F0);
	}

	// point lights
	for (int i = 0; i < uPointLightCount; ++i) {
		PointLight light = pointLights[i];

		vec3 offset = light.position - vFragPos;
		float distSq = dot(offset, offset);

		if (distSq >= light.range * light.range || distSq < 1e-8)
			continue;

		float invDist = inversesqrt(distSq);
		vec3 L = offset * invDist;

		float attenuation = calculateAttenuation(distSq, light.range);

		vec3 radiance = light.color * light.intensity * attenuation;

		lighting += calculateLighting(N, V, L, radiance, baseColor.rgb, metallic, roughness, F0);
	}

	ambient = vec3(0.03) * baseColor.rgb * (1.0 - metallic) * ao;

	vec3 color = ambient + lighting + emissive;

	float alpha = uMaterial.alphaMode == ALPHA_BLEND ? baseColor.a : 1.0;

	FragColor = vec4(color, alpha);
}