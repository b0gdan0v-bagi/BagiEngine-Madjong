#pragma once

#include <BECore/Reflection/ReflectionMarkers.h>
#include <BECore/Values/Context.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/RuleQuestions.h>

namespace BECore::Mahjong {

    /*
     * What a computed value of a bot reads (`BotRating.h`): a reflected object per level of a context. The level `rules` is
     * `TableView::rules` itself; the others are the structs below, each filled from a `TableView` alone, so a formula cannot peek.
     * A formula names the levels and fields as they are spelled here; the struct names are registry names of the whole program (the
     * registry knows the simple class name only).
     */

    /// Level `table`: the same for every discard of one decision.
    struct BotTableFacts {
        BE_CLASS(BotTableFacts)

        BE_REFLECT_FIELD Wind seatWind = Wind::East;
        BE_REFLECT_FIELD Wind roundWind = Wind::East;
        /// `TableView::liveCount`.
        BE_REFLECT_FIELD int32_t liveCount = 0;
        /// The discards the seat has made in this hand.
        BE_REFLECT_FIELD int32_t discards = 0;
        /// The seat's own melds, concealed kongs among them.
        BE_REFLECT_FIELD int32_t melds = 0;
        BE_REFLECT_FIELD bool callingDeclared = false;
        /// The other seats that have declared.
        BE_REFLECT_FIELD int32_t declaredOpponents = 0;
        /// The melds of the other seats together, their concealed kongs among them.
        BE_REFLECT_FIELD int32_t opponentMelds = 0;
    };

    /// Level `candidate`: one discard, what is cheap to know of it.
    struct BotCandidateFacts {
        BE_CLASS(BotCandidateFacts)

        /// `None` for an honour.
        BE_REFLECT_FIELD TileSuit suit = TileSuit::None;
        /// 1..9, 0 for an honour.
        BE_REFLECT_FIELD int32_t rank = 0;
        BE_REFLECT_FIELD bool suited = false;
        BE_REFLECT_FIELD bool honour = false;
        BE_REFLECT_FIELD bool wind = false;
        BE_REFLECT_FIELD bool dragon = false;
        BE_REFLECT_FIELD bool terminal = false;
        BE_REFLECT_FIELD bool simple = false;
        /// A value tile of the seat (`ValueTilesOf`).
        BE_REFLECT_FIELD bool valueTile = false;
        /// The concealed copies the seat holds, the one to discard among them.
        BE_REFLECT_FIELD int32_t held = 0;
        /// `UnseenCopies`.
        BE_REFLECT_FIELD int32_t unseen = 0;
        /// The copies all four seats have discarded in this hand (`PublicSeat::discardedKinds`: 0 in a view of a sampled world without `furiten`).
        BE_REFLECT_FIELD int32_t discarded = 0;
        /// `Shanten` of the tiles left after the discard.
        BE_REFLECT_FIELD int32_t shanten = 0;
        /// `KeepValue`.
        BE_REFLECT_FIELD int32_t keep = 0;
        /// The number of the `Danger` grade; 0 unless the profile reads the danger (`LevelProfile::readDanger`) and an opponent has
        /// declared.
        BE_REFLECT_FIELD int32_t danger = 0;
    };

    /// Level `accept`: costs far more than the candidate's facts, so it is a level of its own, filled only where a key reads it.
    struct BotAcceptanceFacts {
        BE_CLASS(BotAcceptanceFacts)

        /// `AcceptanceOf` the tiles left after the discard.
        BE_REFLECT_FIELD int32_t acceptance = 0;
    };

    /// Level `wait`: filled only where a key reads it.
    struct BotWaitFacts {
        BE_CLASS(BotWaitFacts)

        /// `UnseenWinningCopies` of the tiles left after the discard; 0 when they wait on nothing.
        BE_REFLECT_FIELD int32_t copies = 0;
    };

    /// The declaration of the levels and where each sits in a context.
    struct BotFactsDecl {
        ContextDecl declaration;
        LevelIndex table = 0;
        LevelIndex rules = 0;
        LevelIndex candidate = 0;
        LevelIndex accept = 0;
        LevelIndex wait = 0;
    };

    /// The one declaration the keys of a `BotRating` are compiled against, made at the first call and never destroyed. Its source
    /// file registers the facts types, so a program that calls this has them in the `TypeRegistry`.
    [[nodiscard]] const BotFactsDecl& GetBotFactsDecl();

    [[nodiscard]] BotTableFacts MakeBotTableFacts(const TableView& view);

    /// The facts of the discard of `tile`, a kind the seat holds; `shanten` is that of the tiles left, `danger` the chooser's number.
    /// With `values` (`ValueTilesOf(view)`) the rules are not asked again.
    [[nodiscard]] BotCandidateFacts MakeBotCandidateFacts(const TableView& view, Tile tile, int shanten, int danger);
    [[nodiscard]] BotCandidateFacts MakeBotCandidateFacts(const TableView& view, Tile tile, int shanten, int danger, const ValueTiles& values);

    /// `tile` is a kind the seat holds.
    [[nodiscard]] BotAcceptanceFacts MakeBotAcceptanceFacts(const TableView& view, Tile tile);

    /// `tile` is a kind the seat holds.
    [[nodiscard]] BotWaitFacts MakeBotWaitFacts(const TableView& view, Tile tile);

}  // namespace BECore::Mahjong
