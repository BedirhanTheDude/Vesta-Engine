#include "ModelLoader.h"

#include <assimp/Importer.hpp>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <algorithm>
#include <iostream>
#include <fstream>
#include <system_error>

#include <core/AssetManager.h>
#include <core/Project.h>
#include <renderer/Material.h>
#include <renderer/LoadedModel.h>
#include <renderer/Vertex.h>

static std::filesystem::path getCachePath(const std::string& relativePath, const char* extension) {
	std::filesystem::path path = Project::getCacheDirectory() / "meshes" / std::filesystem::u8path(relativePath);
	path += extension;
	return path;
}

static bool isCacheCurrent(const std::filesystem::path& cachePath, const std::filesystem::path& sourcePath) {
	std::error_code ec;
	auto cacheTime = std::filesystem::last_write_time(cachePath, ec);
	if (ec) return false;

	auto sourceTime = std::filesystem::last_write_time(sourcePath, ec);
	if (ec) return false;

	return cacheTime >= sourceTime;
}

// byte size of an open binary stream, the read position is left at the start
static size_t streamSize(std::ifstream& file) {
	file.seekg(0, std::ios::end);
	std::streamoff size = file.tellg();
	file.seekg(0, std::ios::beg);
	return size > 0 ? static_cast<size_t>(size) : 0;
}

// Directly write obj data to a binary file once loaded
// because it is faster to read compared to Assimp
static void saveCache(const std::filesystem::path& cachePath,
	const std::vector<Vertex>& vertices,
	const std::vector<unsigned int>& indices) {

	std::error_code ec;
	std::filesystem::create_directories(cachePath.parent_path(), ec);

	std::ofstream file(cachePath, std::ios::binary);
	if (!file.is_open()) {
		std::cerr << "Could not write mesh cache " << cachePath << '\n';
		return;
	}

	size_t vertCount = vertices.size();
	size_t idxCount = indices.size();

	file.write(reinterpret_cast<const char*>(&vertCount), sizeof(size_t));
	file.write(reinterpret_cast<const char*>(&idxCount), sizeof(size_t));
	file.write(reinterpret_cast<const char*>(vertices.data()), vertCount * sizeof(Vertex));
	file.write(reinterpret_cast<const char*>(indices.data()), idxCount * sizeof(unsigned int));
}

// Checks if cache exists, if so load vertices and indices and return true, if not return false
static bool loadCache(const std::filesystem::path& cachePath,
	std::vector<Vertex>& vertices,
	std::vector<unsigned int>& indices) {

	std::ifstream file(cachePath, std::ios::binary);

	if (!file.is_open()) return false;

	vertices.clear();
	indices.clear();

	const size_t fileSize = streamSize(file);
	constexpr size_t headerSize = 2 * sizeof(size_t);
	if (fileSize < headerSize) return false;

	size_t vertCount = 0, idxCount = 0;
	file.read(reinterpret_cast<char*>(&vertCount), sizeof(size_t));
	file.read(reinterpret_cast<char*>(&idxCount), sizeof(size_t));

	// a truncated or corrupted cache mustn't turn into a giant resize, the counts have to match the file exactly
	size_t payload = fileSize - headerSize;
	if (vertCount > payload / sizeof(Vertex)) return false;
	payload -= vertCount * sizeof(Vertex);
	if (idxCount > payload / sizeof(unsigned int) || idxCount * sizeof(unsigned int) != payload) return false;

	vertices.resize(vertCount);
	indices.resize(idxCount);

	file.read(reinterpret_cast<char*>(vertices.data()), vertCount * sizeof(Vertex));
	file.read(reinterpret_cast<char*>(indices.data()), idxCount * sizeof(unsigned int));

	return static_cast<bool>(file);
}

static void saveModelCache(const std::filesystem::path& cachePath,
	const std::vector<Vertex>& vertices,
	const std::vector<unsigned int>& indices,
	const std::vector<SubMesh>& submeshes) {

	std::error_code ec;
	std::filesystem::create_directories(cachePath.parent_path(), ec);

	std::ofstream file(cachePath, std::ios::binary);
	if (!file.is_open()) {
		std::cerr << "Could not write model cache " << cachePath << '\n';
		return;
	}

	size_t vertCount = vertices.size();
	size_t idxCount = indices.size();
	size_t subCount = submeshes.size();

	file.write(reinterpret_cast<const char*>(&vertCount), sizeof(size_t));
	file.write(reinterpret_cast<const char*>(&idxCount), sizeof(size_t));
	file.write(reinterpret_cast<const char*>(&subCount), sizeof(size_t));
	file.write(reinterpret_cast<const char*>(vertices.data()), vertCount * sizeof(Vertex));
	file.write(reinterpret_cast<const char*>(indices.data()), idxCount * sizeof(unsigned int));
	file.write(reinterpret_cast<const char*>(submeshes.data()), subCount * sizeof(SubMesh));
}

