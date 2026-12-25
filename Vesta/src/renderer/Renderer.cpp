#include "Renderer.h"

#include <memory>
#include <vector>
#include <algorithm>

#include <scene/Scene.h>
#include <scene/Entity.h>

#include <scene/components/Transform.h>
#include <scene/components/MeshData.h>
#include <scene/components/MaterialData.h>

#include <scene/system/RenderingSystem.h>

#include <renderer/ShaderProgram.h>
#include <renderer/Mesh.h>
#include <renderer/Material.h>
#include <renderer/Frustum.h>

#include <glad/glad.h>

#include <cstdint>
#include <iostream>


// DO NOT change order of this struct pls, memory alignment may break
struct alignas(16) PointLightGPU {
	glm::vec3 position;
	float range;

	glm::vec3 color;
	float intensity;
};
static_assert(sizeof(PointLightGPU) == 32, "PointLightGPU must match the std430 PointLight layout");
static_assert(offsetof(PointLightGPU, color) == 16, "vec3 members must start on 16-byte boundaries");

static bool hasAnyTransparent(const MaterialData& materials) {
	for (const auto& material : materials.materials) {
		if (material && material->alphaMode == Material::AlphaMode::Blend) return true;
	}
	return false;
}

static Material* getMaterial(const MaterialData& materials, int index) {
	if (index < 0 || index >= static_cast<int>(materials.materials.size()))
		return nullptr;
	return materials.materials[index].get();
}

struct FrameData {
	glm::mat4 view;
	glm::mat4 proj;
	glm::mat4 viewProjection;
	glm::vec3 cameraPosition;

	const RenderingSystem::DirectionalLightData* dirLightData;

	uint32_t pointLightCount;
	ShadowParams shadow;

	uint64_t epoch; // identifies this render() call, a program that already saw it has the values above

	// what the draw calls have already set up, so they can skip redundant work
	unsigned int currentProgram = 0;               // program bound by the last draw
	const Material* lastMaterial = nullptr;        // material applied by the last draw
};

struct TransparentDraw {
	float distance;
	const glm::mat4* model;
	const MeshData* mesh;
	const MaterialData* materials;
};

/* Texture Slot Layout
* 
* 0: Base Color Map
* 1: Metallic-Roughness Map
* 2: Normal Map
* 3: Occlusion Map
* 4: Emissive Map
* 5: Shadow Map
*/

static const int SHADOW_TEXTURE_UNIT = 5;

static void applyFrameUniforms(const ShaderProgram& shader, const FrameData& frame) {
	shader.setMat4("uView", frame.view);
	shader.setMat4("uProj", frame.proj);
	shader.setVec3("uViewPos", frame.cameraPosition);

	shader.setMat4("uLightSpaceMatrix", frame.shadow.lightSpaceMatrix);
	shader.setFloat("uShadowTexelSize", frame.shadow.texelWorldSize);
	shader.setFloat("uShadowDepthRange", frame.shadow.depthRange);
	shader.setInt("uShadowMap", SHADOW_TEXTURE_UNIT);

	if (frame.dirLightData->hasDirLight) {
		shader.setBool("uHasDirectionalLight", true);
		shader.setVec3("uDirectionalLight.direction", frame.dirLightData->direction);
		shader.setVec3("uDirectionalLight.color", frame.dirLightData->color);
		shader.setFloat("uDirectionalLight.intensity", frame.dirLightData->intensity);
		shader.setBool("uDirectionalLight.castShadows", frame.dirLightData->castShadows);
	}
	else {
		shader.setBool("uHasDirectionalLight", false);
	}

	shader.setInt("uPointLightCount", frame.pointLightCount);
}

