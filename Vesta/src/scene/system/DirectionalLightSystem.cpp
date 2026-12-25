#include "DirectionalLightSystem.h"

#include <persistence/Archive.h>

namespace DirectionalLightSystem {

    void serialize(const DirectionalLight& light, Archive& arch) {
        arch.set("color", light.color);
        arch.set("intensity", light.intensity);

        arch.set("shadowDistance", light.shadowDistance);
        arch.set("shadowOrthoSize", light.shadowOrthoSize);
        arch.set("shadowNear", light.shadowNear);
        arch.set("shadowFar", light.shadowFar);

        arch.set("castShadows", light.castShadows);
    }

    void deserialize(DirectionalLight& light, const Archive& arch) {
        if (!arch.get("color", light.color)) light.color = glm::vec3(1.0f);
        if (!arch.get("intensity", light.intensity)) light.intensity = 1.0f;

        if (!arch.get("shadowDistance", light.shadowDistance)) light.shadowDistance = 30.0f;
        if (!arch.get("shadowOrthoSize", light.shadowOrthoSize)) light.shadowOrthoSize = 40.0f;
        if (!arch.get("shadowNear", light.shadowNear)) light.shadowNear = 0.1f;
        if (!arch.get("shadowFar", light.shadowFar)) light.shadowFar = 200.0f;

        if (!arch.get("castShadows", light.castShadows)) light.castShadows = true;
    }
}
