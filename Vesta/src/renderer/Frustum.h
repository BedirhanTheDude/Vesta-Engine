#pragma once

#include <glm/glm.hpp>

struct Frustum {
    // ax + by + cz + d = 0
    // vec4{ a, b, c, d }
    glm::vec4 planes[6];

	enum class Intersection {
		Outside,
		Intersecting,
		Inside
	};

    explicit Frustum(const glm::mat4& viewProjection)
    {
        const glm::mat4 m = glm::transpose(viewProjection);

        planes[0] = m[3] + m[0]; // Left
        planes[1] = m[3] - m[0]; // Right
        planes[2] = m[3] + m[1]; // Bottom
        planes[3] = m[3] - m[1]; // Top
        planes[4] = m[3] + m[2]; // Near
        planes[5] = m[3] - m[2]; // Far
    }

    Intersection test(const AABB& bounds) const {
        bool fullyInside = true;

        for (const glm::vec4& plane : planes) {
            const glm::vec3 normal(plane);
            
            const float distance = glm::dot(normal, bounds.center) + plane.w; // D = n.p + d

            const float radius = glm::dot(glm::abs(normal), bounds.extents);

            if (distance + radius < 0.0f)
                return Intersection::Outside;

            if (distance - radius < 0.0f)
                fullyInside = false;
        }

        return fullyInside ? Intersection::Inside : Intersection::Intersecting;
    }
};