#include "ReviewPage.h"

#include <Mahjong/Game/HandShape.h>

namespace BECore::Mahjong {

    namespace {

        void AppendMeld(Vector<Tile>& tiles, const Meld& meld) {
            if (meld.kind == MeldKind::Chow) {
                for (const Tile member : ChowTiles(meld.first)) {
                    tiles.push_back(member);
                }
                return;
            }
            const int count = meld.kind == MeldKind::Kong ? kCopiesPerTile : kTilesPerSet;
            for (int copy = 0; copy < count; ++copy) {
                tiles.push_back(meld.first);
            }
        }

        StringView VerdictKey(const ReviewedDecision& decision) {
            if (!CanJudge(decision.before, decision.taken)) {
                return "review.verdict.none";
            }
            return decision.note.has_value() ? "review.verdict.differs" : "review.verdict.same";
        }

    }  // namespace

    int ReviewPageCount(const HandReview& review) noexcept {
        return static_cast<int>(review.decisions.size());
    }

    ReviewPage FormatReviewPage(const UIStrings& strings, const HandReview& review, int index, const SeatWho& who) {
        ReviewPage page;
        const int count = ReviewPageCount(review);
        if (count == 0) {
            return page;
        }
        index = std::clamp(index, 0, count - 1);
        const ReviewedDecision& decision = review.decisions[static_cast<size_t>(index)];
        const TableView& view = decision.before;

        page.title = Tr(strings, "review.title", {{"seat", SeatLabel(strings, decision.seat, view.seatWind, who)}});
        page.pager = Tr(strings, "review.pager", {{"n", Format("{}", index + 1)}, {"total", Format("{}", count)}});
        page.differs = decision.note.has_value();
        page.verdict = Tr(strings, VerdictKey(decision));

        page.hand = view.own.concealed;
        for (const Meld& meld : view.own.melds) {
            AppendMeld(page.open, meld);
        }
        page.open.insert(page.open.end(), view.own.bonus.begin(), view.own.bonus.end());

        const String tally = review.tally.moves > 0 ? Tr(strings, "review.tally", {{"agreed", Format("{}", review.tally.agreed)}, {"moves", Format("{}", review.tally.moves)}}) : String();
        if (decision.note.has_value()) {
            page.card = MakeNoteCard(strings, *decision.note, tally);
        } else if (decision.explained.has_value()) {
            page.card = MakeAdviceCard(strings, view, *decision.explained, tally);
        }
        return page;
    }

}  // namespace BECore::Mahjong
