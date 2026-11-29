#include "MahjongPracticeComponent.h"

#include <BECore/GameManager/CoreManager.h>
#include <BECore/Scene/SceneNode.h>
#include <BECore/UI/UICanvasComponent.h>
#include <BECore/UI/UIVars.h>
#include <Generated/MahjongPracticeComponent.gen.hpp>
#include <Mahjong/Components/CardPublish.h>
#include <Mahjong/MahjongGame.h>

namespace BECore::Mahjong {

    namespace {

        /// The names this file asks for: nodes and elements of the scene files, UI variables, theme tokens, config names.
        struct Ids {
            static constexpr auto PracticePanel = "PracticePanel"_intern;
            static constexpr auto practicePrompt = "practicePrompt"_intern;
            static constexpr auto practiceScore = "practiceScore"_intern;
        };

    }  // namespace

    void MahjongPracticeComponent::OnDraw() {
        BE_PROFILE_SCOPE("MahjongPractice::OnDraw");
        const MahjongGame* game = MahjongGame::GetActive();
        if (game != nullptr && !game->IsPracticeOpen()) {
            game = nullptr;
        }
        Key key;
        if (game != nullptr) {
            key = {game, game->GetPractice().Version(), CoreManager::GetUIStrings().GetVersion()};
        }
        if (key == _published) {
            return;
        }
        _published = key;
        Publish(game);
    }

    void MahjongPracticeComponent::Publish(const MahjongGame* game) {
        const auto canvas = GetNode().GetComponent<UICanvasComponent>();
        if (!canvas) {
            return;
        }
        const PracticePage page = game != nullptr ? FormatPractice(CoreManager::GetUIStrings(), game->GetPractice()) : PracticePage{};
        UIVars& vars = CoreManager::GetUIVars();
        vars.Set(Ids::practicePrompt, StringView(page.prompt));
        vars.Set(Ids::practiceScore, StringView(page.score));
        canvas->SetElementVisible(Ids::PracticePanel, game != nullptr);
        PublishHintCard(*canvas, kPracticeCardNames, page.card.has_value() ? *page.card : HintCard{}, page.card.has_value());
    }

}  // namespace BECore::Mahjong
