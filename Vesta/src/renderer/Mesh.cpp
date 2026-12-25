#include <renderer/Mesh.h>

#include <utility>

#include <renderer/Vertex.h>

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <limits>

Mesh::Mesh(const std::vector<Vertex> vertices, const std::vector<unsigned int> indices, const UVChannels uvChannels)
    : m_Vertices(std::move(vertices)), m_Indices(std::move(indices)), m_UVChannels(std::move(uvChannels))
    {

    m_Bounds = calculateBounds(0, static_cast<unsigned int>(m_Indices.size()));

    setupMesh();
}

Mesh::~Mesh()
{
    if (m_EBO) glDeleteBuffers(1, &m_EBO);
    if (m_VBO) glDeleteBuffers(1, &m_VBO);
    if (m_VAO) glDeleteVertexArrays(1, &m_VAO);
    if (!m_UVBuffers.empty()) {
        glDeleteBuffers(static_cast<GLsizei>(m_UVBuffers.size()), m_UVBuffers.data());
    }
}

const std::vector<Vertex>& Mesh::getVertices() const { return m_Vertices; }
const std::vector<unsigned int>& Mesh::getIndices() const { return m_Indices; }

void Mesh::setSubMeshes(const std::vector<SubMesh>& subs) { 
    m_Submeshes = subs;
    m_SubMeshBounds.clear();

    if (subs.empty()) {
        m_Bounds = calculateBounds(0, static_cast<unsigned int>(m_Indices.size()));
        return;
    }

    m_SubMeshBounds.reserve(subs.size());

    glm::vec3 minBounds(std::numeric_limits<float>::max());
    glm::vec3 maxBounds(std::numeric_limits<float>::lowest());

    for (const auto& sub : subs) {
        const AABB& bounds = m_SubMeshBounds.emplace_back(calculateBounds(sub.indexOffset, sub.indexCount));

        minBounds = glm::min(minBounds, bounds.center - bounds.extents);
        maxBounds = glm::max(maxBounds, bounds.center + bounds.extents);
    }

    m_Bounds = { (minBounds + maxBounds) * 0.5f, (maxBounds - minBounds) * 0.5f };
}

void Mesh::setupMesh() {
    glGenVertexArrays(1, &m_VAO);
    glGenBuffers(1, &m_VBO);
    glGenBuffers(1, &m_EBO);

    glBindVertexArray(m_VAO);

    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    glBufferData(GL_ARRAY_BUFFER,
                 m_Vertices.size() * sizeof(Vertex),
                 m_Vertices.data(),
                 GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 m_Indices.size() * sizeof(unsigned int),
                 m_Indices.data(),
                 GL_STATIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                         (void*)offsetof(Vertex, position));
    glEnableVertexAttribArray(0);

    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                         (void*)offsetof(Vertex, normal));
    glEnableVertexAttribArray(1);

    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, tangent));
    glEnableVertexAttribArray(2);

    m_UVBuffers.resize(m_UVChannels.size());

    glGenBuffers(static_cast<GLsizei>(m_UVBuffers.size()), m_UVBuffers.data());

    for (size_t i = 0; i < m_UVChannels.size(); ++i) {
        const auto& channel = m_UVChannels[i];

        glBindBuffer(GL_ARRAY_BUFFER, m_UVBuffers[i]);
        glBufferData(GL_ARRAY_BUFFER, channel.size() * sizeof(glm::vec2), channel.data(), GL_STATIC_DRAW);

        unsigned int location = 3 + static_cast<unsigned int>(i);

        glVertexAttribPointer(location, 2, GL_FLOAT, GL_FALSE, sizeof(glm::vec2), nullptr);
        glEnableVertexAttribArray(3);
    }

    glBindVertexArray(0);
}

void Mesh::draw() const
{
    glBindVertexArray(m_VAO);
    glDrawElements(GL_TRIANGLES, static_cast<GLuint>(m_Indices.size()), GL_UNSIGNED_INT, 0);
}

glm::vec3 Mesh::computeCentroid() const {
    if (m_Vertices.empty()) return glm::vec3(0.0f);
    glm::vec3 sum(0.0f);
    for (const auto& v : m_Vertices)
        sum += v.position;
    return sum / static_cast<float>(m_Vertices.size());
}

void Mesh::drawSubMesh(int index) const {
	glBindVertexArray(m_VAO);
	const auto& sub = m_Submeshes.at(index);
	glDrawElements(GL_TRIANGLES, sub.indexCount, GL_UNSIGNED_INT,
		(void*)(sub.indexOffset * sizeof(unsigned int)));
	glBindVertexArray(0);
}

AABB Mesh::calculateBounds(unsigned int indexOffset, unsigned int indexCount) const {
    if (indexCount == 0)
        return {};

    glm::vec3 minBounds = m_Vertices[m_Indices[indexOffset]].position;
    glm::vec3 maxBounds = minBounds;

    for (unsigned int i = 0; i < indexCount; ++i) {
        const unsigned int index = m_Indices[indexOffset + i];
        const glm::vec3& position = m_Vertices[index].position;

        minBounds = glm::min(minBounds, position);
        maxBounds = glm::max(maxBounds, position);
    }

    return { (minBounds + maxBounds) * 0.5f, (maxBounds - minBounds) * 0.5f };
}