#pragma once

#include <glm/glm.hpp>

struct PointLight {
	glm::vec3 color = glm::vec3(1.0f, 1.0f, 1.0f);
	float intensity = 1.0f;
	float range = 10.0f;
};
