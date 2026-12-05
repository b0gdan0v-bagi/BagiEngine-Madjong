#pragma once

#include <Games/ISeatedGame.h>
#include <Games/SeatedGameRegistry.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Online/OnlineWire.h>

namespace BECore::Mahjong {

    /// The seed of a computer's rng at a state: one function of the match seed and the state version, so asking again gives the same answer.
    [[nodiscard]] uint32_t MixSeed(uint32_t seed, uint64_t version) noexcept;

    /**
     * @brief Mahjong for four seats in a room: `ISeatedGame` over `Match` and `HandModel`, with no scene, no `MahjongGame` and no
     *        `TableSession`. Contract and reasons: `src/Mahjong/Online/CLAUDE.md`; the interface: `engine/src/Modules/Games/CLAUDE.md`,
     *        "Seats".
     *
     * Room seat `i` is Mahjong seat `i`. The adapter knows no person from a computer: the room decides who is a computer at any moment
     * and asks `ChooseComputerAction` for those seats. A seat's computer player is made at its first such call and kept for the match.
     * The options of `Start` are untrusted: a wrong member is an error that changes nothing, others are ignored.
     *
     * The view of a seat is its own hand and the public table, never another hand; only a finished hand shows all four, in `result`. A
     * change of its keys is a change of the wire format (`kOnlineViewFormat`).
     */
    class MahjongSeatedGame : public ISeatedGame {
    public:
        [[nodiscard]] static SeatedGameInfo Info();

        [[nodiscard]] int GetSeatCount() const override;
        std::expected<void, ControlError> Start(uint64_t seed, JsonView options) override;
        [[nodiscard]] std::expected<UniquePtr<SeatedView>, ControlError> GetSeatView(int seat) const override;
        [[nodiscard]] std::expected<UniquePtr<SeatedActions>, ControlError> GetSeatActions(int seat) const override;
        std::expected<UniquePtr<SeatedOutcome>, ControlError> PerformSeatAction(int seat, JsonView action) override;
        [[nodiscard]] bool ChooseComputerAction(int seat, JsonWriter& action) const override;
        [[nodiscard]] bool IsFinished() const override;
        /// What `MakeMahjongRecordRule` reads of the match (`RatingMatchResult`); false before the start
        [[nodiscard]] bool WriteMatchResult(JsonWriter& result) const override;
        [[nodiscard]] uint64_t GetStateVersion() const override;

        /// For tests, never from the server: the truth behind the views. Changing the match through the non-const one does not move the
        /// version: `AnnounceChange()` does.
        [[nodiscard]] const Match& GetMatch() const noexcept {
            return _match;
        }
        [[nodiscard]] Match& GetMatch() noexcept {
            return _match;
        }
        /// For tests: sends a position laid through `GetMatch()` to the clients as if a move had made it.
        void AnnounceChange() noexcept {
            ++_version;
        }
        /// For tests: what the computer of `seat` decided of its plan this hand (`ComputerPlayer::PlanDecisionState`); `Unread` for a
        /// seat no computer has played yet and for a number that is no seat.
        [[nodiscard]] PlanDecision::State PlanDecisionOf(Seat seat) const noexcept;
        /// For tests: the computers made from now on play by `profile` (a player that is no level of the scale, such as the weighted
        /// profile level 8 plays outside the classic rules), not by the level of the options; null: by the level again. Computers
        /// already made keep theirs.
        void SetComputerProfile(const LevelProfile* profile) noexcept {
            _computerProfile = profile;
        }

    private:
        /// `nextHand` stands for the ready check.
        struct SeatMoves {
            bool nextHand = false;
            Vector<HandAction> hand;

            [[nodiscard]] bool Empty() const noexcept {
                return !nextHand && hand.empty();
            }
        };

        [[nodiscard]] SeatMoves MovesOf(Seat seat) const;
        [[nodiscard]] bool AllReadyBut(Seat seat) const;

        Match _match;
        ComputerLevel _level = kDefaultLevel;
        const LevelProfile* _computerProfile = nullptr;
        bool _hintsAllowed = false;
        uint32_t _matchSeed = 0;
        uint64_t _version = 0;
        Array<bool, kSeatCount> _ready{};
        /// The computers of the match by seat, none before a seat's first computer call. `mutable`: `ChooseComputerAction` is `const`
        /// in the engine's interface, and the server serializes every call.
        mutable Array<Optional<ComputerPlayer>, kSeatCount> _computers;
        /// `RatingMatchResult::computerPlayed`; the room performs at once what `ChooseComputerAction` answers
        mutable Array<bool, kSeatCount> _computerPlayed{};
    };

}  // namespace BECore::Mahjong
