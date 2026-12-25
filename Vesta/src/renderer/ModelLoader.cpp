#include "ModelLoader.h"

#include <assimp/GltfMaterial.h>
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
#include <renderer/Mesh.h>
#include <renderer/Texture.h>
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

// Append the UV streams after the existing geometry payload
static void writeUVChannels(std::ofstream& file, const Mesh::UVChannels& channels) {
	const size_t count = channels.size();
	file.write(reinterpret_cast<const char*>(&count), sizeof(count));
	for (const auto& channel : channels)
		file.write(reinterpret_cast<const char*>(channel.data()), channel.size() * sizeof(glm::vec2));
}

static bool readUVChannels(std::ifstream& file, size_t remaining, size_t vertCount, Mesh::UVChannels& channels) {
	size_t count = 0;
	if (!vertCount || remaining < sizeof(count) ||
		!file.read(reinterpret_cast<char*>(&count), sizeof(count)) ||
		count > AI_MAX_NUMBER_OF_TEXTURECOORDS)
		return false;

	const size_t channelBytes = vertCount * sizeof(glm::vec2);
	remaining -= sizeof(count);
	if (remaining / channelBytes != count || remaining % channelBytes != 0) return false;

	channels.resize(count);
	for (auto& channel : channels) {
		channel.resize(vertCount);
		if (!file.read(reinterpret_cast<char*>(channel.data()), channelBytes)) return false;
	}
	return true;
}

static void saveCache(const std::filesystem::path& cachePath,
	const std::vector<Vertex>& vertices,
	const std::vector<unsigned int>& indices,
	const Mesh::UVChannels& uvChannels) {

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
	writeUVChannels(file, uvChannels);
}

// Checks if cache exists, if so load vertices and indices and return true, if not return false
static bool loadCache(const std::filesystem::path& cachePath,
	std::vector<Vertex>& vertices,
	std::vector<unsigned int>& indices,
	Mesh::UVChannels& uvChannels) {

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
	if (idxCount > payload / sizeof(unsigned int)) return false;
	payload -= idxCount * sizeof(unsigned int);

	vertices.resize(vertCount);
	indices.resize(idxCount);

	file.read(reinterpret_cast<char*>(vertices.data()), vertCount * sizeof(Vertex));
	file.read(reinterpret_cast<char*>(indices.data()), idxCount * sizeof(unsigned int));

	return readUVChannels(file, payload, vertCount, uvChannels);
}

static void saveModelCache(const std::filesystem::path& cachePath,
	const std::vector<Vertex>& vertices,
	const std::vector<unsigned int>& indices,
	const std::vector<SubMesh>& submeshes,
	const Mesh::UVChannels& uvChannels) {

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
	writeUVChannels(file, uvChannels);
}

static bool loadModelCache(const std::filesystem::path& cachePath,
	std::vector<Vertex>& vertices,
	std::vector<unsigned int>& indices,
	std::vector<SubMesh>& submeshes,
	Mesh::UVChannels& uvChannels) {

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
	if (subCount > payload / sizeof(SubMesh)) return false;
	payload -= subCount * sizeof(SubMesh);

	vertices.resize(vertCount);
	indices.resize(idxCount);
	submeshes.resize(subCount);

	file.read(reinterpret_cast<char*>(vertices.data()), vertCount * sizeof(Vertex));
	file.read(reinterpret_cast<char*>(indices.data()), idxCount * sizeof(unsigned int));
	file.read(reinterpret_cast<char*>(submeshes.data()), subCount * sizeof(SubMesh));

	return readUVChannels(file, payload, vertCount, uvChannels);
}

