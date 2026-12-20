#pragma once

#include <renderer/Mesh.h>

#include <filesystem>
#include <string>
#include <memory>

struct LoadedModel;
struct Vertex;
class Material;

namespace ModelLoader {
	std::shared_ptr<Mesh> loadMesh(const std::string& relativePath, bool forceLoadNew = false);
	LoadedModel loadModel(const std::string& relativePath);
}