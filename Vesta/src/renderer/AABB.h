#pragma once

#include <glm/glm.hpp>

struct AABB {
	glm::vec3 center{ 0.0f };
	glm::vec3 extents{ 0.0f };
};