static std::shared_ptr<Texture> loadMaterialTexture(
	const aiMaterial& material, aiTextureType type,	const aiScene& scene,
	const std::filesystem::path& modelPath, Texture::ColorSpace colorSpace,
	Texture::TextureBinding& binding) {

	aiString texturePath;

	if (material.GetTexture(type, 0, &texturePath, nullptr, &binding.uvChannel) != AI_SUCCESS) {
		return nullptr;
	}

	aiUVTransform transform;
	if (material.Get(AI_MATKEY_UVTRANSFORM(type, 0), transform) == AI_SUCCESS) {
		binding.offset = { transform.mTranslation.x, transform.mTranslation.y };
		binding.scale = { transform.mScaling.x, transform.mScaling.y };
		binding.rotation = transform.mRotation;
	}

	const aiTexture* embedded = scene.GetEmbeddedTexture(texturePath.C_Str());

	if (embedded) {
		std::string modelKey;

		if (!Project::toRelative(modelPath, modelKey)) return nullptr;

		const std::string textureKey = modelKey + "#" + texturePath.C_Str();

		return AssetManager::getEmbeddedTexture(textureKey, reinterpret_cast<unsigned char*>(embedded->pcData),
			embedded->mWidth, embedded->mHeight, colorSpace);
	}

	const auto path = modelPath.parent_path() / std::filesystem::u8path(texturePath.C_Str());

	std::string textureKey;

	if (!Project::toRelative(path, textureKey)) {
		return nullptr;
	}

	return AssetManager::getTexture(textureKey, colorSpace);
}

static std::shared_ptr<Material> loadMaterial(
	const aiMaterial& source, const aiScene& scene, const std::filesystem::path& modelPath) {

	auto material = std::make_shared<Material>(AssetManager::getShader("pbr"));

	aiColor4D baseColor;
	if (source.Get(AI_MATKEY_BASE_COLOR, baseColor) == AI_SUCCESS ||
		source.Get(AI_MATKEY_COLOR_DIFFUSE, baseColor) == AI_SUCCESS) {
		material->baseColor = {	baseColor.r, baseColor.g, baseColor.b, baseColor.a };
	}

	source.Get(AI_MATKEY_METALLIC_FACTOR, material->metallic);
	if (source.Get(AI_MATKEY_ROUGHNESS_FACTOR, material->roughness) != AI_SUCCESS) {

		float shininess;
		// tries to approximate roughness from a possible shininess parameter if roughness doesn't exist
		if (source.Get(AI_MATKEY_SHININESS, shininess) == AI_SUCCESS) {
			material->roughness = std::sqrt(2.0f / (std::max(shininess, 0.0f) + 2.0f));
		}
	}

	aiColor3D emissive;
	if (source.Get(AI_MATKEY_COLOR_EMISSIVE, emissive) == AI_SUCCESS) {
		material->emissive = { emissive.r, emissive.g, emissive.b };
	}

	source.Get(AI_MATKEY_GLTF_TEXTURE_SCALE(aiTextureType_NORMALS, 0), material->normalScale);
	source.Get(AI_MATKEY_GLTF_TEXTURE_STRENGTH(aiTextureType_LIGHTMAP, 0), material->occlusionStrength);

	int doubleSided = 0;
	source.Get(AI_MATKEY_TWOSIDED, doubleSided);
	material->doubleSided = doubleSided != 0;

	aiString alphaMode;
	if (source.Get(AI_MATKEY_GLTF_ALPHAMODE, alphaMode) == AI_SUCCESS) {
		const std::string mode = alphaMode.C_Str();

		if (mode == "MASK") {
			material->alphaMode = Material::AlphaMode::Mask;
		}
		else if (mode == "BLEND") {
			material->alphaMode = Material::AlphaMode::Blend;
		}
	}
	else {
		float opacity;

		if (source.Get(AI_MATKEY_OPACITY, opacity) == AI_SUCCESS) {
			material->baseColor.a = opacity;

			if (opacity < 1.0f)
				material->alphaMode = Material::AlphaMode::Blend;
		}
	}

	source.Get(AI_MATKEY_GLTF_ALPHACUTOFF, material->alphaCutoff);

	auto loadMap = [&](aiTextureType type, Texture::ColorSpace colorSpace) {
		Texture::TextureBinding binding;
		binding.texture = loadMaterialTexture(source, type, scene, modelPath, colorSpace, binding);
		return binding;
	};

	material->baseColorMap = loadMap(aiTextureType_BASE_COLOR, Texture::ColorSpace::SRGB);
	material->metallicRoughnessMap = loadMap(aiTextureType_METALNESS, Texture::ColorSpace::Linear);
	material->normalMap = loadMap(aiTextureType_NORMALS, Texture::ColorSpace::Linear);
	material->occlusionMap = loadMap(aiTextureType_LIGHTMAP, Texture::ColorSpace::Linear);
	material->emissiveMap = loadMap(aiTextureType_EMISSIVE, Texture::ColorSpace::SRGB);

	if (!material->baseColorMap.texture) {
		material->baseColorMap = loadMap(aiTextureType_DIFFUSE, Texture::ColorSpace::SRGB);
	}

	return material;
}

