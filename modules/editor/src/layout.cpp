// The areas of the screen: splitting, closing and resizing them, and the workspaces they start from.
#include "blenderborn/editor/editor.h"

#include <filesystem>
#include <utility>

#include "blenderborn/io/project.h"
#include "each_key.h"
#include "manual.h"
#include "ui.h"

namespace bb {
    using namespace ui;

    static const struct {
        const char* name;
        Icon icon;
    } kEditors[] = {
        {"3D Viewport", Icon::View}, {"Timeline", Icon::Timeline}, {"Dope Sheet", Icon::Dope},
        {"Graph Editor", Icon::Graph}, {"Outliner", Icon::Tree}, {"Properties", Icon::Props},
        {"Animation Library", Icon::Library}, {"Add-on", Icon::Spark}};

    static std::unique_ptr<Area> leaf(EditorType type) {
        auto a = std::make_unique<Area>();
        a->type = type;
        return a;
    }

    static std::unique_ptr<Area> viewArea(const char* label, float yaw, float pitch, bool ortho, bool view = false) {
        auto area = leaf(EditorType::View3D);
        area->view.label = label;
        area->view.camera.yaw = yaw;
        area->view.camera.pitch = pitch;
        area->view.camera.ortho = ortho;

        area->view.renderCamera = view;
        area->view.camera.target = {0, 0, ortho&& pitch < 45 ? 74.f : 66.f};
        area->view.camera.distance = 270;

        return area;
    }

    static std::unique_ptr<Area> split(bool side, float r, std::unique_ptr<Area> a, std::unique_ptr<Area> b) {
        auto parent = std::make_unique<Area>();
        parent->leaf = false;
        parent->sideBySide = side;
        parent->ratio = r;
        parent->a = std::move(a);
        parent->b = std::move(b);

        return parent;
    }

    // "columns 0.75 (rows 0.7 Camera Timeline) Properties", see blenderborn_addon.h. What cannot be read becomes a viewport.
    std::unique_ptr<Area> Editor::parseLayout(const std::string& text) const {
        std::vector<std::string> words;
        std::string word;

        for (char character : text + " ") {
            if (character == '(' || character == ')' || std::isspace((unsigned char)character)) {
                if (!word.empty()) {
                    words.push_back(std::exchange(word, {}));
                }
                if (character == '(' || character == ')') {
                    words.emplace_back(1, character);
                }
            } else {
                word += character;
            }
        }

        size_t at = 0;
        std::function<std::unique_ptr<Area>(int)> read = [&](int depth) -> std::unique_ptr<Area> {
            const std::string typeName = (at < words.size()) ? words[at++] : "View";
            if (depth < 12 && typeName == "(") {
                auto area = read(depth + 1);
                if (at < words.size() && words[at] == ")") {
                    ++at;
                }
                return area;
            }

            if (depth < 12
                && (typeName == "columns" || typeName == "rows")) {
                const float ratio = (at < words.size()) ? std::strtof(words[at++].c_str(), nullptr) : .5f;

                auto area = read(depth + 1), side = read(depth + 1);
                return split(
                    typeName == "columns",
                    std::clamp(ratio, .05f, .95f),
                    std::move(area),
                    std::move(side)
                );
            }

            if (typeName == "Camera") {
                auto area = viewArea("Camera", 0, 0, false, true);
                area->view.bones = area->view.gizmo =
                    area->view.overlays =
                        false;
                return area;
            }

            static const std::pair<const char*,
                                   EditorType> names[] = {{"Timeline",
                EditorType::Timeline},
                {"DopeSheet", EditorType::DopeSheet},
                {"Graph", EditorType::Graph},
                {"Outliner", EditorType::Outliner},
                {"Properties", EditorType::Properties},
                {"Library", EditorType::Library}};

            for (auto& [name, type] : names) {
                if (typeName == name) {
                    return leaf(type);
                }
            }

            if (addons && addons->view(typeName)) {
                auto area = leaf(EditorType::Addon);
                area->custom = typeName;
                return area;
            }

            return viewArea("User Perspective", 118, 8, false);
        };

        return read(0);
    }

