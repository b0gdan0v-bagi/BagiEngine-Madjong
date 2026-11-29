#include "MahjongPracticeComponent.h"

#include <BECore/GameManager/CoreManager.h>
#include <BECore/Scene/SceneNode.h>
#include <BECore/UI/UICanvasComponent.h>
#include <BECore/UI/UIVars.h>
#include <Events/InputEvents.h>
#include <Generated/MahjongPracticeComponent.gen.hpp>
#include <Mahjong/Components/CardPublish.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/Table/Words.h>

namespace BECore::Mahjong {

    namespace {

        /// The names this file asks for: nodes and elements of the scene files, UI variables, theme tokens, config names.
        struct Ids {
            static constexpr auto PracticePanel = "PracticePanel"_intern;
            static constexpr auto practicePrompt = "practicePrompt"_intern;
            static constexpr auto practiceScore = "practiceScore"_intern;
            static constexpr auto practiceSourceWord = "practiceSourceWord"_intern;
            static constexpr auto PracticeNext = "PracticeNext"_intern;
            static constexpr auto PracticeSource = "PracticeSource"_intern;
            static constexpr auto PracticeClose = "PracticeClose"_intern;
        };

        constexpr StringView kNextAction = "MahjongPracticeNext";
        constexpr StringView kSourceAction = "MahjongPracticeSource";
        constexpr StringView kCloseAction = "MahjongPracticeClose";

    }  // namespace

    void MahjongPracticeComponent::OnAttached() {
        SubscribeInScene<InputEvents::ActionEvent, &MahjongPracticeComponent::OnAction>(this);
    }

    void MahjongPracticeComponent::OnDraw() {
        BE_PROFILE_SCOPE("MahjongPractice::OnDraw");
        const MahjongGame* game = MahjongGame::GetActive();
        if (game != nullptr && !game->IsPracticeOpen()) {
            game = nullptr;
        }
        Key key;
        if (game != nullptr) {
            const uint64_t version = game->GetPractice().Version();
            key = {game, version, CoreManager::GetUIStrings().GetVersion(), _noPositionsAt == version};
        }
        if (key == _published) {
            return;
        }
        _published = key;
        Publish(game, key.noPositions);
    }

    void MahjongPracticeComponent::OnAction(const InputEvents::ActionEvent& event) {
        MahjongGame* game = MahjongGame::GetActive();
        if (game == nullptr || !game->IsPracticeOpen() || game->IsTablePaused()) {
            return;
        }
        const StringView action = event.action.ToStringView();
        if (action == kNextAction) {
            game->NextPractice();  // refused before the answer
        } else if (action == kSourceAction) {
            if (game->PracticeHasLogs() && !game->SetPracticeFromLogs(!game->PracticeFromLogs())) {
                _noPositionsAt = game->GetPractice().Version();
            }
        } else if (action == kCloseAction) {
            game->ClosePractice();
        }
    }

    void MahjongPracticeComponent::Publish(const MahjongGame* game, bool noPositions) {
        const auto canvas = GetNode().GetComponent<UICanvasComponent>();
        if (!canvas) {
            return;
        }
        const UIStrings& strings = CoreManager::GetUIStrings();
        PracticePage page;
        String sourceWord;
        if (game != nullptr) {
            page = FormatPractice(strings, game->GetPractice());
            if (noPositions) {
                page.prompt = Tr(strings, "practice.noPositions");
            }
            sourceWord = Tr(strings, game->PracticeFromLogs() ? "practice.newDeals" : "practice.myMatches");
        }
        UIVars& vars = CoreManager::GetUIVars();
        vars.Set(Ids::practicePrompt, StringView(page.prompt));
        vars.Set(Ids::practiceScore, StringView(page.score));
        vars.Set(Ids::practiceSourceWord, StringView(sourceWord));
        canvas->SetElementVisible(Ids::PracticePanel, game != nullptr);
        PublishHintCard(*canvas, kPracticeCardNames, page.card.has_value() ? *page.card : HintCard{}, page.card.has_value());
        Scene& scene = GetScene();
        UICanvasComponent::SetElementVisibleByName(scene, Ids::PracticeNext, game != nullptr && game->GetPractice().Answered());
        UICanvasComponent::SetElementVisibleByName(scene, Ids::PracticeSource, game != nullptr && game->PracticeHasLogs());
        UICanvasComponent::SetElementVisibleByName(scene, Ids::PracticeClose, game != nullptr);
    }

}  // namespace BECore::Mahjong