static bool loadModelCache(const std::filesystem::path& cachePath,
	std::vector<Vertex>& vertices,
	std::vector<unsigned int>& indices,
	std::vector<SubMesh>& submeshes) {

	std::ifstream file(cachePath, std::ios::binary);

	if (!file.is_open()) return false;

	vertices.clear();
	indices.clear();
	submeshes.clear();

	const size_t fileSize = streamSize(file);
	const size_t headerSize = 3 * sizeof(size_t);
	if (fileSize < headerSize) return false;

	size_t vertCount = 0, idxCount = 0, subCount = 0;
	file.read(reinterpret_cast<char*>(&vertCount), sizeof(size_t));
	file.read(reinterpret_cast<char*>(&idxCount), sizeof(size_t));
	file.read(reinterpret_cast<char*>(&subCount), sizeof(size_t));

	// same exact-size check as loadCache
	size_t payload = fileSize - headerSize;
	if (vertCount > payload / sizeof(Vertex)) return false;
	payload -= vertCount * sizeof(Vertex);
	if (idxCount > payload / sizeof(unsigned int)) return false;
	payload -= idxCount * sizeof(unsigned int);
	if (subCount > payload / sizeof(SubMesh) || subCount * sizeof(SubMesh) != payload) return false;

	vertices.resize(vertCount);
	indices.resize(idxCount);
	submeshes.resize(subCount);

	file.read(reinterpret_cast<char*>(vertices.data()), vertCount * sizeof(Vertex));
	file.read(reinterpret_cast<char*>(indices.data()), idxCount * sizeof(unsigned int));
	file.read(reinterpret_cast<char*>(submeshes.data()), subCount * sizeof(SubMesh));

	return static_cast<bool>(file);
}

namespace ModelLoader {
	std::shared_ptr<Mesh> loadMesh(const std::string& relativePath, bool forceLoadNew) {
		std::filesystem::path objPath;
		if (!Project::resolve(relativePath, objPath)) {
			return {};
		}

		Assimp::Importer importer;
		const aiScene* scene = importer.ReadFile(objPath.u8string(),
			aiProcess_Triangulate | aiProcess_JoinIdenticalVertices | aiProcess_GenSmoothNormals);

		if (!scene || !scene->HasMeshes()) {
			std::cerr << "OBJ load failed: \"" << relativePath << "\" is not a path inside the project" << std::endl;
			return {};
		}

		std::filesystem::path cachePath = getCachePath(relativePath, ".mesh.cache");

		std::vector<Vertex> vertices;
		std::vector<unsigned int> indices;
		if (!forceLoadNew && isCacheCurrent(cachePath, objPath) && loadCache(cachePath, vertices, indices)) {
			return std::make_shared<Mesh>(vertices, indices);
		}

		for (unsigned int i = 0; i < scene->mNumMeshes; ++i) {
			const aiMesh& source = *scene->mMeshes[i];
			const auto vertexBase = static_cast<unsigned int>(vertices.size());
			const auto indexOffset = static_cast<unsigned int>(indices.size());

			for (unsigned int j = 0; j < source.mNumVertices; ++j) {
				Vertex vertex{};
				const aiVector3D& position = source.mVertices[j];
				vertex.position = { position.x, position.y, position.z };

				if (source.HasNormals()) {
					const aiVector3D& normal = source.mNormals[j];
					vertex.normal = { normal.x, normal.y, normal.z };
				}

				if (source.HasTextureCoords(0)) {
					const aiVector3D& uv = source.mTextureCoords[0][j];
					vertex.texCoord = { uv.x, uv.y };
				}

				vertices.push_back(vertex);
			}

			for (unsigned int j = 0; j < source.mNumFaces; ++j) {
				const aiFace& face = source.mFaces[j];
				if (face.mNumIndices == 3) {
					for (unsigned int k = 0; k < 3; ++k) {
						indices.push_back(vertexBase + face.mIndices[k]);
					}
				}
			}
		}

		if (indices.empty()) return nullptr;

		glm::vec3 minBounds = vertices.front().position;
		glm::vec3 maxBounds = minBounds;

		for (const Vertex& vertex : vertices) {
			minBounds = glm::min(minBounds, vertex.position);
			maxBounds = glm::max(maxBounds, vertex.position);
		}

		const glm::vec3 center = (minBounds + maxBounds) * 0.5f;
		const glm::vec3 size = maxBounds - minBounds;
		const float longestSide = glm::max(size.x, glm::max(size.y, size.z));
		const float scale = longestSide > 0.0f ? 1.0f / longestSide : 1.0f;

		for (Vertex& vertex : vertices) {
			vertex.position = (vertex.position - center) * scale;
		}

		auto mesh = std::make_shared<Mesh>(std::move(vertices), std::move(indices));
		mesh->setName(objPath.stem().u8string());
		return mesh;
	}
	
