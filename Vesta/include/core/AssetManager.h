#pragma once

#include <memory>
#include <unordered_map>

#include <string>

#include <renderer/Texture.h>

struct LoadedModel;
class ShaderProgram;
class Mesh;

class AssetManager {
public:
    static bool loadMesh(const std::string& name);
    static bool loadModel(const std::string& name);
    static bool loadShader(const std::string& name);
    static bool loadTexture(const std::string& name, Texture::ColorSpace colorSpace = Texture::ColorSpace::Linear);
    static bool loadEmbeddedTexture(const std::string& name, const unsigned char* data,
        unsigned int width, unsigned int height, Texture::ColorSpace colorSpace);

    static std::shared_ptr<Mesh> getMesh(const std::string& name);
    static LoadedModel getModel(const std::string& name);
    static std::shared_ptr<ShaderProgram> getShader(const std::string& name);
    static std::shared_ptr<Texture> getTexture(const std::string& name, Texture::ColorSpace colorSpace = Texture::ColorSpace::Linear);
    static std::shared_ptr<Texture> getEmbeddedTexture(const std::string& name, const unsigned char* data = nullptr,
        unsigned int width = 0, unsigned int height = 0, Texture::ColorSpace colorSpace = Texture::ColorSpace::Linear);
    static std::shared_ptr<Texture> getEmbeddedTexture(const std::string& name, Texture::ColorSpace colorSpace);

    static void clear();

private:
    static std::unordered_map<std::string, std::shared_ptr<Mesh>> m_Meshes;
    static std::unordered_map<std::string, LoadedModel> m_Models;
    static std::unordered_map<std::string, std::shared_ptr<ShaderProgram>> m_Shaders;
    static std::unordered_map<std::string, std::shared_ptr<Texture>> m_Textures;
};