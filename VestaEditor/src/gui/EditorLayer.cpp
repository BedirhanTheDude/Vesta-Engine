#include "EditorLayer.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <imguizmo/src/ImGuizmo.h>

#include <core/Input.h>

#include <controller/SceneController.h>
#include <controller/ScriptingController.h>
#include <controller/EntityController.h>
#include <controller/AssetController.h>
#include <controller/ComponentController.h>
#include <controller/TransformController.h>
#include <controller/EditorSelectionController.h>
#include <controller/WindowController.h>
#include <controller/ProjectController.h>

#include <platform/FileDialog.h>

#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <type_traits>
#include <filesystem>
#include <cstdint>
#include <vector>
#include <map>

// for string fields in inspector
static int stringResizeCallback(ImGuiInputTextCallbackData* data) {
    if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        auto* str = static_cast<std::string*>(data->UserData);
        str->resize(data->BufTextLen);
        data->Buf = str->data();
    }
    return 0;
}

static void buildDefaultDockLayout(ImGuiID dockspaceID, const ImVec2& size) {
    ImGui::DockBuilderRemoveNode(dockspaceID);
    ImGui::DockBuilderAddNode(dockspaceID, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspaceID, size);

    ImGuiID center = dockspaceID;
    ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.18f, nullptr, &center);
    ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.27f, nullptr, &center);
    ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.30f, nullptr, &center);
    ImGuiID topRight = ImGui::DockBuilderSplitNode(right, ImGuiDir_Up, 0.13f, nullptr, &right);

    ImGui::DockBuilderDockWindow("Hierarchy", left);
    ImGui::DockBuilderDockWindow("Stats", topRight);
    ImGui::DockBuilderDockWindow("Inspector", right);
    ImGui::DockBuilderDockWindow("Scene", center);
    ImGui::DockBuilderDockWindow("Game", center);
    ImGui::DockBuilderDockWindow("File Manager", bottom);
    ImGui::DockBuilderDockWindow("Console", bottom);

    ImGui::DockBuilderFinish(dockspaceID);
}

template <typename T>
constexpr ImGuiDataType getImGuiDataType() {
    if constexpr (std::is_same_v<T, int>)    return ImGuiDataType_S32;
    if constexpr (std::is_same_v<T, float>)  return ImGuiDataType_Float;
    if constexpr (std::is_same_v<T, double>) return ImGuiDataType_Double;
}

static void drawPropertySlider(const char* label, const RangeVariant& range, void* valuePtr, bool* changed) {
    std::visit([&](const auto& r) {
        using R = std::decay_t<decltype(r)>;
        if constexpr (!std::is_same_v<R, std::monostate>) {
            constexpr ImGuiDataType dataType = getImGuiDataType<decltype(r.min)>();
            *changed = ImGui::SliderScalar(label, dataType, valuePtr, &r.min, &r.max);
        }
    }, range);
}

// collapsing header with a right-aligned "X" remove button
static bool componentHeader(const char* label, bool* removeFlag, bool* copyFlag, ImGuiTreeNodeFlags extraFlags = 0) {
    bool open = ImGui::CollapsingHeader(label, ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowOverlap | extraFlags);
    
    if (ImGui::BeginPopupContextItem()) {
        if (ImGui::MenuItem("Copy Component") && copyFlag) *copyFlag = true;
        ImGui::EndPopup();
    }
    
    if (removeFlag) {
        ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - 20.0f);
    
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.8f, 0.2f, 0.2f, 0.6f));
    
        std::string removeBtnId = std::string("X##rm") + label;
        if (ImGui::SmallButton(removeBtnId.c_str())) *removeFlag = true;
        ImGui::PopStyleColor(2);
    }
    
    return open;
}

