#pragma once

#include <scene/components/Component.h>

#include <glm/glm.hpp>

class Archive;

class DirectionalLightComponent : public Component {
public:
    explicit DirectionalLightComponent(const Entity& entity) : Component(entity) {}

    // what addComponent<DirectionalLightComponent>(intensity, shadowDistance, ...) forwards to
    void init(float intensity = 1.0f, float shadowDistance = 30.0f, float shadowOrthoSize = 40.0f,
        float shadowNear = 0.1f, float shadowFar = 200.0f);

    glm::vec3 getColor() const;
    void setColor(const glm::vec3& color);

    float getIntensity() const;
    void setIntensity(float intensity);

    float getShadowDistance() const;
    void setShadowDistance(float shadowDistance);

    float getShadowOrthoSize() const;
    void setShadowOrthoSize(float shadowOrthoSize);

    float getShadowNear() const;
    void setShadowNear(float shadowNear);

    float getShadowFar() const;
    void setShadowFar(float shadowFar);

    bool getCastShadows() const;
    void setCastShadows(bool castShadows);

    void serialize(Archive& arch) const override;
    void deserialize(const Archive& arch) override;

    bool onAttach() { return true; }
    void onDetach() {}
};
