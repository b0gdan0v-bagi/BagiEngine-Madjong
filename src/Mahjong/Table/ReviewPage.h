#pragma once

#include <Mahjong/Table/HandReview.h>
#include <Mahjong/Table/HintCard.h>
#include <Mahjong/Table/SeatName.h>

namespace BECore::Mahjong {

    /**
     * One page of the review screen (the nodes `Review` and `ReviewAction`): one decision of a person as plain data, in the words of the
     * language. No scene: the component only puts the page into variables. The card is the coach's own (`MakeNoteCard` for a move that
     * differs from the computer's, `MakeAdviceCard` for one that agrees), so its words and numbers are the coach's. Every sentence is a
     * key `review.*` (or one of the card's) with placeholders.
     */

    /// The longest line of each text, in code points, in every language: what the nodes are made for (`MahjongReviewTest`).
    inline constexpr size_t kReviewMaxTitleLength = 32;
    inline constexpr size_t kReviewMaxPagerLength = 20;
    inline constexpr size_t kReviewMaxVerdictLength = 26;
    inline constexpr size_t kReviewMaxTallyLength = 32;

    /// The pictures of the trays of the node `Review`: a concealed hand of 14 tiles, four kongs and eight bonus tiles.
    inline constexpr int kReviewMaxHandTiles = 14;
    inline constexpr int kReviewMaxOpenTiles = 24;

    /// What the page shows of one decision. `hand` is the viewer's concealed tiles in the order of the view, `open` its melds (a
    /// concealed kong too: they are its own) and then its bonus tiles; nothing of another seat. All empty for a review with no decision.
    struct ReviewPage {
        String title;
        String pager;
        /// The move differs from the computer's (a note exists).
        bool differs = false;
        String verdict;
        Vector<Tile> hand;
        Vector<Tile> open;
        HintCard card;
    };

    /// How many pages the review has: one per decision.
    [[nodiscard]] int ReviewPageCount(const HandReview& review) noexcept;

    /// The page of decision `index` (0-based, clamped into the range); an empty page when the review has no decision. `who` names the
    /// seat in the title. The last line of the card is the hand's tally (`review.tally`).
    [[nodiscard]] ReviewPage FormatReviewPage(const UIStrings& strings, const HandReview& review, int index, const SeatWho& who);

}  // namespace BECore::Mahjong