Renderer::Renderer() {
	initShadowMap();

	depthShader = std::make_unique<ShaderProgram>("depth", ShaderProgram::getEngineShaderDirectory() / "depth");
	tonemapShader = std::make_unique<ShaderProgram>("tonemap", ShaderProgram::getEngineShaderDirectory() / "tonemap");
	bloomShader = std::make_unique<ShaderProgram>("bloom", ShaderProgram::getEngineShaderDirectory() / "bloom");

	glGenVertexArrays(1, &fullscreenVAO);
}

Renderer::~Renderer() {
	if (shadowFBO) glDeleteFramebuffers(1, &shadowFBO);
	if (shadowDepthTexture) glDeleteTextures(1, &shadowDepthTexture);
	if (lightSSBO) glDeleteBuffers(1, &lightSSBO);
	if (fullscreenVAO) glDeleteVertexArrays(1, &fullscreenVAO);
}

void Renderer::initShadowMap() {
	glGenFramebuffers(1, &shadowFBO);

	glGenTextures(1, &shadowDepthTexture);
	glBindTexture(GL_TEXTURE_2D, shadowDepthTexture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT,
		SHADOW_WIDTH, SHADOW_HEIGHT, 0,
		GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
	float borderColor[] = { 1.0f, 1.0f, 1.0f, 1.0f };
	glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderColor);

	glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
							GL_TEXTURE_2D, shadowDepthTexture, 0);

	glDrawBuffer(GL_NONE);
	glReadBuffer(GL_NONE);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::render(const Scene& scene, RenderTarget& renderTarget) {
	const RenderingSystem::SceneRenderView* renderView = RenderingSystem::getSceneRenderView(scene);
	
	RenderingSystem::CameraData cameraData;
	bool gotData = RenderingSystem::getActiveCameraData(scene, cameraData);

	if (gotData) {
		render(*renderView, renderTarget, cameraData);
	}
}

void Renderer::render(const Scene& scene, RenderTarget& renderTarget, const glm::mat4& view, const glm::mat4& proj, float exposureEV) {
	const RenderingSystem::SceneRenderView* renderView = RenderingSystem::getSceneRenderView(scene);
	render(*renderView, renderTarget, RenderingSystem::CameraData{ view, proj, exposureEV });
}