    void Editor::editorTypes(Area& area) {
        for (int i = 0; i < int(EditorType::Addon); ++i) {
            if (ImGui::MenuItem(kEditors[i].name, nullptr, int(area.type) == i)) {
                area.type = EditorType(i);
            }
        }

        bool first = true;
        for (auto& addon : addons->all) {
            for (auto& view : addon->editors) {
                if (std::exchange(first, false)) {
                    ImGui::Separator();
                }

                if (ImGui::MenuItem(
                    (view.label + "##" + view.id).c_str(),
                    nullptr,
                    area.type == EditorType::Addon && area.custom == view.id
                    )) {
                    area.type = EditorType::Addon;
                    area.custom = view.id;
                }
            }
        }
    }

    void Editor::openWorkspace(const std::string& name) {
        if (modal.kind != Modal::None) {
            cancelModal();
        }

        workspace = name;
        grab = {};
        maximized = hovered = lastView = nullptr;

        auto view = [] {
            auto area = viewArea("Camera", 0, 0, false, true);
            area->view.bones = area->view.gizmo = area->view.overlays = false;
            return area;
        };

        auto side = [](float r, EditorType top) { return split(false, r, leaf(top), leaf(EditorType::Properties)); };
        if (name == "Animation") {
            root = split(
                true,
                .8f,
                split(
                    false,
                    .5f,
                    split(
                        true,
                        .5f,
                        viewArea("User Perspective", 122, 9, false),
                        view()
                    ),
                    split(true, .5f, leaf(EditorType::DopeSheet), leaf(EditorType::Graph))
                ),
                side(.4f, EditorType::Outliner)
            );
        } else if (name == "Film") {
            root = split(
                true,
                .78f,
                split(
                    false,
                    .74f,
                    split(
                        true,
                        .74f,
                        view(),
                        split(
                            false,
                            .5f,
                            viewArea(
                                "User Perspective",
                                118,
                                14,
                                false
                            ),
                            viewArea("Top", 180, 90, true)
                        )
                    ),
                    leaf(EditorType::Timeline)
                ),
                side(.5f, EditorType::Library)
            );
        } else if (name == "Posing") {
            root = split(
                true,
                .8f,
                split(
                    false,
                    .76f,
                    split(
                        true,
                        .62f,
                        viewArea("User Perspective", 130, 8, false),
                        split(
                            false,
                            .34f,
                            viewArea("Front", 180, 0, true),
                            split(
                                false,
                                .5f,
                                viewArea(
                                    "Right",
                                    90,
                                    0,
                                    true
                                ),
                                viewArea("Top", 180, 90, true)
                            )
                        )
                    ),
                    leaf(EditorType::Timeline)
                ),
                side(.42f, EditorType::Outliner)
            );
        } else if (const auto* tab = addons ? addons->tab(name) : nullptr) {
            root = parseLayout(tab->layout);
        } else {
            root = split(
                true,
                .8f,
                split(false, .76f, viewArea("User Perspective", 118, 8, false), leaf(EditorType::Timeline)),
                side(.42f, EditorType::Outliner)
            );
        }

        // New viewports look at the active actor.
        if (document.activeCast >= 0) {
            Pose pose = document.skeleton.toWorld(document.evaluatePose(current));
            std::function<void(Area&)> aim = [&](Area& area) {
                if (!area.leaf) {
                    aim(*area.a);
                    return aim(*area.b);
                }

                Vec3 z = area.view.camera.target;
                area.view.camera.target = pose[0].translation + Vec3{0, 0, z.z};
            };

            aim(*root);
        }
    }

    void Editor::splitArea(Area& area, bool sideBySide) {
        auto x = std::make_unique<Area>(), y = std::make_unique<Area>();
        for (auto* inside : {x.get(), y.get()}) {
            inside->type = area.type;
            inside->custom = area.custom;
            inside->view = area.view;
            inside->keys = area.keys;
            inside->view.id = 0;
        }

        area.leaf = false;
        area.sideBySide = sideBySide;
        area.ratio = .5f;
        area.a = std::move(x);
        area.b = std::move(y);
        hovered = lastView = maximized = nullptr;
    }