// editable property: writes straight through prop.ptr, then fires the optional callback
static bool propertyField(const Property& prop) {
    bool changed = false;
    const std::string& propName = prop.name;

    ImGui::PushID(prop.ptr);
    switch (prop.type) {
    case PropertyType::Float:
        if (prop.hasRange()) {
            drawPropertySlider(propName.c_str(), prop.range, prop.ptr, &changed);
        }
        else {
            changed = ImGui::DragFloat(propName.c_str(), static_cast<float*>(prop.ptr), 0.1f);
        }
        break;
    case PropertyType::Double: {
        if (prop.hasRange()) {
            drawPropertySlider(propName.c_str(), prop.range, prop.ptr, &changed);
        }
        else {
            float temp = static_cast<float>(*static_cast<double*>(prop.ptr));
            if (ImGui::DragFloat(propName.c_str(), &temp, 0.1f)) {
                *static_cast<double*>(prop.ptr) = static_cast<double>(temp);
                changed = true;
            }
        }
        break;
    }
    case PropertyType::Int:
        if (prop.hasRange()) {
            drawPropertySlider(propName.c_str(), prop.range, prop.ptr, &changed);
        }
        else {
            changed = ImGui::DragInt(propName.c_str(), static_cast<int*>(prop.ptr));
        }
        break;
    case PropertyType::Bool:
        changed = ImGui::Checkbox(propName.c_str(), static_cast<bool*>(prop.ptr));
        break;
    case PropertyType::Color3:
        changed = ImGui::ColorEdit3(propName.c_str(), &static_cast<glm::vec3*>(prop.ptr)->x);
        break;
    case PropertyType::Color4:
        changed = ImGui::ColorEdit4(propName.c_str(), &static_cast<glm::vec4*>(prop.ptr)->x);
        break;
    case PropertyType::Vec2:
        changed = ImGui::DragFloat2(propName.c_str(), &static_cast<glm::vec2*>(prop.ptr)->x, 0.1f);
        break;
    case PropertyType::Vec3:
        changed = ImGui::DragFloat3(propName.c_str(), &static_cast<glm::vec3*>(prop.ptr)->x, 0.1f);
        break;
    case PropertyType::Vec4:
        changed = ImGui::DragFloat4(propName.c_str(), &static_cast<glm::vec4*>(prop.ptr)->x, 0.1f);
        break;
    case PropertyType::Mat3: {
        auto* m = static_cast<glm::mat3*>(prop.ptr);
        ImGui::Text("%s", propName.c_str());
        std::string id = "##" + propName;
        changed |= ImGui::DragFloat3((id + "0").c_str(), &(*m)[0][0], 0.1f);
        changed |= ImGui::DragFloat3((id + "1").c_str(), &(*m)[1][0], 0.1f);
        changed |= ImGui::DragFloat3((id + "2").c_str(), &(*m)[2][0], 0.1f);
        break;
    }
    case PropertyType::Mat4: {
        auto* m = static_cast<glm::mat4*>(prop.ptr);
        ImGui::Text("%s", propName.c_str());
        std::string id = "##" + propName;
        changed |= ImGui::DragFloat4((id + "0").c_str(), &(*m)[0][0], 0.1f);
        changed |= ImGui::DragFloat4((id + "1").c_str(), &(*m)[1][0], 0.1f);
        changed |= ImGui::DragFloat4((id + "2").c_str(), &(*m)[2][0], 0.1f);
        changed |= ImGui::DragFloat4((id + "3").c_str(), &(*m)[3][0], 0.1f);
        break;
    }
    case PropertyType::Enum: {
        if (!prop.enumValues.empty()) {
            int current = *static_cast<int*>(prop.ptr);
            if (ImGui::Combo(propName.c_str(), &current,
                prop.enumValues.data(), static_cast<int>(prop.enumValues.size()))) {
                *static_cast<int*>(prop.ptr) = current;
                changed = true;
            }
        }
        break;
    }
    case PropertyType::String: {
        auto* str = static_cast<std::string*>(prop.ptr);
        changed = ImGui::InputText(propName.c_str(), str->data(), str->capacity() + 1,
            ImGuiInputTextFlags_CallbackResize, stringResizeCallback, str);
        break;
    }
    default:
        break;
    }

    if (changed && prop.callback) prop.callback();
    ImGui::PopID();
    return changed;
}

