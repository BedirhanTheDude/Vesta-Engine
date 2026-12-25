#pragma once

#include <memory>
#include <string>
#include <filesystem>

#include <glm/glm.hpp>

class Texture {
public:
    enum class ColorSpace {
        Linear = 0,
        SRGB
    };

    struct TextureBinding {
        std::shared_ptr<Texture> texture;
        unsigned int uvChannel = 0;

        glm::vec2 offset = glm::vec2(0.0f);
        glm::vec2 scale = glm::vec2(1.0f);
        float rotation = 0.0f; // rotation around up vector, radians

        glm::mat3 getTransform() const {
            float c = std::cos(rotation);
            float s = std::sin(rotation);

            return glm::mat3(
                c * scale.x, s * scale.x, 0.0f,
               -s * scale.y, c * scale.y, 0.0f,
                offset.x, offset.y, 1.0f
            );
        }
    };

    Texture(const std::filesystem::path& filePath, ColorSpace colorSpace = ColorSpace::Linear);
    Texture(const unsigned char* data, size_t size, ColorSpace colorSpace = ColorSpace::Linear);
    Texture(const unsigned char* pixels, unsigned int width, unsigned int height, ColorSpace colorSpace = ColorSpace::Linear);
    Texture(const glm::u8vec4& color);
    ~Texture();

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    void bind(unsigned int unit = 0) const;

    bool isLoaded() const { return m_Id != 0; }

    const std::string& getName() const { return m_Name; }
    void setName(const std::string& n) { m_Name = n; }

    // these are called inside asset manager to initialize shared pointers to these default textures
    static std::shared_ptr<Texture> getWhiteTexture();
    static std::shared_ptr<Texture> getFlatMap();
private:

    void loadFromMemory(const unsigned char* data, size_t size, ColorSpace colorSpace);
    void upload(const unsigned char* pixels, int width, int height, unsigned int format, ColorSpace colorSpace);

    unsigned int m_Id = 0;
    std::string m_Name;
};