    static bool closeArea(std::unique_ptr<Area>& node, Area* area) {
        if (node->leaf) {
            return false;
        }

        for (auto* side : {&node->a, &node->b}) {
            if (side->get() == area) {
                auto keep = std::move(side == &node->a ? node->b : node->a);
                node = std::move(keep);
                return true;
            }
        }

        return closeArea(node->a, area) || closeArea(node->b, area);
    }

    void Editor::areaMenu(Area& area) {
        Area* inside = &area;
        if (ImGui::BeginMenu("Editor type")) {
            editorTypes(area);
            ImGui::EndMenu();
        }

        ImGui::Separator();
        if (ImGui::MenuItem("Split left and right")) {
            deferred.push_back([ =, this] { splitArea(*inside, true); });
        }
        if (ImGui::MenuItem("Split top and bottom")) {
            deferred.push_back([ =, this] { splitArea(*inside, false); });
        }

        if (ImGui::MenuItem(
            maximized ? "Restore layout" : "Maximize",
            Keymap::name(keymap.find("maximize")->key).c_str()
            )) {
            deferred.push_back([ =, this] { maximized = maximized ? nullptr : inside; });
        }

        if (ImGui::MenuItem("Close", nullptr, false, !root->leaf)) {
            deferred.push_back([ =, this] { closeArea(root, inside); hovered = lastView = maximized = nullptr; });
        }
    }

    void Editor::layout(
        Area& area,
        ImVec2 origin,
        ImVec2 size
    ) {
        area.position = origin;
        area.size = size;
        if (area.leaf) {
            return drawArea(area);
        }

        float gap = scaled(4), length = area.sideBySide ? size.x : size.y, first = std::round(
            std::clamp(
                length * area.ratio,
                std::min(
                    scaled(60),
                    length / 2
                ),
                std::max(length - scaled(60), length / 2)
            )
        );

        ImVec2 splitterOrigin = area.sideBySide ? ImVec2(origin.x + first, origin.y) : ImVec2(
            origin.x,
            origin.y + first
            ),
               splitterSize = area.sideBySide ? ImVec2(
            gap,
            size.y
               )
            : ImVec2(size.x, gap);

        ImGui::SetCursorScreenPos(splitterOrigin);
        ImGui::PushID(&area);
        if (splitterSize.x > 0 && splitterSize.y > 0) {
            ImGui::InvisibleButton("split", splitterSize);
        }

        if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
            ImGui::SetMouseCursor(area.sideBySide ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
            ImGui::GetWindowDrawList()->AddRectFilled(splitterOrigin, splitterOrigin + splitterSize, kBlue);
        }

        if (ImGui::IsItemActive()) {
            area.ratio = std::clamp(
                area.ratio + (area.sideBySide ? ImGui::GetIO().MouseDelta.x : ImGui::GetIO().MouseDelta.y)
                / length,
                .05f,
                .95f
            );
        }

        ImGui::PopID();
        ImVec2 firstSize = area.sideBySide ? ImVec2(first, size.y) : ImVec2(size.x, first);
        ImVec2 secondOrigin = area.sideBySide ? ImVec2(origin.x + first + gap, origin.y) : ImVec2(
            origin.x,
            origin.y + first + gap
            ),
               secondSize = area.sideBySide ? ImVec2(size.x - first - gap, size.y) : ImVec2(
            size.x,
            size.y - first - gap
               );

        layout(*area.a, origin, firstSize);
        layout(*area.b, secondOrigin, secondSize);
    }