	LoadedModel loadModel(const std::string& relativePath) {
		std::filesystem::path objPath;
		if (!Project::resolve(relativePath, objPath)) {
			return {};
		}

		Assimp::Importer importer;
		const aiScene* scene = importer.ReadFile(objPath.u8string(), 0);

		if (!scene || !scene->HasMeshes()) {
			std::cerr << "OBJ load failed: \"" << relativePath << "\" is not a path inside the project" << std::endl;
			return {};
		}

		LoadedModel model;
		auto shader = AssetManager::getShader("lit");
		model.materials.reserve(scene->mNumMaterials);

		for (unsigned int i = 0; i < scene->mNumMaterials; ++i) {
			const aiMaterial& source = *scene->mMaterials[i];
			auto material = std::make_shared<Material>(shader);

			aiColor3D color;
			if (source.Get(AI_MATKEY_COLOR_DIFFUSE, color) == AI_SUCCESS) {
				material->albedo = { color.r, color.g, color.b };
			}
			if (source.Get(AI_MATKEY_COLOR_SPECULAR, color) == AI_SUCCESS) {
				material->specularReflectance = (color.r + color.g + color.b) / 3.0f;
			}

			ai_real value;
			if (source.Get(AI_MATKEY_SHININESS, value) == AI_SUCCESS && value > 0) {
				material->shininess = static_cast<float>(value);
			}
			if (source.Get(AI_MATKEY_OPACITY, value) == AI_SUCCESS) {
				material->alpha = static_cast<float>(value);
				material->transparent = material->alpha < 1.0f;
			}

			aiString texturePath;
			if (source.GetTexture(aiTextureType_DIFFUSE, 0, &texturePath) == AI_SUCCESS) {
				const auto path = objPath.parent_path() / std::filesystem::path(texturePath.C_Str());

				std::string textureKey;
				if (Project::toRelative(path, textureKey)) {
					material->diffuseTexture = AssetManager::getTexture(textureKey);
				}
			}

			model.materials.push_back(std::move(material));
		}

		std::vector<Vertex> vertices;
		std::vector<unsigned int> indices;
		std::vector<SubMesh> submeshes;


		const auto cachePath = getCachePath(relativePath, ".model.cache");
		// Cache source mesh ordinals and resolve their current material slots on each load.
		const bool cacheHit = isCacheCurrent(cachePath, objPath)
			&& loadModelCache(cachePath, vertices, indices, submeshes)
			&& !vertices.empty() && !indices.empty() && !submeshes.empty()
			&& std::all_of(submeshes.begin(), submeshes.end(), [scene](const SubMesh& submesh) {
				return submesh.materialIndex >= 0
					&& static_cast<unsigned int>(submesh.materialIndex) < scene->mNumMeshes;
			});
		if (!cacheHit) {
			vertices.clear();
			indices.clear();
			submeshes.clear();
			scene = importer.ApplyPostProcessing(
				aiProcess_Triangulate | aiProcess_JoinIdenticalVertices | aiProcess_GenSmoothNormals);
			if (!scene || !scene->HasMeshes()) return {};

			for (unsigned int i = 0; i < scene->mNumMeshes; ++i) {
				const aiMesh& source = *scene->mMeshes[i];
				const auto vertexBase = static_cast<unsigned int>(vertices.size());
				const auto indexOffset = static_cast<unsigned int>(indices.size());

				for (unsigned int j = 0; j < source.mNumVertices; ++j) {
					Vertex vertex{};
					const aiVector3D& position = source.mVertices[j];
					vertex.position = { position.x, position.y, position.z };

					if (source.HasNormals()) {
						const aiVector3D& normal = source.mNormals[j];
						vertex.normal = { normal.x, normal.y, normal.z };
					}

					if (source.HasTextureCoords(0)) {
						const aiVector3D& uv = source.mTextureCoords[0][j];
						vertex.texCoord = { uv.x, uv.y };
					}

					vertices.push_back(vertex);
				}

				for (unsigned int j = 0; j < source.mNumFaces; ++j) {
					const aiFace& face = source.mFaces[j];
					if (face.mNumIndices == 3) {
						for (unsigned int k = 0; k < 3; ++k) {
							indices.push_back(vertexBase + face.mIndices[k]);
						}
					}
				}

				const auto indexCount = static_cast<unsigned int>(indices.size()) - indexOffset;
				if (indexCount > 0) {
					submeshes.push_back({ indexOffset, indexCount, static_cast<int>(i) });
				}
			}

			if (indices.empty()) return {};

			glm::vec3 minBounds = vertices.front().position;
			glm::vec3 maxBounds = minBounds;

			for (const Vertex& vertex : vertices) {
				minBounds = glm::min(minBounds, vertex.position);
				maxBounds = glm::max(maxBounds, vertex.position);
			}

			const glm::vec3 center = (minBounds + maxBounds) * 0.5f;
			const glm::vec3 size = maxBounds - minBounds;
			const float longestSide = glm::max(size.x, glm::max(size.y, size.z));
			const float scale = longestSide > 0.0f ? 1.0f / longestSide : 1.0f;

			for (Vertex& vertex : vertices) {
				vertex.position = (vertex.position - center) * scale;
			}

			saveModelCache(cachePath, vertices, indices, submeshes);
		}

		for (SubMesh& submesh : submeshes) {
			submesh.materialIndex = static_cast<int>(scene->mMeshes[submesh.materialIndex]->mMaterialIndex);
		}

		model.mesh = std::make_shared<Mesh>(std::move(vertices), std::move(indices));
		model.mesh->setSubMeshes(submeshes);
		model.mesh->setName(objPath.stem().u8string());
		return model;
	}
}
