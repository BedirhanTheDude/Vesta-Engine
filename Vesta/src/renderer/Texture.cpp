#include "stb_image.h"

#include <renderer/Texture.h>

#include <glad/glad.h>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>
#include <climits>

Texture::Texture(const std::filesystem::path& filePath, ColorSpace colorSpace) {
    std::ifstream file(filePath, std::ios::binary);
    if (!file.is_open()) {
        std::cerr << "Failed to open texture: " << filePath << std::endl;
        return;
    }

    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (bytes.empty() || bytes.size() > static_cast<size_t>(INT_MAX)) {
        std::cerr << "Failed to read texture: " << filePath << std::endl;
        return;
    }

    loadFromMemory(bytes.data(), bytes.size(), colorSpace);
}

Texture::Texture(const unsigned char* data, size_t size, ColorSpace colorSpace) {
    loadFromMemory(data, size, colorSpace);
}

Texture::Texture(const unsigned char* pixels, unsigned int width, unsigned int height, ColorSpace colorSpace) {
    if (!pixels || !width || !height) return;

    upload(pixels, width, height, GL_RGBA8, colorSpace);
}

Texture::Texture(const glm::u8vec4& color) {
    glGenTextures(1, &m_Id);
    glBindTexture(GL_TEXTURE_2D, m_Id);

    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &color[0]);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    glBindTexture(GL_TEXTURE_2D, 0);
}

Texture::~Texture() {
    if (m_Id) glDeleteTextures(1, &m_Id);
}

void Texture::bind(unsigned int unit) const {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, m_Id);
}

std::shared_ptr<Texture> Texture::getWhiteTexture() {
    return std::make_shared<Texture>(glm::u8vec4{ 255, 255, 255, 255 });
}

std::shared_ptr<Texture> Texture::getFlatMap() {
    return std::make_shared<Texture>(glm::u8vec4{ 128, 128, 255, 255 });
}

void Texture::loadFromMemory(const unsigned char* data, size_t size, ColorSpace colorSpace) {
    if (!data || size == 0 || size > INT_MAX) return;

    stbi_set_flip_vertically_on_load(true);

    int width, height, channels;
    unsigned char* pixels = stbi_load_from_memory(data, size, &width, &height, &channels, STBI_rgb_alpha);

    if (!pixels) {
        std::cerr << "Failed to decode texture: " << stbi_failure_reason() << "\n";
    
        return;
    }

    upload(pixels, width, height, GL_RGBA, colorSpace);

    stbi_image_free(pixels);
}

void Texture::upload(const unsigned char* pixels, int width, int height, unsigned int format, ColorSpace colorSpace) {
    GLenum internalFormat = colorSpace == ColorSpace::Linear ? GL_RGBA8 : GL_SRGB8_ALPHA8;

    glGenTextures(1, &m_Id);
    glBindTexture(GL_TEXTURE_2D, m_Id);

    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, format, GL_UNSIGNED_BYTE, pixels);
    glGenerateMipmap(GL_TEXTURE_2D);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glBindTexture(GL_TEXTURE_2D, 0);
}