    void Editor::drawArea(Area& area) {
        if (area.size.x < 8 || area.size.y < 8) {
            return;
        }

        char id[40];
        std::snprintf(id, sizeof id, "##area%p", static_cast<void*>(&area));
        ImGui::SetCursorScreenPos(area.position);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, scaled(6));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, kPanel);

        ImGui::BeginChild(
            id,
            area.size,
            ImGuiChildFlags_None,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse
        );

        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) {
            hovered = &area;
            if (area.type == EditorType::View3D) {
                lastView = &area;
            }
        }

        // Header
        float headerHeight = ImGui::GetFrameHeight() + scaled(7);
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        drawList->AddRectFilled(
            area.position,
            {area.position.x + area.size.x, area.position.y + headerHeight},
            kHeader,
            scaled(6),
            ImDrawFlags_RoundCornersTop
        );

        ImGui::PushClipRect(
            area.position,
            {area.position.x + area.size.x - scaled(26), area.position.y + headerHeight},
            true
        );

        ImGui::SetCursorScreenPos({area.position.x + scaled(6), area.position.y + scaled(3.5f)});
        if (iconButton("type", kEditors[int(area.type)].icon, kEditors[int(area.type)].name)) {
            ImGui::OpenPopup("typemenu");
        }

        // Drag this button onto another area to swap the two.
        if (ImGui::BeginDragDropSource()) {
            Area* self = &area;
            ImGui::SetDragDropPayload("BB_AREA", &self, sizeof self);
            ImGui::Text("Swap %s with...", kEditors[int(area.type)].name);
            ImGui::EndDragDropSource();
        }

        if (ImGui::BeginPopup("typemenu")) {
            editorTypes(area);
            ImGui::EndPopup();
        }

        ImGui::SameLine();
        if (area.type == EditorType::View3D) {
            viewHeader(area);
        } else if (area.type <= EditorType::Graph) {
            keysHeader(area);
        } else {
            const auto* view = area.type == EditorType::Addon ? addons->view(area.custom) : nullptr;
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(view ? view->label.c_str() : kEditors[int(area.type)].name);
        }

        ImGui::PopClipRect();
        ImGui::SetCursorScreenPos({area.position.x + area.size.x - scaled(24), area.position.y + scaled(3.5f)});
        if (ImGui::InvisibleButton("areamenu", {scaled(20), ImGui::GetFrameHeight()})) {
            ImGui::OpenPopup("areapopup");
        }

        for (int i = -1; i < 2; ++i) {
            drawList->AddCircleFilled(
                {area.position.x + area.size.x - scaled(14),
                 area.position.y + headerHeight / 2 + float(i) * scaled(4.5f)},
                scaled(1.5f),
                ImGui::IsItemHovered() ? IM_COL32_WHITE : kDim
            );
        }

        tip("Split, maximize or close this area");
        if (ImGui::BeginPopup("areapopup")) {
            areaMenu(area);
            ImGui::EndPopup();
        }

        // Body
        ImVec2 bodyOrigin{area.position.x, area.position.y + headerHeight},
        bodySize{area.size.x, area.size.y - headerHeight};

        ImGui::SetCursorScreenPos(bodyOrigin);
        if (area.type == EditorType::View3D) {
            drawView3D(area, bodyOrigin, bodySize);
        } else if (area.type == EditorType::Graph) {
            drawGraph(area, bodyOrigin, bodySize);
        } else if (area.type == EditorType::Timeline || area.type == EditorType::DopeSheet) {
            drawKeysEditor(area, bodyOrigin, bodySize);
        } else {
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(scaled(9), scaled(6)));
            ImGui::BeginChild("panel", bodySize, ImGuiChildFlags_AlwaysUseWindowPadding);
            ImGui::PopStyleVar();

            if (area.type == EditorType::Outliner) {
                drawOutliner();
            } else if (area.type == EditorType::Properties) {
                drawProperties();
            } else if (area.type == EditorType::Addon) {
                if (!addons->drawEditor(area.custom)) {
                    ImGui::TextWrapped(
                        "The add-on that draws this editor is switched off. Choose another editor with the button at the top left."
                    );
                }
            } else {
                drawLibrary();
            }

            ImGui::EndChild();
        }

        ImGui::EndChild();
        if (ImGui::BeginDragDropTarget()) {
            if (auto* guiPayload = ImGui::AcceptDragDropPayload("BB_AREA")) {
                Area* from = *static_cast<Area* const*>(guiPayload->Data), * to = &area;
                deferred.push_back(
                    [from, to] {
                        std::swap(from->type, to->type);
                        std::swap(from->custom, to->custom);
                        std::swap(
                            from->view,
                            to->view
                        );

                        std::swap(from->keys, to->keys);
                    }
                );
            }

            ImGui::EndDragDropTarget();
        }
    }
}   // namespace bb
