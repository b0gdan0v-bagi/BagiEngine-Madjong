#include "MahjongStatsComponent.h"

#include <BECore/GameManager/CoreManager.h>
#include <BECore/Scene/SceneNode.h>
#include <BECore/UI/UICanvasComponent.h>
#include <BECore/UI/UIImageComponent.h>
#include <BECore/UI/UIInputClicker.h>
#include <BECore/UI/UIVars.h>
#include <Events/InputEvents.h>
#include <Generated/MahjongStatsComponent.gen.hpp>
#include <Mahjong/Components/ComponentHelpers.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/Online/OnlineServerUrl.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/StatsText.h>
#include <Mahjong/Table/TileAtlas.h>
#include <chrono>

namespace BECore::Mahjong {

    namespace {

        /// The names this file asks for: nodes and elements of the scene files, UI variables. The numbered ones are a name and a number.
        struct Ids {
            static constexpr auto Stats = "Stats"_intern;
            static constexpr auto statsTitle = "statsTitle"_intern;
            static constexpr auto statsSource = "statsSource"_intern;
            static constexpr auto statsFilter = "statsFilter"_intern;
            static constexpr auto statsPager = "statsPager"_intern;
            static constexpr auto statsNote = "statsNote"_intern;
            static constexpr auto statsScale = "statsScale"_intern;
            static constexpr auto statsPreviousSign = "statsPreviousSign"_intern;
            static constexpr auto statsNextSign = "statsNextSign"_intern;
            static constexpr auto StatsSource = "StatsSource"_intern;
            static constexpr auto StatsFilterPrev = "StatsFilterPrev"_intern;
            static constexpr auto StatsFilter = "StatsFilter"_intern;
            static constexpr auto StatsFilterNext = "StatsFilterNext"_intern;
            static constexpr auto StatsPagePrev = "StatsPagePrev"_intern;
            static constexpr auto StatsPager = "StatsPager"_intern;
            static constexpr auto StatsPageNext = "StatsPageNext"_intern;
            static constexpr auto StatsNote = "StatsNote"_intern;
            static constexpr auto StatsScale = "StatsScale"_intern;
            static constexpr auto StatsTiles = "StatsTiles"_intern;
            static constexpr auto StatsConfirm = "StatsConfirm"_intern;
            static constexpr auto StatsReset = "StatsReset"_intern;
        };

        /// The faces of the buttons of the filter and the pager: signs, no words of a language
        constexpr StringView kPreviousSign = "<";
        constexpr StringView kNextSign = ">";

        constexpr StringView kCaptionVariable = "statsCaption";
        constexpr StringView kValueVariable = "statsValue";
        constexpr StringView kRowElement = "StatsRow";
        constexpr StringView kValueElement = "StatsValue";
        constexpr StringView kTileElement = "StatsTile";

        constexpr StringView kOpenAction = "MahjongStats";
        constexpr StringView kSourceAction = "MahjongStatsSource";
        constexpr StringView kFilterPrevAction = "MahjongStatsFilterPrev";
        constexpr StringView kFilterNextAction = "MahjongStatsFilterNext";
        constexpr StringView kPagePrevAction = "MahjongStatsPagePrev";
        constexpr StringView kPageNextAction = "MahjongStatsPageNext";
        constexpr StringView kResetAction = "MahjongStatsReset";
        constexpr StringView kEraseAction = "MahjongStatsErase";
        constexpr StringView kCancelAction = "MahjongStatsCancel";
        constexpr StringView kBackAction = "MahjongStatsBack";

        void SetDisabled(UICanvasComponent& canvas, PoolString button, bool disabled) {
            UIElement* element = canvas.GetRoot().FindByName(button);
            UIInputClicker* clicker = element != nullptr ? element->GetComponent<UIInputClicker>() : nullptr;
            ASSERT(clicker != nullptr, "SetDisabled: the node file of Stats lacks a button");
            if (clicker != nullptr) {
                clicker->disabled = disabled;
            }
        }

        void SetTile(UICanvasComponent& canvas, PoolString name, Tile tile) {
            UIElement* element = canvas.GetRoot().FindByName(name);
            UIImageComponent* image = element != nullptr ? element->GetComponent<UIImageComponent>() : nullptr;
            ASSERT(image != nullptr, "SetTile: the node file of Stats has no picture StatsTile<N> for a tile of the best hand");
            if (image != nullptr) {
                image->sprite = PoolString::Intern(SpriteName(tile));
            }
        }

        StatsRating RatingOf(const OnlineRatingQuery* query) {
            if (query == nullptr) {
                return {};
            }
            const RatingRecord& record = query->Record();
            return StatsRating{query->State(), record.rating, record.matches, record.lastChange};
        }

    }  // namespace

    void MahjongStatsComponent::OnAttached() {
        SubscribeInScene<InputEvents::ActionEvent, &MahjongStatsComponent::OnAction>(this);
    }

    void MahjongStatsComponent::OnDraw() {
        BE_PROFILE_SCOPE("MahjongStats::OnDraw");
        MahjongGame* game = MahjongGame::GetActive();
        if (game != nullptr) {
            FollowRating(*game);
            if (!game->IsStatsOpen()) {
                game = nullptr;
            }
        }
        Key key;
        const OnlineRatingQuery* query = nullptr;
        if (game != nullptr) {
            query = game->FindRatingQuery();
            const uint64_t rating = query != nullptr ? query->Version() : 0;
            key = {game, game->StatsVersion(), game->GetStatsScreen().Version(), rating, CoreManager::GetUIStrings().GetVersion()};
        }
        if (key == _published) {
            return;
        }
        _published = key;
        if (game != nullptr) {
            Publish(*game, query);
        }
        UICanvasComponent::SetVisibleByName(GetScene(), Ids::Stats, game != nullptr);
    }

