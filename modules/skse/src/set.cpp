#include "set.h"

#include <filesystem>

#include "blenderborn/io/nif.h"
#include "blenderborn/io/project.h"
#include "blenderborn/stage/replay.h"
#include "convert.h"

namespace bb {
    namespace {
        RE::NiNode* cellRoot() {
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* cell = player ? player->GetParentCell() : nullptr;
            auto* loaded = cell ? cell->GetRuntimeData().loadedData : nullptr;
            return loaded ? loaded->cell3D.get() : nullptr;
        }

        // A model comes with bodies for the physics. Ours are never put into the physics world, and for loose things such
        // as weapons and clutter the body decides where the model is: it would be pulled to wherever the body thinks it is.
        void dropPhysics(RE::NiAVObject* object) {
            object->collisionObject.reset();
            if (auto* node = object->AsNode()) {
                for (auto& child : node->GetChildren()) {
                    if (child) {
                        dropPhysics(child.get());
                    }
                }
            }
        }

        // What there is to see in a model.
        struct Seen {
            int meshes = 0, particles = 0, hidden = 0;
        };
        void lookAt(RE::NiAVObject* object, bool hidden, Seen& seen) {
            if (std::string_view(object->name.c_str() ? object->name.c_str() : "").starts_with("EditorMarker")) {
                object->SetAppCulled(true);   // for the people who build levels
            }

            hidden = hidden || object->GetAppCulled();
            if (object->AsParticlesGeom()) {
                ++(hidden ? seen.hidden : seen.particles);
            } else if (object->AsGeometry()) {
                ++(hidden ? seen.hidden : seen.meshes);
            }

            if (auto* node = object->AsNode()) {
                for (auto& child : node->GetChildren()) {
                    if (child) {
                        lookAt(child.get(), hidden, seen);
                    }
                }
            }
        }

        RE::NiPointer<RE::NiAVObject> load(const std::string& path) {
            RE::NiPointer<RE::NiNode> model;
            RE::BSModelDB::DBTraits::ArgsType argumentsType;

            if (RE::BSModelDB::Demand(
                path.c_str(),
                model,
                argumentsType
                ) != RE::BSResource::ErrorCode::kNone || !model) {
                SKSE::log::warn("Could not load model {}", path);
                return nullptr;
            }

            return RE::NiPointer<RE::NiAVObject>(static_cast<RE::NiAVObject*>(model->Clone()));   // the original is shared with the rest of the game
        }

        // Writes a shape as a mesh file once, and returns its path below Data/meshes.
        std::string meshFile(const Shape& shape) {
            std::string name = "Blenderborn\\gen\\" + nifName(shape) + ".nif", error;
            std::string disk = "Data/meshes/Blenderborn/gen/" + nifName(shape) + ".nif";

            std::error_code problem;
            if (!std::filesystem::exists(toPath("Data/textures/Blenderborn/white.dds"), problem)) {
                writeFile("Data/textures/Blenderborn/white.dds", solidDds(255, 255, 255, 255), error);
                writeFile("Data/textures/Blenderborn/flat_n.dds", solidDds(128, 128, 255, 40), error);
            }

            if (!std::filesystem::exists(toPath(disk), problem)) {
                std::string nif;
                if (!writeNif(shape, nif, error) || !writeFile(disk, nif, error)) {
                    return SKSE::log::warn("{}", error), "";
                }
            }

            return name;
        }

        RE::ShadowSceneNode* scene() {
            return RE::BSShaderManager::State::GetSingleton().shadowSceneNode[0];
        }

        // The game fades a model in by its distance, with settings that only its own references get. One added by a mod
        // starts at zero, which is fully transparent, and nothing ever raises it.
        void makeOpaque(RE::NiAVObject* object) {
            if (auto* fade = object->AsFadeNode()) {
                auto& fading = fade->GetRuntimeData();
                fading.currentFade = 1;
                fading.unk153 = std::uint8_t((fading.unk153 & 0xF0) | 0x7);   // the fade state equipment gets when it is attached
            }

            if (auto* node = object->AsNode()) {
                for (auto& child : node->GetChildren()) {
                    if (child) {
                        makeOpaque(child.get());
                    }
                }
            }
        }

        // A clone's materials can still look to the original for how faded they are.
        void ownFade(RE::NiAVObject* object, RE::BSFadeNode* fade) {
            if (auto* own = object->AsFadeNode()) {
                fade = own;
            }

            if (auto* geometry = object->AsGeometry()) {
                if (auto* elementType = geometry->GetGeometryRuntimeData().shaderProperty.get()) {
                    elementType->fadeNode = fade;
                }
            }

            if (auto* node = object->AsNode()) {
                for (auto& child : node->GetChildren()) {
                    if (child) {
                        ownFade(child.get(), fade);
                    }
                }
            }
        }
    }   // namespace

    void Set::remove(Item& item) {
        if (item.light) {
            scene()->RemoveLight(item.light);
        } else if (item.node) {
            scene()->RemoveLightAssociations(item.node.get());
        }

        if (item.node && item.node->parent) {
            item.node->parent->DetachChild(item.node.get());
        }

        item = {};
    }

