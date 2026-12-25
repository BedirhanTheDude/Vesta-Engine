#pragma once

#include <glm/glm.hpp>

struct DirectionalLight {
	glm::vec3 color = glm::vec3(1.0f);
	float intensity = 1.0f;

	float shadowDistance = 30.0f;
	float shadowOrthoSize = 40.0f;
	float shadowNear = 0.1f;
	float shadowFar = 200.0f;

	bool castShadows = true;
};
