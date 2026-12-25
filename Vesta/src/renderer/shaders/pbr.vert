#version 430 core

const int MAX_UV_CHANNELS = 8;

struct TextureMapping {
    int uvChannel;
    mat3 transform;
};

layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec4 aTangent;
layout (location = 3) in vec2 aUV[MAX_UV_CHANNELS];

uniform TextureMapping uBaseColorMapping;
uniform TextureMapping uNormalMapping;
uniform TextureMapping uMetallicRoughnessMapping;
uniform TextureMapping uOcclusionMapping;
uniform TextureMapping uEmissiveMapping;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProj;
uniform mat4 uLightSpaceMatrix;

uniform float uShadowTexelSize; // world units covered by one shadow map texel

out vec3 vFragPos;
out vec3 vNormal;
out vec4 vTangent;
out vec4 vFragPosLightSpace;

out vec2 vBaseColorUV;
out vec2 vNormalUV;
out vec2 vMetallicRoughnessUV;
out vec2 vOcclusionUV;
out vec2 vEmissiveUV;

vec2 getUV(TextureMapping mapping)
{
    vec2 uv = aUV[mapping.uvChannel];

    return (mapping.transform * vec3(uv, 1.0)).xy;
}

void main() {
	vec4 worldPos = uModel * vec4(aPos, 1.0);

	mat3 modelMatrix = mat3(uModel);
	mat3 normalMatrix = transpose(inverse(modelMatrix));

	vFragPos = worldPos.xyz;
	vNormal = normalize(normalMatrix * aNormal);
	
	vBaseColorUV = getUV(uBaseColorMapping);
	vNormalUV = getUV(uNormalMapping);
	vMetallicRoughnessUV = getUV(uMetallicRoughnessMapping);
	vOcclusionUV = getUV(uOcclusionMapping);
	vEmissiveUV = getUV(uEmissiveMapping);

	vTangent = vec4(modelMatrix * aTangent.xyz, aTangent.w * sign(determinant(modelMatrix)));

	vec3 offsetPos = worldPos.xyz + vNormal * uShadowTexelSize;

	vFragPosLightSpace = uLightSpaceMatrix * vec4(offsetPos, 1.0);

	gl_Position = uProj * uView * worldPos;
}