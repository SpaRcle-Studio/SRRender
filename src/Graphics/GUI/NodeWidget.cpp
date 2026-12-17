//
// Created by Monika on 14.01.2023.
//

#include <Graphics/GUI/NodeWidget.h>
#include <Graphics/Types/Texture.h>

#include <ImmediateGUI/GUI/ImmediateGUI.h>

#include <Utils/Common/StringUtils.h>

#include <Codegen/NodeWidget.generated.hpp>

namespace SR_GRAPH_GUI_NS {
    NodeWidget::NodeWidget()
        : Super()
        , m_nodeGraphEditor(SR_IMMEDIATE_GUI_NS::NodeEditorInstance::Create())
    { }

    NodeWidget::NodeWidget(SR_UTILS_NS::String name, SR_MATH_NS::IVector2 size)
        : Super(std::move(name), size)
        , m_nodeGraphEditor(SR_IMMEDIATE_GUI_NS::NodeEditorInstance::Create())
    { }

    NodeWidget::~NodeWidget() {
        Clear();
    }

    void NodeWidget::Init() {
        Super::Init();
    }

    void NodeWidget::UpdateTouch() {

    }

    void NodeWidget::Zoom() {
        if (m_nodeGraphEditor) {
            m_nodeGraphEditor->Zoom();
        }
    }

    void NodeWidget::Clear() {

    }

    void NodeWidget::Draw() {
        DrawTopPanel();

        SR_IMMEDIATE_GUI_NS::Separator();

        const float_t dpiScale = SR_IMMEDIATE_GUI_NS::GetDpiScale();
        const float_t leftPaneWidth = m_leftPaneWidth * dpiScale;

        auto&& availableSize = SR_IMMEDIATE_GUI_NS::GetContentRegionAvail();

        if (SR_IMMEDIATE_GUI_NS::BeginChild("InspectPanel", SR_MATH_NS::FVector2(leftPaneWidth, availableSize.y))) {
            DrawInspectPanel();
        }
        SR_IMMEDIATE_GUI_NS::EndChild();

        SR_IMMEDIATE_GUI_NS::SameLine();

        if (SR_IMMEDIATE_GUI_NS::BeginChild("NodeEditor", SR_MATH_NS::FVector2(availableSize.x - leftPaneWidth - 10 * dpiScale, availableSize.y))) {
            DrawNodeEditor();
        }
        SR_IMMEDIATE_GUI_NS::EndChild();
    }

    void NodeWidget::OnClose() {
        Clear();

        Super::OnClose();
    }

    void NodeWidget::DrawTopPanel() {
        SR_IMMEDIATE_GUI_NS::PushStyleVar(SR_IMMEDIATE_GUI_NS::StyleVar::ChildRounding, 0);
        SR_IMMEDIATE_GUI_NS::PushStyleVar(SR_IMMEDIATE_GUI_NS::StyleVar::WindowRounding, 0);
        SR_IMMEDIATE_GUI_NS::PushStyleVar(SR_IMMEDIATE_GUI_NS::StyleVar::FrameRounding, 0);

        if (SR_IMMEDIATE_GUI_NS::Button("Open")) {
            TopPanelOpen();
        }

        SR_IMMEDIATE_GUI_NS::SameLine();

        if (SR_IMMEDIATE_GUI_NS::Button("Save")) {
            TopPanelSave();
        }

        SR_IMMEDIATE_GUI_NS::SameLine();

        if (SR_IMMEDIATE_GUI_NS::Button("Save at")) {
            TopPanelSaveAt();
        }

        SR_IMMEDIATE_GUI_NS::SameLine();

        SR_IMMEDIATE_GUI_NS::Text(" | ");

        SR_IMMEDIATE_GUI_NS::SameLine();

        if (SR_IMMEDIATE_GUI_NS::Button("Zoom")) {
            Zoom();
        }

        SR_IMMEDIATE_GUI_NS::SameLine();

        SR_IMMEDIATE_GUI_NS::Text(" | ");

        SR_IMMEDIATE_GUI_NS::SameLine();

        if (SR_IMMEDIATE_GUI_NS::Button("Execute")) {
            Execute();
        }

        SR_IMMEDIATE_GUI_NS::SameLine();

        SR_IMMEDIATE_GUI_NS::Text(" | ");

        SR_IMMEDIATE_GUI_NS::SameLine();

        if (SR_IMMEDIATE_GUI_NS::Button("Close")) {
            TopPanelClose();
        }

        SR_IMMEDIATE_GUI_NS::SameLine();

        SR_IMMEDIATE_GUI_NS::Text(" | %s", m_currentFile.empty() ? " [Non saved]" : m_currentFile.CStr());

        SR_IMMEDIATE_GUI_NS::SameLine();
        SR_IMMEDIATE_GUI_NS::PopStyleVar(3);
    }

    void NodeWidget::DrawPopupMenu() {

    }

    void NodeWidget::TopPanelSaveAt() {

    }

    void NodeWidget::TopPanelOpen() {

    }

    void NodeWidget::TopPanelSave() {

    }

    void NodeWidget::Execute() {

    }