    void Set::build(Item& item, const Shape& shape) {
        auto* root = cellRoot();
        if (!root) {
            return;
        }

        if (shape.kind == ShapeKind::Light) {
            auto* light = RE::NiPointLight::Create();
            if (!light) {
                return;
            }

            item.node.reset(light);
            root->AttachChild(light, false);
            RE::ShadowSceneNode::LIGHT_CREATE_PARAMS wanted{};
            wanted.dynamic = wanted.affectLand = wanted.affectWater =
                wanted.neverFades = true;
            wanted.fov = 1.5707964f;
            wanted.falloff = 1;
            wanted.nearDistance = 5;
            wanted.depthBias = 1;
            light->GetLightRuntimeData().radius = {300, 300, 300};
            light->SetLightAttenuation(300);
            item.light.reset(scene()->AddLight(light, wanted));
            SKSE::log::info("Added light {}.", shape.name);

            return;
        }

        std::string file = shape.kind == ShapeKind::Model ? shape.model : meshFile(shape);
        if (!file.empty()) {
            item.node = load(file);
        }

        if (!item.node) {
            problem = "The game could not load " + (file.empty() ? "a mesh for " + shape.name : file) + ".";
            return;
        }

        item.node->local = {};
        item.node->local.scale = 1;
        dropPhysics(item.node.get());
        ownFade(item.node.get(), nullptr);
        makeOpaque(item.node.get());
        root->AttachChild(item.node.get(), false);
        item.fresh = true;

        if (shape.kind != ShapeKind::Rope) {
            Seen seen;   // a rope has many pieces, and is known to be fine
            lookAt(item.node.get(), false, seen);
            SKSE::log::info(
                "Added {} from {}: {} meshes, {} particle systems, {} hidden parts.",
                shape.name,
                file,
                seen.meshes,
                seen.particles,
                seen.hidden
            );

            if (!seen.meshes) {
                problem = shape.name + (seen.particles ? " is made of particles only. Press Space to see it."
                                        : " has nothing to show. The game uses it for something else.");
            }
        }
    }

    void Set::beforeDraw() {
        for (auto& i : items_) {
            if (i.second.node && !i.second.light) {
                makeOpaque(i.second.node.get());
            }
        }
    }

    void Set::show(const std::vector<StageState::Prop>& props, const Transform& stage, float seconds) {
        for (auto& i : items_) {
            i.second.wanted = false;
        }

        auto* root = cellRoot();
        for (auto& prop : props) {
            const Shape& shape = *prop.shape;
            if (shape.kind == ShapeKind::Model && isPlaceholder(shape.model)) {
                continue;   // replays from before 0.8.1 have those
            }

            std::string made = shape.kind == ShapeKind::Light ? "light" : shape.kind == ShapeKind::Model ? shape.model
                : nifName(shape);
            Item& item = items_[prop.part < 0 ? shape.name : shape.name + "#" + std::to_string(prop.part)];

            // Walking into another cell leaves props behind in the old one, so they are rebuilt.
            bool lost = root && (item.node ? item.node->parent != root : false);
            if (root && (item.made != made || lost)) {
                remove(item);
                item.made = made;
                build(item, shape);
            }

            item.wanted = true;
            Transform at = stage * prop.at;

            if (item.light) {
                auto* pointLight = static_cast<RE::NiPointLight*>(item.node.get());
                auto& lamp = pointLight->GetLightRuntimeData();
                const float reach = std::max(prop.at.scale.x, 1.f);
                lamp.diffuse = {prop.look.color.x, prop.look.color.y, prop.look.color.z};
                lamp.fade = prop.look.brightness;

                if (std::fabs(lamp.radius.x - reach) > .01f) {
                    lamp.radius = {reach, reach, reach};
                    pointLight->SetLightAttenuation(reach);
                }

                pointLight->local.translate =
                    root ? toNi(fromNi(root->world).inverse().apply(at.translation)) : toNi(at.translation);
                RE::NiUpdateData update;
                pointLight->Update(update);
            } else if (item.node && root) {
                // Stretching is part of the mesh. Only a change from that size is left for the node.
                at.scale = shape.kind == ShapeKind::Model ? Vec3{1, 1, 1} *prop.at.scale.x : Vec3{1, 1,
                                                                                                  1} *(prop.at.scale.x
                                                                                                       / shape.base.
                                                                                                       scale.x);

                toNi(fromNi(root->world).inverse() * at, item.node->local);
                RE::NiUpdateData update;
                update.time = seconds + 10;   // models that fade themselves in would stay at their first moment, unseen
                item.node->Update(update);

                // The renderer keeps lists of lit surfaces and particles. It wants them in place first.
                if (std::exchange(item.fresh, false)) {
                    scene()->RemoveLightAssociations(item.node.get());
                    scene()->AttachObject(item.node.get());

                    if (shape.kind != ShapeKind::Rope) {
                        const auto& bound = item.node->worldBound;
                        SKSE::log::info(
                            "{} is {:.0f} units across, at {:.0f} {:.0f} {:.0f}. The stage is at {:.0f} {:.0f} {:.0f}.",
                            shape.name,
                            bound.radius * 2,
                            bound.center.x,
                            bound.center.y,
                            bound.center.z,
                            stage.translation.x,
                            stage.translation.y,
                            stage.translation.z
                        );
                    }
                }
            }
        }

        for (auto it = items_.begin(); it != items_.end();) {
            if (it->second.wanted) {
                ++it;
            } else {
                remove(it->second);
                it = items_.erase(it);
            }
        }
    }

    void Set::clear() {
        for (auto& i : items_) {
            remove(i.second);
        }
        items_.clear();
    }
}   // namespace bb
