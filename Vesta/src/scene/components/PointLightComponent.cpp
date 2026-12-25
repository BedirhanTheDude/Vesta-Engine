#include <scene/components/PointLightComponent.h>

#include <scene/components/PointLight.h>
#include <scene/components/ProxyUtil.h>
#include <scene/system/PointLightSystem.h>

#include <scene/components/ComponentFactory.h>
#include <persistence/Archive.h>

#include <glm/glm.hpp>

REGISTER(PointLightComponent);

void PointLightComponent::init(float intensity, float range) {
    PointLight* light = resolveComponent<PointLight>(entity);
    if (!light) return;

    light->intensity = intensity;
    light->range = range;
}

glm::vec3 PointLightComponent::getColor() const {
    PointLight* light = resolveComponent<PointLight>(entity);
    return light ? light->color : glm::vec3(1.0f);
}

void PointLightComponent::setColor(const glm::vec3& color) {
    if (PointLight* light = resolveComponent<PointLight>(entity)) light->color = color;
}

float PointLightComponent::getIntensity() const {
    PointLight* light = resolveComponent<PointLight>(entity);
    return light ? light->intensity : 1.0f;
}

void PointLightComponent::setIntensity(float intensity) {
    if (PointLight* light = resolveComponent<PointLight>(entity)) light->intensity = intensity;
}

float PointLightComponent::getRange() const {
    PointLight* light = resolveComponent<PointLight>(entity);
    return light ? light->range : 10.0f;
}

void PointLightComponent::setRange(float range) {
    if (PointLight* light = resolveComponent<PointLight>(entity)) light->range = range;
}

void PointLightComponent::serialize(Archive& arch) const {
    if (PointLight* light = resolveComponent<PointLight>(entity))
        PointLightSystem::serialize(*light, arch);
}

void PointLightComponent::deserialize(const Archive& arch) {
    if (PointLight* light = resolveComponent<PointLight>(entity))
        PointLightSystem::deserialize(*light, arch);
}
