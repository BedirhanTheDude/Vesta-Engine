#pragma once

#include <glm/glm.hpp>
#include <memory>

#include <renderer/Texture.h>

class ShaderProgram;

struct Material {

	enum MaterialMap : unsigned int {
		BaseColorMap = 0u,
		MetallicRoughnessMap,
		NormalMap,
		OcclusionMap,
		EmissiveMap
	};

	enum class AlphaMode {
		Opaque,
		Mask,
		Blend
	};

	Material(std::shared_ptr<ShaderProgram> shader = nullptr) : shader(shader) {}

	std::shared_ptr<ShaderProgram> shader;

	glm::vec4 baseColor = glm::vec4{ 1.0f };
	float metallic = 0.0f;
	float roughness = 0.5f;

	glm::vec3 emissive = glm::vec3{ 0.0f };
	float emissiveStrength = 1.0f;

	float normalScale = 1.0f;
	float occlusionStrength = 1.0f;

	AlphaMode alphaMode = AlphaMode::Opaque;
	float alphaCutoff = 0.5f;
	bool doubleSided = false;

	Texture::TextureBinding baseColorMap;
	Texture::TextureBinding metallicRoughnessMap;
	Texture::TextureBinding normalMap;
	Texture::TextureBinding occlusionMap;
	Texture::TextureBinding emissiveMap;

	void apply() const;
};
