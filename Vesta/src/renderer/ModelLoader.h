#pragma once

#include <string>
#include <memory>

class Mesh;
struct LoadedModel;

namespace ModelLoader {
	std::shared_ptr<Mesh> loadMesh(const std::string& relativePath, bool forceLoadNew = false);
	LoadedModel loadModel(const std::string& relativePath);
}