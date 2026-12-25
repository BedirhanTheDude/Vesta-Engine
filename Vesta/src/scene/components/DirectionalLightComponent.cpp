#include <scene/components/DirectionalLightComponent.h>

#include <glm/glm.hpp>

#include <scene/Entity.h>

#include <scene/components/DirectionalLight.h>
#include <scene/components/Transform.h>
#include <scene/components/ProxyUtil.h>
#include <scene/system/DirectionalLightSystem.h>

#include <scene/components/ComponentFactory.h>
#include <persistence/Archive.h>

REGISTER(DirectionalLightComponent);

void DirectionalLightComponent::init(float intensity, float shadowDistance, float shadowOrthoSize,
    float shadowNear, float shadowFar) {
    DirectionalLight* light = resolveComponent<DirectionalLight>(entity);
    if (!light) return;

    light->intensity = intensity;

    light->shadowDistance = shadowDistance;
    light->shadowOrthoSize = shadowOrthoSize;
    light->shadowNear = shadowNear;
    light->shadowFar = shadowFar;
}

glm::vec3 DirectionalLightComponent::getColor() const {
    DirectionalLight* light = resolveComponent<DirectionalLight>(entity);
    return light ? light->color : glm::vec3(1.0f);
}

void DirectionalLightComponent::setColor(const glm::vec3& color) {
    if (DirectionalLight* light = resolveComponent<DirectionalLight>(entity)) light->color = color;
}

float DirectionalLightComponent::getIntensity() const {
    DirectionalLight* light = resolveComponent<DirectionalLight>(entity);
    return light ? light->intensity : 1.0f;
}

void DirectionalLightComponent::setIntensity(float intensity) {
    if (DirectionalLight* light = resolveComponent<DirectionalLight>(entity)) light->intensity = intensity;
}

float DirectionalLightComponent::getShadowDistance() const {
    DirectionalLight* light = resolveComponent<DirectionalLight>(entity);
    return light ? light->shadowDistance : 30.0f;
}

void DirectionalLightComponent::setShadowDistance(float shadowDistance) {
    if (DirectionalLight* light = resolveComponent<DirectionalLight>(entity)) light->shadowDistance = shadowDistance;
}

float DirectionalLightComponent::getShadowOrthoSize() const {
    DirectionalLight* light = resolveComponent<DirectionalLight>(entity);
    return light ? light->shadowOrthoSize : 40.0f;
}

void DirectionalLightComponent::setShadowOrthoSize(float shadowOrthoSize) {
    if (DirectionalLight* light = resolveComponent<DirectionalLight>(entity)) light->shadowOrthoSize = shadowOrthoSize;
}

float DirectionalLightComponent::getShadowNear() const {
    DirectionalLight* light = resolveComponent<DirectionalLight>(entity);
    return light ? light->shadowNear : 0.1f;
}

void DirectionalLightComponent::setShadowNear(float shadowNear) {
    if (DirectionalLight* light = resolveComponent<DirectionalLight>(entity)) light->shadowNear = shadowNear;
}

float DirectionalLightComponent::getShadowFar() const {
    DirectionalLight* light = resolveComponent<DirectionalLight>(entity);
    return light ? light->shadowFar : 200.0f;
}

void DirectionalLightComponent::setShadowFar(float shadowFar) {
    if (DirectionalLight* light = resolveComponent<DirectionalLight>(entity)) light->shadowFar = shadowFar;
}

bool DirectionalLightComponent::getCastShadows() const {
    DirectionalLight* light = resolveComponent<DirectionalLight>(entity);
    return light ? light->castShadows : true;
}

void DirectionalLightComponent::setCastShadows(bool castShadows) {
    if (DirectionalLight* light = resolveComponent<DirectionalLight>(entity)) light->castShadows = castShadows;
}

void DirectionalLightComponent::serialize(Archive& arch) const {
    if (DirectionalLight* light = resolveComponent<DirectionalLight>(entity))
        DirectionalLightSystem::serialize(*light, arch);
}

void DirectionalLightComponent::deserialize(const Archive& arch) {
    if (DirectionalLight* light = resolveComponent<DirectionalLight>(entity))
        DirectionalLightSystem::deserialize(*light, arch);
}
