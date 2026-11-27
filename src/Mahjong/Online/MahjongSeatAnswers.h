#pragma once

#include <Games/SeatedAnswers.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/ScoreHand.h>

namespace BECore::Mahjong {

    // The answers of `MahjongSeatedGame`. They derive the engine's `BE_CLASS` bases but are plain structs with a `WriteJson` of their own:
    // a reflected writer leaves out a member that has no value, and the room's clients read `null` (`ReadOnlineView` refuses a missing
    // nullable member), so the bytes of the wire are written by hand, keys in byte order (`src/Mahjong/Online/CLAUDE.md`, "A view").

    /// What one seat sees: the document of its view as a compact text made at the call. A snapshot, because the room carries the view
    /// from the game to the hub while the game moves on.
    class MahjongSeatView : public SeatedView {
    public:
        /// @p document is one JSON object; a test may build a view with a defect by editing the text of a real one.
        explicit MahjongSeatView(String document);

        [[nodiscard]] const String& Document() const noexcept {
            return _document;
        }

        void WriteJson(JsonWriter& writer) const override;

    private:
        String _document;
    };

    /// One action of a seat: a move of the hand or the `next_hand` of the ready check.
    struct MahjongSeatAction : SeatedAction {
        bool nextHand = false;
        HandAction hand;

        void WriteJson(JsonWriter& writer) const override;
    };

    /// What an applied action did, public information only (it goes to every seat): `applied` has no tile on a concealed kong and no
    /// value for a `pass` (it would tell which seat could claim), `settlement` is set only by the `next_hand` that settled the hand.
    struct MahjongSeatOutcome : SeatedOutcome {
        /// The `next_hand` of the ready check; then `applied` is none.
        bool nextHand = false;
        /// The move of the hand, as the client sent it; the writer drops what is not public.
        Optional<HandAction> applied;
        SessionPhase phase = SessionPhase::Playing;
        Optional<HandSettlement> settlement;
        uint64_t version = 0;

        void WriteJson(JsonWriter& writer) const override;
    };

}  // namespace BECore::Mahjong
