#pragma once

#include <scene/components/Component.h>

#include <glm/glm.hpp>

class Archive;

class PointLightComponent : public Component {
public:
    explicit PointLightComponent(const Entity& entity) : Component(entity) {}

    // what addComponent<PointLightComponent>(ambient, diffuse, ...) forwards to
    void init(float intensity = 1.0f, float range = 10.0f);

    glm::vec3 getColor() const;
    void setColor(const glm::vec3& color);

    float getIntensity() const;
    void setIntensity(float intensity);

    float getRange() const;
    void setRange(float range);

    void serialize(Archive& arch) const override;
    void deserialize(const Archive& arch) override;

    bool onAttach() { return true; }
    void onDetach() {}
};
