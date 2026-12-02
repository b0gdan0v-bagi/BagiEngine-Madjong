#pragma once

#include <BECore/PoolString/PoolString.h>
#include <BECore/Reflection/TypeTraits.h>
#include <BECore/UI/UIStrings.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/Score.h>
#include <Mahjong/Table/TutorialScript.h>

namespace BECore::Mahjong {

    /// The config of the steps of the tutorial, a `TutorialLibrary` of the engine
    inline constexpr StringView kTutorialStepsName = "MahjongTutorial";

    /// What the document of the steps and its host call things
    struct TutorialStepNames {
        /// The one-step tutorial that asks whether the player wants the guided hand
        static constexpr StringView offer = "offer";
        /// The guided hand
        static constexpr StringView firstHand = "firstHand";

        /// The situation that deals the tutorial's table
        static constexpr auto deal = "deal"_intern;
        /// The situation that brings the table to the mark of the script its argument names (`TutorialTable::FastForward`)
        static constexpr auto at = "at"_intern;

        /// The rects of the game a step points at: the viewer's hand, and the discards of the player across (what the waiting steps
        /// watch: high on the table, so a plate under it leaves the hand free)
        static constexpr auto hand = "hand"_intern;
        static constexpr auto discards = "discards"_intern;
        /// What the person's next move presses: the hand tile of a discard, the button of a claim, a kong or a win
        static constexpr auto move = "move"_intern;
        /// The switch of the calling-hand declaration
        static constexpr auto declare = "declare"_intern;
    };

    /**
     * @brief What the steps of the tutorial read of the table: the level `view` of the context of `config/MahjongTutorial.xml`
     *
     * Made from the person's `TableView`, the counts of the person's own moves and, once the hand is over and every hand lies open, the
     * winner's score: a step cannot peek at a hidden tile. The words are interned: they come from one scripted hand, so the pool stays
     * bounded.
     */
    struct TutorialFacts {
        BE_CLASS(TutorialFacts)

        /// The person's accepted moves of the hand
        BE_REFLECT_FIELD int32_t discards = 0;
        BE_REFLECT_FIELD int32_t pungs = 0;
        BE_REFLECT_FIELD int32_t chows = 0;
        BE_REFLECT_FIELD int32_t kongs = 0;
        /// What the rules let the person do now
        BE_REFLECT_FIELD bool canPung = false;
        BE_REFLECT_FIELD bool canChow = false;
        BE_REFLECT_FIELD bool canKong = false;
        BE_REFLECT_FIELD bool canWin = false;
        /// The switch of the calling-hand declaration is on
        BE_REFLECT_FIELD bool declaring = false;
        /// The person's calling hand is declared
        BE_REFLECT_FIELD bool calling = false;
        BE_REFLECT_FIELD bool handOver = false;
        /// `Shanten` of the person's concealed tiles, the melds counted
        BE_REFLECT_FIELD int32_t shanten = 0;
        /// The kinds of tile the hand waits for (`WaitingTiles`) and their copies the person cannot see
        BE_REFLECT_FIELD int32_t waitKinds = 0;
        BE_REFLECT_FIELD int32_t waitCopies = 0;
        /// The winner's score, zeros until the hand is over
        BE_REFLECT_FIELD int32_t points = 0;
        BE_REFLECT_FIELD int32_t doubles = 0;
        BE_REFLECT_FIELD int32_t score = 0;
        /// The name of the tile of the person's next move: the tile to discard or to make a kong of, the one a claim takes
        BE_REFLECT_FIELD PoolString tile;
        /// The name of the seat whose tile a claim window offers, empty outside a window
        BE_REFLECT_FIELD PoolString from;
        /// The names of the tiles the hand waits for
        BE_REFLECT_FIELD PoolString waits;
        /// The key of the words for pressing a hand tile: once, or twice where a tap only selects
        BE_REFLECT_FIELD PoolString press;

        [[nodiscard]] bool operator==(const TutorialFacts&) const = default;
    };

    /// What `MakeTutorialFacts` reads. It borrows: made for one call.
    struct TutorialFactsSource {
        /// The person's view of the tutorial's hand
        const TableView& view;
        TutorialCounts counts;
        /// The person's next move of the script (`TutorialTable::NextPersonMove`)
        Optional<HandAction> next;
        /// The winner's score of the finished hand; not read before the hand is over
        const ScoreBreakdown* winner = nullptr;
        bool declaring = false;
        /// A tap on a hand tile only selects it (`UsesTapToSelect`)
        bool tapToSelect = false;
    };

    /// The facts of @p source with the words in the current language of @p strings. It allocates: make them again only when the session, the
    /// language or a switch moved.
    [[nodiscard]] TutorialFacts MakeTutorialFacts(const TutorialFactsSource& source, const UIStrings& strings);

}  // namespace BECore::Mahjong
