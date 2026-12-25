#include "CameraSystem.h"

#include <scene/system/TransformSystem.h>

#include <persistence/Archive.h>

#include <glm/gtc/matrix_transform.hpp>

namespace CameraSystem {

    glm::mat4 getViewMatrix(const Transform& transform, Scene* scene) {
        glm::vec3 position = TransformSystem::getWorldPosition(transform, scene);

        glm::quat rotation = TransformSystem::getWorldRotationQuat(transform, scene);

        glm::mat4 rot = glm::mat4_cast(rotation);
        glm::mat4 trans = glm::translate(glm::mat4(1.0f), position);

        return glm::inverse(trans * rot);
    }

    glm::mat4 getProjectionMatrix(const Camera& camera) {
        return glm::perspective(glm::radians(camera.fov), camera.aspect, camera.nearPlane, camera.farPlane);
    }

    void serialize(const Camera& camera, Archive& arch) {
        arch.set("fov", camera.fov);
        arch.set("aspect", camera.aspect);
        arch.set("near", camera.nearPlane);
        arch.set("far", camera.farPlane);
        arch.set("exposureEV", camera.exposureEV);
    }

    void deserialize(Camera& camera, const Archive& arch) {
        if (!arch.get("fov", camera.fov)) camera.fov = 70.0f;
        if (!arch.get("aspect", camera.aspect)) camera.aspect = 1.25f;
        if (!arch.get("near", camera.nearPlane)) camera.nearPlane = 0.1f;
        if (!arch.get("far", camera.farPlane)) camera.farPlane = 100.0f;
        if (!arch.get("exposureEV", camera.exposureEV)) camera.exposureEV = 0.0f;
    }
}
