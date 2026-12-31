#include "lines.h"

#include <chrono>

#include "who_speaks.h"
#include "blenderborn/core/text.h"

namespace bb {
    namespace {
        using Item = RE::CONDITION_ITEM_DATA;
        using Function = RE::FUNCTION_DATA::FunctionID;

        // What a condition says about this person, if it is one about who they are.
        SpeakerTest testOf(const RE::TESConditionItem& conditionItem, RE::Actor* who, RE::TESNPC* base) {
            const auto& cONDITIONITEMDATA = conditionItem.data;
            SpeakerTest speakerTest;
            speakerTest.orNext = cONDITIONITEMDATA.flags.isOR;

            if (cONDITIONITEMDATA.flags.global || cONDITIONITEMDATA.flags.swapTarget
                || cONDITIONITEMDATA.flags.usesAliases || cONDITIONITEMDATA.flags.usePackData
                || cONDITIONITEMDATA.object.get() != RE::CONDITIONITEMOBJECT::kSelf) {
                return speakerTest;
            }

            auto* form = static_cast<RE::TESForm*>(cONDITIONITEMDATA.functionData.params[0]);
            const auto functionID = cONDITIONITEMDATA.functionData.function.get();

            float value = 0;
            if (functionID == Function::kGetIsID) {
                if (!form) {
                    return speakerTest;
                }

                value = form == base || form == base->baseTemplateForm;
                if (!value && base->GetFormID() >> 24 == 0xFF) {
                    return speakerTest;   // made up from templates by the game, so it proves nothing
                }
            } else if (functionID == Function::kGetIsVoiceType) {
                auto* race = who->GetRace();
                auto* voice =
                    base->voiceType ? base->voiceType : race ? race->defaultVoiceTypes[base->IsFemale() ? 1 : 0]
                    : nullptr;
                if (!form || !voice) {
                    return speakerTest;
                }

                auto* list = form->As<RE::BGSListForm>();
                value = list ? list->HasForm(voice) : form == voice;
            } else if (functionID == Function::kGetIsRace) {
                if (!form) {
                    return speakerTest;
                }
                value = form == who->GetRace();
            } else {
                return speakerTest;
            }

            const float than = cONDITIONITEMDATA.comparisonValue.f;
            bool holds = false;

            switch (cONDITIONITEMDATA.flags.opCode) {
                case Item::OpCode::kEqualTo:
                    holds = value == than;
                    break;
                case Item::OpCode::kNotEqualTo:
                    holds = value != than;
                    break;
                case Item::OpCode::kGreaterThan:
                    holds = value > than;
                    break;
                case Item::OpCode::kGreaterThanOrEqualTo:
                    holds = value >= than;
                    break;
                case Item::OpCode::kLessThan:
                    holds = value < than;
                    break;
                case Item::OpCode::kLessThanOrEqualTo:
                    holds = value <= than;
                    break;
                default:
                    return speakerTest;
            }

            speakerTest.is = holds ? Know::Yes : Know::No;
            speakerTest.byName = functionID == Function::kGetIsID && (!holds || value != 0);   // "is not Ulfric" does not make it anyone's own line
            return speakerTest;
        }

        void collect(
            const RE::TESCondition& condition,
            RE::Actor* who,
            RE::TESNPC* base,
            std::vector<SpeakerTest>& out
        ) {
            for (auto* conditionItem = condition.head; conditionItem; conditionItem = conditionItem->next) {
                out.push_back(testOf(*conditionItem, who, base));
            }
            if (!out.empty()) {
                out.back().orNext = false;
            }
        }

        // The game names a recording as XWM or WAV, and mostly has a FUZ. Returns the one that exists, below Data.
        std::string recording(const char* named) {
            std::string path = gamePath(named ? named : "");

            if (const auto at = path.find("sound\\voice\\"); at != path.npos) {
                path.erase(0, at);
            } else {
                return "";
            }

            const auto dot = path.rfind('.');
            if (dot == path.npos || dot < path.rfind('\\')) {
                return "";
            }

            path.resize(dot);
            for (const char* e : {".fuz", ".xwm", ".wav"}) {
                if (RE::BSResourceNiBinaryStream in(path + e); in.good()) {
                    return path + e;
                }
            }

            return "";
        }
    }   // namespace

    void LineFinder::start(const std::string& ref) {
        ref_ = ref;
        topics_.clear();
        topic_ = info_ = 0;
        asked_ = voiced_ = 0;
        finished_ = false;

        if (auto* data = RE::TESDataHandler::GetSingleton()) {
            for (auto* topic : data->GetFormArray<RE::TESTopic>()) {
                if (topic && topic->numTopicInfos && topic->topicInfos) {
                    topics_.push_back(topic);
                }
            }
        }

        if (topics_.empty()) {
            const auto& [map, lock] = RE::TESForm::GetAllForms();
            const RE::BSReadLockGuard readLockGuard(lock);

            if (map) {
                for (auto& [id, form] : *map) {
                    if (auto* topic =
                            form ? form->As<RE::TESTopic>() : nullptr;
                        topic && topic->numTopicInfos && topic->topicInfos) {
                        topics_.push_back(topic);
                    }
                }
            }
        }
    }

    void LineFinder::look(RE::TESTopicInfo* info, RE::Actor* who, std::vector<SpokenLine>& out) {
        auto* base = who->GetActorBase();
        if (!info || !base || !info->parentTopic || info->IsDeleted()) {
            return;
        }

        auto* quest = info->parentTopic->ownerQuest;
        std::vector<SpeakerTest> own, shared;
        collect(info->objConditions, who, base, own);

        if (quest) {
            collect(quest->objConditions, who, base, shared);
        }

        const Speaks alone = speaks(own), together = speaks(shared);
        if (!alone.possible || !together.possible) {
            return;
        }

        ++asked_;

        // The game itself puts the words and the file name together, which it does each time someone speaks. The few
        // bytes per answer stay with it: they are not ours to free.
        RE::DialogueItem said = info->GetDialogueData(who);
        for (auto* dialogueResponse : said.responses) {
            if (!dialogueResponse || dialogueResponse->text.empty()) {
                continue;
            }

            std::string file = recording(dialogueResponse->voice.c_str());
            if (file.empty()) {
                continue;
            }

            ++voiced_;
            const char* name = quest ? quest->GetName() : nullptr;
            if (quest && (!name || !*name)) {
                name = quest->GetFormEditorID();
            }

            out.push_back(
                {dialogueResponse->text.c_str(), std::move(file), name ? name : "",
                 alone.theirs || together.theirs}
            );
        }
    }

    bool LineFinder::step(
        const std::string& ref,
        bool restart,
        RE::Actor* who,
        std::vector<SpokenLine>& out,
        float& done
    ) {
        if (ref != ref_ || restart) {
            start(ref);
        }

        done = 1;
        if (finished_ || !who) {
            return true;
        }

        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(5);
        while (topic_ < topics_.size()) {
            auto* topic = topics_[topic_];
            if (info_ >= topic->numTopicInfos) {
                ++topic_;
                info_ = 0;
                continue;
            }

            look(topic->topicInfos[info_++], who, out);
            if (std::chrono::steady_clock::now() > until) {
                done = float(topic_) / float(topics_.size());
                return false;
            }
        }

        finished_ = true;
        SKSE::log::info(
            "Lines of {}: {} topics, {} answers could be theirs, {} have a recording.",
            ref,
            topics_.size(),
            asked_,
            voiced_
        );

        return true;
    }
}   // namespace bb