void Renderer::render(const RenderingSystem::SceneRenderView& renderView, RenderTarget& renderTarget, const RenderingSystem::CameraData& cameraData) {
	if (!renderView.isRenderable) return;

	renderTarget.output.Bind();

	GLint viewport[4];
	glGetIntegerv(GL_VIEWPORT, viewport);

	GLint previousFBO;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFBO);

	glm::mat4 inverseView = glm::inverse(cameraData.view);
	glm::vec3 camPos = glm::vec3(inverseView[3]);
	glm::vec3 camForward = -glm::normalize(glm::vec3(inverseView[2]));

	// the members keep their capacity between frames, nothing is allocated here in the steady state
	std::vector<PointLightGPU>& pointLights = pointLightScratch;
	pointLights.clear();

	for (auto item : renderView.pointLightData) {
		PointLightGPU pointLight;
		pointLight.position = item.position;
		pointLight.range = item.range;

		pointLight.color = item.color;
		pointLight.intensity = item.intensity;

		pointLights.push_back(pointLight);
	}

	const RenderingSystem::DirectionalLightData& dirLightData = renderView.dirLightData;

	ShadowParams shadow{ glm::mat4(1.0f), 1.0f, 1.0f };

	if (dirLightData.hasDirLight) {
		const auto frustum = renderView.shadowData.frustum;

		shadow.lightSpaceMatrix = std::move(renderView.shadowData.lightSpaceMatrix);
		shadow.texelWorldSize = frustum.size / static_cast<float>(SHADOW_WIDTH);
		shadow.depthRange = frustum.farPlane - frustum.nearPlane;

		glViewport(0, 0, SHADOW_WIDTH, SHADOW_HEIGHT);
		glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
		glClear(GL_DEPTH_BUFFER_BIT);
		glEnable(GL_DEPTH_TEST);

		depthShader->use();
		depthShader->setMat4("uLightSpaceMatrix", shadow.lightSpaceMatrix);

		for (const RenderingSystem::Renderable& renderable : renderView.renderables) {
			drawEntityDepth(renderable.model, renderable.mesh, shadow.lightSpaceMatrix);
		}

		glBindFramebuffer(GL_FRAMEBUFFER, previousFBO);
	}

	renderTarget.hdr.Bind();
	glEnable(GL_DEPTH_TEST);
	glClearColor(clearColor.r, clearColor.g, clearColor.b, clearColor.a);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	std::vector<TransparentDraw>& transparentDraws = transparentDrawScratch;
	transparentDraws.clear();

	glEnable(GL_CULL_FACE);

	FrameData frame;
	frame.epoch = ++frameEpoch;
	frame.view = cameraData.view;
	frame.proj = cameraData.proj;
	frame.viewProjection = cameraData.proj * cameraData.view;
	frame.cameraPosition = camPos;
	frame.dirLightData = &renderView.dirLightData;
	frame.pointLightCount = static_cast<int>(pointLights.size());
	frame.shadow = shadow;

	// once for the whole frame: the lights and the shadow map are the same for every draw call below
	uploadPointLights(pointLights);

	glActiveTexture(GL_TEXTURE0 + SHADOW_TEXTURE_UNIT);
	glBindTexture(GL_TEXTURE_2D, shadowDepthTexture);
	glActiveTexture(GL_TEXTURE0);

	for (const RenderingSystem::Renderable& renderable : renderView.renderables) {

		drawEntity(renderable.model, renderable.mesh, renderable.material, frame, false);

		if (hasAnyTransparent(renderable.material)) {
			glm::vec3 worldPosition = renderable.model[3];
			transparentDraws.push_back({ glm::length(worldPosition - camPos), &renderable.model, &renderable.mesh, &renderable.material });
		}
	}

	// farthest first
	std::sort(transparentDraws.begin(), transparentDraws.end(),
		[](const TransparentDraw& a, const TransparentDraw& b) { return a.distance > b.distance; });

	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glDepthMask(GL_FALSE);

	for (const TransparentDraw& draw : transparentDraws) {
		drawEntity(*draw.model, *draw.mesh, *draw.materials, frame, true);
	}

	glDepthMask(GL_TRUE);
	glDisable(GL_BLEND);
	glDisable(GL_DEPTH_TEST);

	renderBloom(renderTarget);

	glBindFramebuffer(GL_FRAMEBUFFER, previousFBO);
	glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);

	tonemapShader->use();
	tonemapShader->setFloat("uBloomStrength", 0.04f);
	tonemapShader->setFloat("uExposureEV", cameraData.exposureEV);
	tonemapShader->setInt("uToneMapOperator", 1);

	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, renderTarget.hdr.GetColorAttachment());

	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, renderTarget.bloom[0].GetColorAttachment());

	glActiveTexture(GL_TEXTURE0);

	glBindVertexArray(fullscreenVAO);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glBindVertexArray(0);

	glEnable(GL_DEPTH_TEST);
}

void Renderer::renderBloom(RenderTarget& target) {
	constexpr int iterations = 6;

	bloomShader->use();

	glActiveTexture(GL_TEXTURE0);
	glBindVertexArray(fullscreenVAO);

	// extract bright pixels
	target.bloom[0].Bind();

	bloomShader->setBool("uExtract", true);
	bloomShader->setFloat("uThreshold", 0.75f);

	glBindTexture(GL_TEXTURE_2D, target.hdr.GetColorAttachment());
	glDrawArrays(GL_TRIANGLES, 0, 3);

	// blur
	bloomShader->setBool("uExtract", false);

	for (int i = 0; i < iterations; ++i) {
		// horizontal
		target.bloom[1].Bind();

		bloomShader->setBool("uHorizontal", true);

		glBindTexture(GL_TEXTURE_2D, target.bloom[0].GetColorAttachment());
		glDrawArrays(GL_TRIANGLES, 0, 3);

		// vertical
		target.bloom[0].Bind();

		bloomShader->setBool("uHorizontal", false);

		glBindTexture(GL_TEXTURE_2D, target.bloom[1].GetColorAttachment());
		glDrawArrays(GL_TRIANGLES, 0, 3);
	}
	// final result is in target.bloom[0]
	glBindVertexArray(0);
}