static bool callbackField(const CallbackProperty& prop) {
    if (!prop.callback) return false; // no sink, nothing to apply
    bool changed = false;
    const std::string& propName = prop.name;

    ImGui::PushID(prop.ptr);
    switch (prop.type) {
    case CallbackPropertyType::Float: {
        float temp = *static_cast<const float*>(prop.ptr);
        if (ImGui::DragFloat(propName.c_str(), &temp, 0.1f)) { prop.callback(&temp); changed = true; }
        break;
    }
    case CallbackPropertyType::Int: {
        int temp = *static_cast<const int*>(prop.ptr);
        if (ImGui::DragInt(propName.c_str(), &temp)) { prop.callback(&temp); changed = true; }
        break;
    }
    case CallbackPropertyType::Bool: {
        bool temp = *static_cast<const bool*>(prop.ptr);
        if (ImGui::Checkbox(propName.c_str(), &temp)) { prop.callback(&temp); changed = true; }
        break;
    }
    case CallbackPropertyType::Color: {
        glm::vec3 temp = *static_cast<const glm::vec3*>(prop.ptr);
        if (ImGui::ColorEdit3(propName.c_str(), &temp.x)) { prop.callback(&temp); changed = true; }
        break;
    }
    case CallbackPropertyType::Vec2: {
        glm::vec2 temp = *static_cast<const glm::vec2*>(prop.ptr);
        if (ImGui::DragFloat2(propName.c_str(), &temp.x, 0.1f)) { prop.callback(&temp); changed = true; }
        break;
    }
    case CallbackPropertyType::Vec3: {
        glm::vec3 temp = *static_cast<const glm::vec3*>(prop.ptr);
        if (ImGui::DragFloat3(propName.c_str(), &temp.x, 0.1f)) { prop.callback(&temp); changed = true; }
        break;
    }
    case CallbackPropertyType::Vec4: {
        glm::vec4 temp = *static_cast<const glm::vec4*>(prop.ptr);
        if (ImGui::DragFloat4(propName.c_str(), &temp.x, 0.1f)) { prop.callback(&temp); changed = true; }
        break;
    }
    case CallbackPropertyType::Enum: {
        if (!prop.enumValues.empty()) {
            int temp = *static_cast<const int*>(prop.ptr);
            if (ImGui::Combo(propName.c_str(), &temp,
                prop.enumValues.data(), static_cast<int>(prop.enumValues.size()))) {
                prop.callback(&temp); changed = true;
            }
        }
        break;
    }
    default:
        break;
    }

    ImGui::PopID();
    return changed;
}

// drag-drop resource slot
static void payloadField(unsigned int entityID, unsigned int groupIdx, unsigned int payloadIdx, const Payload& payload) {
    std::string valueName = AssetController::getResourceName(payload);
    if (valueName.empty()) valueName = "None";

    ImGui::Text("%s: %s", payload.filename.c_str(), valueName.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled(" (drop file here)");

    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pl =
            ImGui::AcceptDragDropPayload(FileManagerPanel::payload)) {
            std::string path(static_cast<const char*>(pl->Data), pl->DataSize - 1);
            std::string assetName;
            if (AssetController::getAssetName(std::filesystem::u8path(path), assetName)) {
                switch (payload.type) {
                case PayloadType::Mesh:
                    AssetController::setModel(entityID, assetName);
                    break;
                case PayloadType::Texture:
                    AssetController::setTexture(entityID, payloadIdx, assetName, payload.ptr);
                    break;
                }
            }
        }
        ImGui::EndDragDropTarget();
    }
}

void EditorLayer::Init(std::function<void()> onExit) {
    this->onExit = onExit;
}

void EditorLayer::initFileManager(const std::filesystem::path& projectRoot) {
    m_FileManager.init(projectRoot);
}

void EditorLayer::OnUIRender() {
    ShowDockspace();
    ShowMenuBar();

    if (m_ShowStats)
        ShowStatsPanel();

    if (m_ShowHierarchy)
        ShowHierarchyPanel();

    if (m_ShowInspector)
        ShowInspectorPanel();

    if (m_ShowConsole)
        ShowConsolePanel();

    if (m_ShowScene)
        ShowScenePanel();

    if (m_ShowGame)
        ShowGamePanel();

    if (m_ShowFileManager)
        m_FileManager.show(&m_ShowFileManager);
}