    void MahjongStatsComponent::FollowRating(MahjongGame& game) {
        OnlineRatingQuery* query = game.FindRatingQuery();
        if (!game.IsStatsOpen()) {
            if (query != nullptr && query->State() != OnlineRatingState::Idle) {
                query->Stop();
            }
            return;
        }
        if (game.GetStatsScreen().ShowsRating() && (query == nullptr || query->State() == OnlineRatingState::Idle)) {
            query = &game.GetRatingQuery();
            query->Start(OnlineServerUrl());
        }
        if (query != nullptr) {
            query->Update(std::chrono::steady_clock::now());
        }
    }

    void MahjongStatsComponent::OnAction(const InputEvents::ActionEvent& event) {
        MahjongGame* game = MahjongGame::GetActive();
        if (game == nullptr) {
            return;
        }
        const StringView action = event.action.ToStringView();
        if (action == kOpenAction) {
            // A button of `Options` or of Home: out of date while neither is up, or while the rules lie over Home
            if (game->IsOptionsOpen() || (game->IsHomeOpen() && !game->IsRulesOpen())) {
                game->OpenStats();
            }
            return;
        }
        if (!game->IsStatsOpen()) {
            return;
        }
        StatsScreen& screen = game->GetStatsScreen();
        if (action == kSourceAction) {
            screen.ToggleSource(game->GetStats());
        } else if (action == kFilterPrevAction) {
            screen.StepFilter(game->GetStats(), -1);
        } else if (action == kFilterNextAction) {
            screen.StepFilter(game->GetStats(), 1);
        } else if (action == kPagePrevAction) {
            screen.StepPage(game->GetStats(), -1);
        } else if (action == kPageNextAction) {
            screen.StepPage(game->GetStats(), 1);
        } else if (action == kResetAction) {
            screen.AskReset(game->GetStats());
        } else if (action == kEraseAction) {
            if (screen.IsConfirmingReset()) {
                game->ResetStats();
                screen.Restart(screen.Source());
            }
        } else if (action == kCancelAction) {
            screen.CancelReset();
        } else if (action == kBackAction) {
            if (!screen.CancelReset()) {
                game->CloseStats();
            }
        }
    }

    void MahjongStatsComponent::Publish(const MahjongGame& game, const OnlineRatingQuery* query) {
        const auto canvas = GetNode().GetComponent<UICanvasComponent>();
        if (!canvas) {
            return;
        }
        const StatsPage page = FormatStatsPage(CoreManager::GetUIStrings(), game.GetStats(), game.GetStatsScreen(), RatingOf(query));
        UIVars& vars = CoreManager::GetUIVars();
        vars.Set(Ids::statsTitle, StringView(page.title));
        vars.Set(Ids::statsSource, StringView(page.source));
        vars.Set(Ids::statsFilter, StringView(page.filter));
        vars.Set(Ids::statsPager, StringView(page.pager));
        vars.Set(Ids::statsNote, StringView(page.note));
        vars.Set(Ids::statsScale, StringView(page.scale));
        vars.Set(Ids::statsPreviousSign, kPreviousSign);
        vars.Set(Ids::statsNextSign, kNextSign);
        for (int i = 0; i < kStatsRows; ++i) {
            const bool has = i < static_cast<int>(page.rows.size());
            vars.Set(IndexedName(kCaptionVariable, i), has ? StringView(page.rows[static_cast<size_t>(i)].caption) : StringView());
            vars.Set(IndexedName(kValueVariable, i), has ? StringView(page.rows[static_cast<size_t>(i)].value) : StringView());
        }
        PublishElements(*canvas, page);
    }

    void MahjongStatsComponent::PublishElements(UICanvasComponent& canvas, const StatsPage& page) {
        const bool asked = page.confirmingReset;
        for (const PoolString name : {PoolString(Ids::StatsSource), PoolString(Ids::StatsFilterPrev), PoolString(Ids::StatsFilter), PoolString(Ids::StatsFilterNext), PoolString(Ids::StatsPagePrev),
                                      PoolString(Ids::StatsPager), PoolString(Ids::StatsPageNext), PoolString(Ids::StatsReset)}) {
            canvas.SetElementVisible(name, !asked);
        }
        SetDisabled(canvas, Ids::StatsFilterPrev, !page.canFilter);
        SetDisabled(canvas, Ids::StatsFilterNext, !page.canFilter);
        SetDisabled(canvas, Ids::StatsPagePrev, !page.hasPrevious);
        SetDisabled(canvas, Ids::StatsPageNext, !page.hasNext);
        SetDisabled(canvas, Ids::StatsReset, !page.canReset);
        for (int i = 0; i < kStatsRows; ++i) {
            const bool has = i < static_cast<int>(page.rows.size());
            canvas.SetElementVisible(IndexedName(kRowElement, i), !asked && has);
            canvas.SetElementVisible(IndexedName(kValueElement, i), has && !page.rows[static_cast<size_t>(i)].value.empty());  // else the caption takes its room
        }
        canvas.SetElementVisible(Ids::StatsNote, !asked && !page.note.empty());
        canvas.SetElementVisible(Ids::StatsScale, !asked && !page.scale.empty());
        canvas.SetElementVisible(Ids::StatsTiles, !asked && !page.tiles.empty());
        for (int i = 0; i < kMaxWinningTiles; ++i) {
            const PoolString name = IndexedName(kTileElement, i);
            const bool has = i < static_cast<int>(page.tiles.size());
            if (has) {
                SetTile(canvas, name, page.tiles[static_cast<size_t>(i)]);
            }
            canvas.SetElementVisible(name, has);
        }
        canvas.SetElementVisible(Ids::StatsConfirm, asked);
    }

}  // namespace BECore::Mahjong