void Renderer::uploadPointLights(const std::vector<PointLightGPU>& pointLights) const {
	if (pointLights.empty()) {
		glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, 0);
		return;
	}

	if (lightSSBO == 0)
		glGenBuffers(1, &lightSSBO);

	glBindBuffer(GL_SHADER_STORAGE_BUFFER, lightSSBO);
	glBufferData(GL_SHADER_STORAGE_BUFFER,
		pointLights.size() * sizeof(PointLightGPU),
		pointLights.data(),
		GL_DYNAMIC_DRAW);

	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, lightSSBO);
}

void Renderer::drawEntity(const glm::mat4& model,
	const MeshData& mesh,
	const MaterialData& materials,
	FrameData& frame,
	bool transparentOnly) const {

	if (!mesh.mesh) return;

	auto drawWithMaterial = [&](Material& material) {
		ShaderProgram& shader = *material.shader;
		unsigned int programID = shader.getID();

		if (frame.currentProgram != programID) {
			shader.use();
			frame.currentProgram = programID;
		}

		// first time this program is used in this render() call: give it the frame's uniforms
		if (shader.beginEpoch(frame.epoch))
			applyFrameUniforms(shader, frame);

		// consecutive draws with the same material
		// keep the uniforms and the diffuse texture binding the previous draw set
		if (frame.lastMaterial != &material) {
			material.apply();
			frame.lastMaterial = &material;
		}

		shader.setMat4("uModel", model);
	};

	// frustum is initialized in local space (hence the "* model")
	const Frustum frustum(frame.viewProjection * model);
	
	// cull if outside
	const Frustum::Intersection visibility = frustum.test(mesh.mesh->getBounds());
	if (visibility == Frustum::Intersection::Outside) {
		return;
	}

	// we further test individual submeshes if the AABB is not fully inside
	const bool testSubMeshes = visibility == Frustum::Intersection::Intersecting;
	const auto& submeshes = mesh.mesh->getSubMeshes();

	if (submeshes.empty()) {
		Material* mat = getMaterial(materials, 0);
		if (!mat || !mat->shader) return;
		if (transparentOnly != (mat->alphaMode == Material::AlphaMode::Blend)) return; // skip wrong pass
		drawWithMaterial(*mat);
		mesh.mesh->draw();
	}
	else {
		for (int i = 0; i < static_cast<int>(submeshes.size()); i++) {
			if (testSubMeshes && frustum.test(mesh.mesh->getSubmeshBounds(i)) == Frustum::Intersection::Outside) {
				continue;
			}

			Material* mat = getMaterial(materials, submeshes[i].materialIndex);
			if (!mat) mat = getMaterial(materials, 0);

			if (!mat || !mat->shader) continue;
			if (transparentOnly != (mat->alphaMode == Material::AlphaMode::Blend)) continue; // skip wrong pass
			
			drawWithMaterial(*mat);
			mesh.mesh->drawSubMesh(i);
		}
	}
}

void Renderer::drawEntityDepth(const glm::mat4& model, const MeshData& mesh, const glm::mat4& lightSpaceMatrix) const {

	Frustum lightFrustum(lightSpaceMatrix * model);
	const Frustum::Intersection visibility = lightFrustum.test(mesh.mesh->getBounds());

	if (visibility == Frustum::Intersection::Outside) {
		return;
	}

	// we render the entity depth without testing submeshes
	depthShader->setMat4("uModel", model);
	mesh.mesh->draw();
}