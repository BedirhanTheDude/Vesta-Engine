#include "PointLightSystem.h"

#include <persistence/Archive.h>

#include <glm/glm.hpp>

namespace PointLightSystem {

    void serialize(const PointLight& light, Archive& arch) {
        arch.set("color", light.color);
        arch.set("intensity", light.intensity);
        arch.set("range", light.range);
    }

    void deserialize(PointLight& light, const Archive& arch) {
        if (!arch.get("color", light.color)) light.color = glm::vec3(1.0f);
        if (!arch.get("intensity", light.intensity)) light.intensity = 1.0f;
        if (!arch.get("range", light.range)) light.range = 10.0f;
    }
}