void EditorLayer::ShowDockspace() {
    ImGuiWindowFlags windowFlags = ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoDocking;

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::SetNextWindowViewport(viewport->ID);

    windowFlags |= ImGuiWindowFlags_NoTitleBar;
    windowFlags |= ImGuiWindowFlags_NoCollapse;
    windowFlags |= ImGuiWindowFlags_NoResize;
    windowFlags |= ImGuiWindowFlags_NoMove;
    windowFlags |= ImGuiWindowFlags_NoBringToFrontOnFocus;
    windowFlags |= ImGuiWindowFlags_NoNavFocus;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

    ImGui::Begin("MainDockSpace", nullptr, windowFlags);
    ImGui::PopStyleVar(2);

    ImGuiID dockspaceID = ImGui::GetID("MyDockSpace");

    if (ImGui::DockBuilderGetNode(dockspaceID) == nullptr)
        buildDefaultDockLayout(dockspaceID, viewport->WorkSize);

    ImGui::DockSpace(dockspaceID, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_PassthruCentralNode);

    ImGui::End();
}

void EditorLayer::ShowMenuBar() {
    static bool createNewScene = false;
    static bool createNewProject = false;

    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("New Project"))
                createNewProject = true;

            if (ImGui::MenuItem("Open Project")) {
                std::filesystem::path outFolder;
                FileDialog::pickFolder(WindowController::getApplicationWindow(), outFolder); // blocking

                if (ProjectController::open(outFolder)) {
                    initFileManager(ProjectController::getProjectRoot());
                    std::string projectName;
                    ProjectController::tryGetProjectName(projectName);
                    WindowController::addWindowSuffix(projectName);
                }
            }

            if (ImGui::MenuItem("New Scene"))
                createNewScene = true;

            if (ImGui::MenuItem("Reload Scene")) {
                SceneController::loadScene();
            }
            if (ImGui::MenuItem("Save Scene")) {
                SceneController::saveScene();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Exit")) {
                if (onExit) onExit();
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Window")) {
            ImGui::MenuItem("Stats", nullptr, &m_ShowStats);
            ImGui::MenuItem("Hierarchy", nullptr, &m_ShowHierarchy);
            ImGui::MenuItem("Inspector", nullptr, &m_ShowInspector);
            ImGui::MenuItem("Console", nullptr, &m_ShowConsole);
            ImGui::MenuItem("Scene", nullptr, &m_ShowScene);
            ImGui::MenuItem("Game", nullptr, &m_ShowGame);
            ImGui::MenuItem("File Manager", nullptr, &m_ShowFileManager);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Assets")) {
            if (ImGui::MenuItem("Compile Scripts")) {
                ScriptingController::compileScripts();
            }

            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (SceneController::sceneExists()) {
            if (SceneController::sceneIsPlaying()) {
                if (ImGui::MenuItem("Stop", "F5")) {
                    SceneController::stopScene();
                }
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.8f, 0.2f, 0.2f, 1.0f));
                ImGui::Text("PLAYING");
                ImGui::PopStyleColor();
            }
            else {
                if (ImGui::MenuItem("Play", "F5")) {
                    SceneController::playScene();
                }
            }
        }

        ImGui::EndMainMenuBar();
    }

    static bool focusName = false;

    if (createNewScene) {
        ImGui::OpenPopup("##new_scene");
        createNewScene = false;
        focusName = true;
    }

    if (ImGui::BeginPopupModal("##new_scene", nullptr,
        ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {

        static char sceneName[128] = "";
        ImGui::Text("Scene name");
        ImGui::Separator();
        ImGui::SetNextItemWidth(260.0f);
        if (focusName) {
            ImGui::SetKeyboardFocusHere();
            focusName = false;
        }
        bool confirm = ImGui::InputText("##name", sceneName, sizeof(sceneName),
            ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::Spacing();

        if (ImGui::Button("Create", ImVec2(126, 0)) || confirm) {
            if (strlen(sceneName) > 0 &&
                SceneController::newScene(sceneName, m_FileManager.getCurrentDirectory())) {
                sceneName[0] = '\0';
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(126, 0))) {
            sceneName[0] = '\0';
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (createNewProject) {
        ImGui::OpenPopup("##new_project");
        createNewProject = false;
        focusName = true;
    }

    if (ImGui::BeginPopupModal("##new_project", nullptr,
        ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {

        static bool folderSelected = false;
        static std::filesystem::path outFolder;
        if (!folderSelected) {
            outFolder.clear();
            FileDialog::pickFolder(WindowController::getApplicationWindow(), outFolder);
            folderSelected = std::filesystem::is_directory(outFolder);
        }

        static char projectName[128] = "";
        ImGui::Text("Project name");
        ImGui::Separator();
        ImGui::SetNextItemWidth(260.0f);
        if (focusName) {
            ImGui::SetKeyboardFocusHere();
            focusName = false;
        }
        bool confirm = ImGui::InputText("##name", projectName, sizeof(projectName),
            ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::Spacing();

        if (ImGui::Button("Create", ImVec2(126, 0)) || confirm) {
            if (strlen(projectName) > 0) {
                std::filesystem::path projectPath = outFolder / std::string(projectName);
                projectPath = std::filesystem::weakly_canonical(projectPath);

                bool created = std::filesystem::create_directory(projectPath);

                bool projectCreated = ProjectController::create(projectPath, projectName);
                if (projectCreated) {
                    initFileManager(ProjectController::getProjectRoot());
                    WindowController::addWindowSuffix(projectName);
                    projectName[0] = '\0';
                    folderSelected = false;
                    ImGui::CloseCurrentPopup();
                }
            }
        }

        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(126, 0))) {
            projectName[0] = '\0';
            folderSelected = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void EditorLayer::ShowStatsPanel() {
    ImGui::Begin("Stats", &m_ShowStats);

    const ImGuiIO& io = ImGui::GetIO();
    ImGui::Text("FPS: %.1f", io.Framerate);

    if (io.Framerate > 0.0f)
        ImGui::Text("Frame Time: %.3f ms", 1000.0f / io.Framerate);
    else
        ImGui::Text("Frame Time: N/A");

    ImGui::End();
}

void EditorLayer::ShowHierarchyPanel() {
    m_Hierarchy.show(&m_ShowHierarchy);
}

void EditorLayer::ShowInspectorPanel() {
    ImGui::Begin("Inspector", &m_ShowInspector);

    inspectorFocused = ImGui::IsWindowFocused();

    Entity selectedEntity = EntityController::getSelectedEntity();

    if (!selectedEntity.isValid()) {
        ImGui::Text("No entity selected.");
        ImGui::End();
        return;
    }

    unsigned int entityID = selectedEntity.getID();

    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Right) &&
        !ImGui::IsAnyItemHovered()) {
        ImGui::OpenPopup("##InsBackgroundCtx");
    }

    if (ImGui::BeginPopup("##InsBackgroundCtx")) {
        if (ImGui::MenuItem(
            "Paste Component",
            nullptr,
            false,
            ComponentController::canPasteComponent())) {
            ComponentController::pasteComponent(entityID);
        }

        ImGui::EndPopup();
    }

    std::string entityName = EntityController::getEntityName(entityID);

    ImGui::Text("Selected Entity: %s", entityName.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("(drop script here)");
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pl =
            ImGui::AcceptDragDropPayload(FileManagerPanel::scriptPayload)) {
            std::string path(static_cast<const char*>(pl->Data), pl->DataSize - 1);
            std::string scriptName = std::filesystem::u8path(path).stem().string();
            ComponentController::createAndBindComponent(scriptName, entityID);
        }
        ImGui::EndDragDropTarget();
    }
    ImGui::Separator();

    bool copyTransform = false;
    // Transform is special-cased: every entity has one, it is not one of the addable/removable components.
    if (componentHeader("Transform", nullptr, &copyTransform)) {
        glm::vec3 position = TransformController::getPosition(entityID);
        glm::vec3 rotation = TransformController::getRotation(entityID);
        glm::vec3 scale = TransformController::getScale(entityID);

        if (ImGui::DragFloat3("Position", &position.x, 0.1f))
            TransformController::setPosition(entityID, position);

        if (ImGui::DragFloat3("Rotation", &rotation.x, 0.1f))
            TransformController::setRotation(entityID, rotation);

        if (ImGui::DragFloat3("Scale", &scale.x, 0.1f, 0.1f, 100.0f))
            TransformController::setScale(entityID, scale);
    }

    if (copyTransform)
        ComponentController::copyTransform(entityID); // silly transform doesn't know its UID

    // a snapshot: the list is not touched while the component widgets below are drawn
    const std::vector<unsigned int> componentUIDs = ComponentController::getEntityComponentUIDs(entityID);

    unsigned int componentToRemove = 0;
    unsigned int componentToCopy = 0;

    for (unsigned int UID : componentUIDs) {
        ImGui::PushID(static_cast<int>(UID));

        std::string compName = ComponentController::componentUIDToString(UID);
        bool removeComp = false;
        bool copyComp = false;

        if (componentHeader(compName.c_str(), &removeComp, &copyComp, ImGuiTreeNodeFlags_DefaultOpen)) {
            for (const PropertyGroup& group :
                ComponentController::getComponentPropertyGroups(entityID, UID)) {
                if (!group.name.empty()) ImGui::TextUnformatted(group.name.c_str());
                for (const auto& [pidx, prop] : group.properties)
                    propertyField(prop);
            }

            for (const CallbackPropertyGroup& group :
                ComponentController::getComponentCallbackPropertyGroups(entityID, UID)) {
                if (!group.name.empty()) ImGui::TextUnformatted(group.name.c_str());
                for (const auto& [pidx, prop] : group.properties)
                    callbackField(prop);
            }   

            const auto& groups = ComponentController::getComponentPayloadGroups(entityID, UID);
            for (unsigned int groupIdx = 0; groupIdx < groups.size(); groupIdx++) {
                const auto& group = groups.at(groupIdx);
                if (!group.name.empty()) ImGui::TextUnformatted(group.name.c_str());
                for (const auto& [pidx, payload] : group.payloads)
                    payloadField(entityID, groupIdx, pidx, payload);
            }
        }

        if (removeComp) { componentToRemove = UID; }
        if (copyComp) { componentToCopy = UID; }
        ImGui::PopID();
    }

    // defer component removal
    if (componentToRemove)
        ComponentController::removeComponent(entityID, componentToRemove);

    if (componentToCopy)
        ComponentController::copyComponent(entityID, componentToCopy);

    ImGui::Separator();
    if (ImGui::Button("Add Component"))
        ImGui::OpenPopup("AddComponentPopup");

    if (ImGui::BeginPopup("AddComponentPopup")) {
        for (const std::string& name : ComponentController::getAvailableComponentNames()) {
            if (ComponentController::entityHasComponent(entityID, name)) continue;
            if (ImGui::MenuItem(name.c_str()))
                ComponentController::createAndBindComponent(name, entityID);
        }

        ImGui::Separator();

        const std::vector<std::string>& scriptNames = ComponentController::getAvailableScriptNames();
        if (scriptNames.empty()) {
            ImGui::TextDisabled("No scripts found");
            ImGui::TextDisabled("(add scripts via File Manager > Scripts tab)");
        }
        else if (ImGui::BeginMenu("Script")) {
            for (const std::string& scriptName : scriptNames) {
                if (ImGui::MenuItem(scriptName.c_str()))
                    ComponentController::createAndBindComponent(scriptName, entityID);
            }
            ImGui::EndMenu();
        }

        ImGui::EndPopup();
    }

    ImGui::End();
}

// this is currently useless
void EditorLayer::ShowConsolePanel() {
    ImGui::Begin("Console", &m_ShowConsole);

    ImGui::TextWrapped("[Info] Engine initialized successfully.");
    ImGui::TextWrapped("[Info] ImGui editor loaded.");

    if (SceneController::sceneExists())
        ImGui::TextWrapped("[Debug] Scene connected.");
    else
        ImGui::TextWrapped("[Debug] No scene connected.");

    ImGui::End();
}

void EditorLayer::ShowScenePanel() {
    static ImGuizmo::OPERATION op = ImGuizmo::TRANSLATE;
    static bool gizmoLocal = true;

    m_SceneVisible = ImGui::Begin("Scene", &m_ShowScene);

    if (!m_SceneVisible) {
        ImGui::End();
        return;
    }

    if (ImGui::Button("Translate")) op = ImGuizmo::TRANSLATE;
    ImGui::SameLine();
    if (ImGui::Button("Rotate")) op = ImGuizmo::ROTATE;
    ImGui::SameLine();
    if (ImGui::Button("Scale")) op = ImGuizmo::SCALE;
    ImGui::SameLine();
    if (ImGui::Button(gizmoLocal ? "Local" : "World")) gizmoLocal = !gizmoLocal;

    if (ImGui::IsWindowFocused() && !Input::isMouseDown(MouseButton::Right)) {
        if (ImGui::IsKeyPressed(ImGuiKey_W)) op = ImGuizmo::TRANSLATE;
        if (ImGui::IsKeyPressed(ImGuiKey_E)) op = ImGuizmo::ROTATE;
        if (ImGui::IsKeyPressed(ImGuiKey_R)) op = ImGuizmo::SCALE;
    }

    ImVec2 imagePos = ImGui::GetCursorScreenPos();
    ImVec2 imageSize = ImGui::GetContentRegionAvail();
    m_SceneViewSize = imageSize;

    if (sceneViewTexture && imageSize.x > 0 && imageSize.y > 0) {
        ImGui::Image((ImTextureID)(intptr_t)sceneViewTexture, imageSize,
            ImVec2(0, 1), ImVec2(1, 0));

        float aspect = imageSize.x / imageSize.y;
        glm::mat4 view = editorCamera.getViewMatrix();
        glm::mat4 proj = editorCamera.getProjectionMatrix(aspect);

        // click-to-select: the controller renders the picking pass and updates the selection
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGuizmo::IsOver()) {
            ImVec2 mouse = ImGui::GetMousePos();
            EditorSelectionController::selectEntityFromViewport(
                mouse.x - imagePos.x, mouse.y - imagePos.y,
                imageSize.x, imageSize.y, view, proj);
        }

        Entity selectedEntity = EntityController::getSelectedEntity();
        if (selectedEntity.isValid()) {
            unsigned int entityID = selectedEntity.getID();
            glm::mat4 model = TransformController::getWorldMatrix(entityID);

            ImGuizmo::SetOrthographic(false);
            ImGuizmo::SetDrawlist();
            ImGuizmo::SetRect(imagePos.x, imagePos.y, imageSize.x, imageSize.y);

            if (ImGuizmo::Manipulate(
                glm::value_ptr(view), glm::value_ptr(proj),
                op, gizmoLocal ? ImGuizmo::LOCAL : ImGuizmo::WORLD,
                glm::value_ptr(model))) {

                // gizmo produces a world matrix; convert to parent-local before decomposing
                glm::mat4 parentWorld = TransformController::getParentWorldMatrix(entityID);
                glm::mat4 localMatrix = glm::inverse(parentWorld) * model;

                glm::vec3 pos, rot, scl;
                ImGuizmo::DecomposeMatrixToComponents(
                    glm::value_ptr(localMatrix),
                    glm::value_ptr(pos), glm::value_ptr(rot), glm::value_ptr(scl));

                TransformController::setPosition(entityID, pos);
                TransformController::setRotation(entityID, rot);
                TransformController::setScale(entityID, scl);
            }
        }
    }

    ImGui::End();
}

void EditorLayer::ShowGamePanel() {
    m_GameVisible = ImGui::Begin("Game", &m_ShowGame);

    if (!m_GameVisible) {
        ImGui::End();
        return;
    }

    m_GameViewSize = ImGui::GetContentRegionAvail();
    if (gameViewTexture && m_GameViewSize.x > 0 && m_GameViewSize.y > 0) {
        ImGui::Image((ImTextureID)(intptr_t)gameViewTexture, m_GameViewSize,
            ImVec2(0, 1), ImVec2(1, 0));
    }
    ImGui::End();
}

void EditorLayer::OnEntityRemoved(Entity* entity) {
    EntityController::clearSelectedEntityID();
}
