#include <renderer/Material.h>

#include <renderer/ShaderProgram.h>
#include <renderer/Texture.h>

#include <core/AssetManager.h>

static void bindTexture(const ShaderProgram* shader, const std::string uniformName,
	Material::MaterialMap unit, const Texture::TextureBinding& binding, const std::shared_ptr<Texture>& fallback) {

	const auto& texture = binding.texture ? binding.texture : fallback;

	texture->bind(unit);

	shader->setInt(uniformName + ".uvChannel", static_cast<int>(binding.uvChannel));
	shader->setMat3(uniformName + ".transform", binding.getTransform());
}

void Material::apply() const {
	if (!shader) return;

	shader->use();
	shader->setVec4("uMaterial.baseColor", baseColor);
	shader->setFloat("uMaterial.metallic", metallic);
	shader->setFloat("uMaterial.roughness", roughness);
	shader->setVec3("uMaterial.emissive", emissive);
	shader->setFloat("uMaterial.emissiveStrength", emissiveStrength);
	shader->setFloat("uMaterial.normalScale", normalScale);
	shader->setFloat("uMaterial.occlusionStrength", occlusionStrength);
	
	auto whiteMap = AssetManager::getTexture("white");
	auto flatMap = AssetManager::getTexture("flat");

	bindTexture(shader.get(), "uBaseColorMapping", MaterialMap::BaseColorMap, baseColorMap, whiteMap);
	bindTexture(shader.get(), "uMetallicRoughnessMapping", MaterialMap::MetallicRoughnessMap, metallicRoughnessMap, whiteMap);
	bindTexture(shader.get(), "uNormalMapping", MaterialMap::NormalMap, normalMap, flatMap);
	bindTexture(shader.get(), "uOcclusionMapping", MaterialMap::OcclusionMap, occlusionMap, whiteMap);
	bindTexture(shader.get(), "uEmissiveMapping", MaterialMap::EmissiveMap, emissiveMap, whiteMap);

	shader->setInt("uMaterial.alphaMode", static_cast<int>(alphaMode));
	shader->setFloat("uMaterial.alphaCutoff", alphaCutoff);
	shader->setBool("uMaterial.doubleSided", doubleSided);
}