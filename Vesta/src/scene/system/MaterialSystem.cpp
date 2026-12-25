#include "MaterialSystem.h"

#include <core/AssetManager.h>
#include <persistence/Archive.h>

#include <renderer/Material.h>
#include <renderer/ShaderProgram.h>
#include <renderer/Texture.h>
#include <renderer/Mesh.h>
#include <renderer/LoadedModel.h>

static void serializeBinding(Archive& materialArch, const std::string& key, const Texture::TextureBinding& binding) {
    Archive textureArch;

    if (binding.texture) {
        textureArch.set("texture", binding.texture->getName());
    }

    textureArch.set("uvChannel", binding.uvChannel);
    textureArch.set("offset", binding.offset);
    textureArch.set("scale", binding.scale);
    textureArch.set("rotation", binding.rotation);

    materialArch.set(key, std::move(textureArch));
}

static void deserializeBinding(const Archive& materialArch, const std::string& key,
    Texture::TextureBinding& binding, Texture::ColorSpace colorSpace) {

    if (!materialArch.has(key)) {
        return;
    }

    std::string textureName;
    if (!materialArch.get(key, textureName)) {
        Archive textureArch = materialArch.get(key);

        textureArch.get("texture", textureName);
        textureArch.get("uvChannel", binding.uvChannel);
        textureArch.get("offset", binding.offset);
        textureArch.get("scale", binding.scale);
        textureArch.get("rotation", binding.rotation);
    }

    if (textureName.empty())
        return;

    if (textureName.rfind("#*") != std::string::npos) {
        binding.texture = AssetManager::getEmbeddedTexture(textureName, colorSpace);
    }
    else {
        binding.texture = AssetManager::getTexture(textureName, colorSpace);
    }
}

namespace MaterialSystem {

    Material* getMaterial(const MaterialData& data, int index) {
        if (index < 0 || index >= static_cast<int>(data.materials.size()))
            return nullptr;
        return data.materials[index].get();
    }

    void setMaterial(MaterialData& data, int index, std::shared_ptr<Material> mat) {
        if (index < 0 || index >= static_cast<int>(data.materials.size())) return;
        data.materials[index] = std::move(mat);
    }

    void setMaterials(MaterialData& data, const std::vector<std::shared_ptr<Material>>& materials) {
        data.materials = materials;
    }

    void addMaterial(MaterialData& data, std::shared_ptr<Material> mat) {
        data.materials.push_back(std::move(mat));
    }

    void addDefaultMaterial(MaterialData& data) {
        auto shader = AssetManager::getShader("pbr");
        data.materials.push_back(std::make_shared<Material>(shader));
    }

    void serialize(const MaterialData& data, Archive& arch) {
        for (const auto& mat : data.materials) {
            if (!mat) continue;
            Archive mj;

            if (mat->shader)
                mj.set("shader", mat->shader->getName());

            mj.set("baseColor", mat->baseColor);
            mj.set("metallic", mat->metallic);
            mj.set("roughness", mat->roughness);
            mj.set("emissive", mat->emissive);
            mj.set("emissiveStrength", mat->emissiveStrength);
            mj.set("normalScale", mat->normalScale);
            mj.set("occlusionStrength", mat->occlusionStrength);
            mj.set("alphaMode", static_cast<int>(mat->alphaMode));
            mj.set("alphaCutoff", mat->alphaCutoff);
            mj.set("doubleSided", mat->doubleSided);

            serializeBinding(mj, "baseColorMap", mat->baseColorMap);
            serializeBinding(mj, "metallicRoughnessMap", mat->metallicRoughnessMap);
            serializeBinding(mj, "normalMap", mat->normalMap);
            serializeBinding(mj, "occlusionMap", mat->occlusionMap);
            serializeBinding(mj, "emissiveMap", mat->emissiveMap);

            arch.append("materials", std::move(mj));
        }
    }

    void deserialize(MaterialData& data, const Archive& arch, const Mesh* fallbackMesh) {
        data.materials.clear();

        size_t count = arch.size("materials");
        if (count > 0) {
            data.materials.reserve(count);
            for (size_t i = 0; i < count; i++) {
                Archive mj = arch.at("materials", i);

                std::string shaderName;
                if (!mj.get("shader", shaderName)) shaderName = "pbr";
                auto shader = AssetManager::getShader(shaderName);

                int alphaMode = 0;

                auto mat = std::make_shared<Material>(shader);
                mj.get("baseColor", mat->baseColor);
                mj.get("metallic", mat->metallic);
                mj.get("roughness", mat->roughness);
                mj.get("emissive", mat->emissive);
                mj.get("emissiveStrength", mat->emissiveStrength);
                mj.get("normalScale", mat->normalScale);
                mj.get("occlusionStrength", mat->occlusionStrength);
                if (mj.get("alphaMode", alphaMode) && alphaMode >= 0 && alphaMode < 3)
                    mat->alphaMode = static_cast<Material::AlphaMode>(alphaMode);
                mj.get("alphaCutoff", mat->alphaCutoff);
                mj.get("doubleSided", mat->doubleSided);

                using ColorSpace = Texture::ColorSpace;

                deserializeBinding(mj, "baseColorMap", mat->baseColorMap, ColorSpace::SRGB);
                deserializeBinding(mj, "metallicRoughnessMap", mat->metallicRoughnessMap, ColorSpace::Linear);
                deserializeBinding(mj, "normalMap", mat->normalMap, ColorSpace::Linear);
                deserializeBinding(mj, "occlusionMap", mat->occlusionMap, ColorSpace::Linear);
                deserializeBinding(mj, "emissiveMap", mat->emissiveMap, ColorSpace::SRGB);

                data.materials.push_back(mat);
            }
        }
        else {
            if (fallbackMesh && !fallbackMesh->getName().empty()) {
                auto model = AssetManager::getModel(fallbackMesh->getName());
                if (!model.materials.empty())
                    data.materials = model.materials;
            }

            if (data.materials.empty())
                addDefaultMaterial(data);
        }
    }
}