namespace ModelLoader {

	constexpr unsigned int pFlags = aiProcess_Triangulate |	aiProcess_JoinIdenticalVertices |
		aiProcess_GenSmoothNormals | aiProcess_CalcTangentSpace | aiProcess_PreTransformVertices;

	std::shared_ptr<Mesh> loadMesh(const std::string& relativePath, bool forceLoadNew) {
		std::filesystem::path objPath;
		if (!Project::resolve(relativePath, objPath)) {
			return {};
		}

		Assimp::Importer importer;
		const aiScene* scene = importer.ReadFile(objPath.u8string(), pFlags);

		if (!scene || !scene->HasMeshes()) {
			std::cerr << "OBJ load failed: \"" << relativePath << "\" is not a path inside the project" << std::endl;
			return {};
		}

		std::filesystem::path cachePath = getCachePath(relativePath, ".mesh.cache");

		std::vector<Vertex> vertices;
		std::vector<unsigned int> indices;
		Mesh::UVChannels uvChannels;
		if (!forceLoadNew && isCacheCurrent(cachePath, objPath) && loadCache(cachePath, vertices, indices, uvChannels)) {
			return std::make_shared<Mesh>(std::move(vertices), std::move(indices), std::move(uvChannels));
		}
		vertices.clear();
		indices.clear();
		uvChannels.clear();

		unsigned int maxUVChannels = 0;
		size_t totalVertices = 0;

		for (unsigned int i = 0; i < scene->mNumMeshes; ++i) {
			const aiMesh& source = *scene->mMeshes[i];

			maxUVChannels = std::max(maxUVChannels, source.GetNumUVChannels());

			totalVertices += source.mNumVertices;
		}

		vertices.reserve(totalVertices);
		uvChannels.resize(maxUVChannels);

		for (auto& channel : uvChannels) {
			channel.reserve(totalVertices);
		}

		for (unsigned int i = 0; i < scene->mNumMeshes; ++i) {
			const aiMesh& source = *scene->mMeshes[i];
			const unsigned int vertexBase = static_cast<unsigned int>(vertices.size());
			const unsigned int indexOffset = static_cast<unsigned int>(indices.size());

			for (unsigned int j = 0; j < source.mNumVertices; ++j) {
				Vertex vertex{};
				const aiVector3D& position = source.mVertices[j];
				vertex.position = { position.x, position.y, position.z };

				if (source.HasNormals()) {
					const aiVector3D& normal = source.mNormals[j];
					vertex.normal = { normal.x, normal.y, normal.z };
				}

				// populate uv channels
				for (unsigned int channel = 0; channel < maxUVChannels; ++channel) {
					if (source.HasTextureCoords(channel)) {
						const aiVector3D& uv = source.mTextureCoords[channel][j];
						uvChannels[channel].emplace_back(uv.x, uv.y);
					}
					else {
						// padding for size alignment
						uvChannels[channel].emplace_back(0.0f, 0.0f);
					}
				}

				if (source.HasTangentsAndBitangents()) {
					const auto& t = source.mTangents[j];
					const auto& b = source.mBitangents[j];

					glm::vec3 tangent(t.x, t.y, t.z);
					glm::vec3 bitangent(b.x, b.y, b.z);

					float handedness = glm::dot(glm::cross(vertex.normal, tangent), bitangent) < 0.0f ? -1.0f : 1.0f;

					vertex.tangent = glm::vec4(tangent, handedness);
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

		saveCache(cachePath, vertices, indices, uvChannels);
		auto mesh = std::make_shared<Mesh>(std::move(vertices), std::move(indices), std::move(uvChannels));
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
		model.materials.reserve(scene->mNumMaterials);

		for (unsigned int i = 0; i < scene->mNumMaterials; ++i) {
			model.materials.push_back(
				std::move(loadMaterial(*scene->mMaterials[i], *scene, objPath))
			);
		}

		std::vector<Vertex> vertices;
		std::vector<unsigned int> indices;
		std::vector<SubMesh> submeshes;
		Mesh::UVChannels uvChannels;


		const auto cachePath = getCachePath(relativePath, ".model.cache");
		// Cache source mesh ordinals and resolve their current material slots on each load.
		const bool cacheHit = isCacheCurrent(cachePath, objPath)
			&& loadModelCache(cachePath, vertices, indices, submeshes, uvChannels)
			&& !vertices.empty() && !indices.empty() && !submeshes.empty()
			&& std::all_of(submeshes.begin(), submeshes.end(), [scene](const SubMesh& submesh) {
				return submesh.materialIndex >= 0
					&& static_cast<unsigned int>(submesh.materialIndex) < scene->mNumMeshes;
			});

		if (!cacheHit) {
			vertices.clear();
			indices.clear();
			submeshes.clear();
			scene = importer.ApplyPostProcessing(pFlags);
			if (!scene || !scene->HasMeshes()) return {};

			unsigned int maxUVChannels = 0;
			for (unsigned int i = 0; i < scene->mNumMeshes; ++i)
				maxUVChannels = std::max(maxUVChannels, scene->mMeshes[i]->GetNumUVChannels());

			uvChannels.clear();
			uvChannels.resize(maxUVChannels);

			for (unsigned int i = 0; i < scene->mNumMeshes; ++i) {
				const aiMesh& source = *scene->mMeshes[i];
				const unsigned int vertexBase = static_cast<unsigned int>(vertices.size());
				const unsigned int indexOffset = static_cast<unsigned int>(indices.size());

				for (unsigned int j = 0; j < source.mNumVertices; ++j) {
					Vertex vertex{};
					const aiVector3D& position = source.mVertices[j];
					vertex.position = { position.x, position.y, position.z };

					if (source.HasNormals()) {
						const aiVector3D& normal = source.mNormals[j];
						vertex.normal = { normal.x, normal.y, normal.z };
					}

					// populate uv channels
					for (unsigned int channel = 0; channel < maxUVChannels; ++channel) {
						if (source.HasTextureCoords(channel)) {
							const aiVector3D& uv = source.mTextureCoords[channel][j];
							uvChannels[channel].emplace_back(uv.x, uv.y);
						}
						else {
							// padding for size alignment
							uvChannels[channel].emplace_back(0.0f, 0.0f);
						}
					}

					if (source.HasTangentsAndBitangents()) {
						const auto& t = source.mTangents[j];
						const auto& b = source.mBitangents[j];

						glm::vec3 tangent(t.x, t.y, t.z);
						glm::vec3 bitangent(b.x, b.y, b.z);

						float handedness = glm::dot(glm::cross(vertex.normal, tangent), bitangent) < 0.0f ? -1.0f : 1.0f;

						vertex.tangent = glm::vec4(tangent, handedness);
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

				const unsigned int indexCount = static_cast<unsigned int>(indices.size()) - indexOffset;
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

			saveModelCache(cachePath, vertices, indices, submeshes, uvChannels);
		}

		for (SubMesh& submesh : submeshes) {
			submesh.materialIndex = static_cast<int>(scene->mMeshes[submesh.materialIndex]->mMaterialIndex);
		}

		model.mesh = std::make_shared<Mesh>(std::move(vertices), std::move(indices), std::move(uvChannels));
		model.mesh->setSubMeshes(submeshes);
		model.mesh->setName(objPath.stem().u8string());
		return model;
	}
}