    void NodeWidget::TopPanelClose() {
        Close();
    }

    void NodeWidget::DrawInspectPanel() {

    }

    void NodeWidget::DrawNodeEditor() {

    }

    void NodeWidget::BuildNodeMenu(SR_UTILS_NS::Map<SR_UTILS_NS::String, SR_UTILS_NS::Vector<SR_UTILS_NS::StringAtom>>& categories, SR_UTILS_NS::StringAtom baseClass) {
        SR_TRACY_ZONE;
        categories.clear();

        if (m_availableNodeTypes.empty()) {
            m_availableNodeTypes = SR_UTILS_NS::Factory::Instance().GetInheritances(baseClass);

            /// Фильтруем абстрактные и скрытые классы
            std::erase_if(m_availableNodeTypes, [](auto&& name) {
                auto&& pMeta = SR_UTILS_NS::Factory::Instance().GetType(name);
                if (!pMeta) {
                    return true;
                }
                return pMeta->IsAbstract() || pMeta->IsHidden();
            });
        }

        for (auto&& nodeTypeName : m_availableNodeTypes) {
            auto&& pMeta = SR_UTILS_NS::Factory::Instance().GetType(nodeTypeName);
            if (!pMeta) {
                continue;
            }

            auto&& category = pMeta->GetCategory();
            SR_UTILS_NS::String categoryPath = "Nodes";
            if (!category.empty()) {
                categoryPath.clear();
                for (size_t i = 0; i < category.size(); ++i) {
                    if (i > 0) {
                        categoryPath += "/";
                    }
                    categoryPath += category[i];
                }
            }

            categories[categoryPath].emplace_back(nodeTypeName);
        }
    }

    void NodeWidget::DrawNodeMenuRecursive(const SR_UTILS_NS::Map<SR_UTILS_NS::String, SR_UTILS_NS::Vector<SR_UTILS_NS::StringAtom>>& categories, SR_UTILS_NS::StringView prefix, SR_MATH_NS::FVector2 popupPos) {
        /// Группируем ноды по следующему уровню категорий
        SR_UTILS_NS::Map<SR_UTILS_NS::String, SR_UTILS_NS::Vector<SR_UTILS_NS::StringAtom>> subCategories;
        SR_UTILS_NS::Vector<SR_UTILS_NS::StringAtom> directNodes;

        for (auto&& [categoryPath, nodeTypes] : categories) {
            if (categoryPath == prefix) {
                /// Ноды напрямую в этой категории
                directNodes.insert(directNodes.end(), nodeTypes.begin(), nodeTypes.end());
            }
            else if (prefix.empty() || (categoryPath.size() >= prefix.size() + 1 && categoryPath.substr(0, prefix.size() + 1) == prefix + "/")) {
                /// Определяем следующий уровень
                SR_UTILS_NS::String remaining = prefix.empty() ? categoryPath : categoryPath.substr(prefix.size() + 1);
                auto&& nextSlash = remaining.find('/');

                if (nextSlash == SR_UTILS_NS::String::npos) {
                    /// Это конечный уровень для этой категории
                    directNodes.insert(directNodes.end(), nodeTypes.begin(), nodeTypes.end());
                }
                else {
                    /// Есть подкатегория
                    SR_UTILS_NS::String nextLevel = prefix.empty() ? remaining.substr(0, nextSlash) : prefix + "/" + remaining.substr(0, nextSlash);
                    subCategories[nextLevel].insert(subCategories[nextLevel].end(), nodeTypes.begin(), nodeTypes.end());
                }
            }
        }

        // Рисуем прямые элементы
        for (auto&& nodeTypeName : directNodes) {
            auto&& pMeta = SR_UTILS_NS::Factory::Instance().GetType(nodeTypeName);
            if (!pMeta) {
                continue;
            }

            auto&& displayName = pMeta->GetDisplayName();
            SR_UTILS_NS::StringAtom menuName = displayName.empty() ? nodeTypeName : displayName;

            if (!m_createNodeSearch.empty() && !SR_UTILS_NS::StringUtils::CheckSearchMatch(m_createNodeSearch, menuName.ToStringView())) {
                continue;
            }

            if (SR_IMMEDIATE_GUI_NS::MenuItem(menuName.c_str())) {
                OnNodeTypeSelected(nodeTypeName, popupPos);
            }
        }

        // Рисуем подменю
        for (auto&& [nextLevel, nodeTypes] : subCategories) {
            // Извлекаем имя следующего уровня
            SR_UTILS_NS::String levelName = nextLevel;
            if (!prefix.empty()) {
                levelName = nextLevel.substr(prefix.size() + 1);
            }
            auto&& nextSlash = levelName.find('/');
            if (nextSlash != SR_UTILS_NS::String::npos) {
                levelName = levelName.substr(0, nextSlash);
            }

            if (SR_IMMEDIATE_GUI_NS::BeginMenu(levelName.c_str())) {
                DrawNodeMenuRecursive(categories, nextLevel, popupPos);
                SR_IMMEDIATE_GUI_NS::EndMenu();
            }
        }
    }
}
