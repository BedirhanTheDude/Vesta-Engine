#pragma once

#include <string>
#include <vector>

#include <glm/fwd.hpp>

#include <renderer/AABB.h>

struct Vertex;

struct SubMesh {
	unsigned int indexOffset;
	unsigned int indexCount;
	int materialIndex;
};

enum class MeshPrimitive { None, Box, Sphere, Plane };

class Mesh {
public:
	using UVChannel = std::vector<glm::vec2>;
	using UVChannels = std::vector<UVChannel>;

    Mesh(const std::vector<Vertex> vertices, const std::vector<unsigned int> indices, const UVChannels uvChannels);
    ~Mesh();

	void draw() const;
	void drawSubMesh(int index) const;

	const std::vector<Vertex>& getVertices() const;
	const std::vector<unsigned int>& getIndices() const;

	int getSubMeshCount() const { return m_Submeshes.empty() ? 1 : m_Submeshes.size(); }
	const std::vector<SubMesh>& getSubMeshes() const { return m_Submeshes; }
	void setSubMeshes(const std::vector<SubMesh>& subs);

	MeshPrimitive primitive = MeshPrimitive::None;

	std::string getName() const { return m_Name; }
	void setName(const std::string& name) { this->m_Name = name; }

	const AABB& getBounds() const { return m_Bounds; }
	const AABB& getSubmeshBounds(unsigned int index) const { return m_SubMeshBounds[index]; }

	glm::vec3 computeCentroid() const;

private:
    void setupMesh();

	std::string m_Name = "";
	std::vector<Vertex> m_Vertices;
	std::vector<unsigned int> m_Indices;
	std::vector<SubMesh> m_Submeshes;
	UVChannels m_UVChannels;

    unsigned int m_VAO = 0;
    unsigned int m_VBO = 0;
    unsigned int m_EBO = 0;
	std::vector<unsigned int> m_UVBuffers;

	AABB m_Bounds;
	std::vector<AABB> m_SubMeshBounds;

	AABB calculateBounds(unsigned int indexOffset, unsigned int indexCount) const;
};
