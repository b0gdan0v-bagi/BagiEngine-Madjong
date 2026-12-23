#pragma once

#include <EASTL/array.h>
#include <Mahjong/Game/FixedWall.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/Payments.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Game/Seats.h>

namespace BECore::Mahjong {

    /// Whether a hand that East wins (and so deals again) counts towards `handsPerMatch`. The one place of this rule: with `true` a match
    /// is always exactly `handsPerMatch` hands long; with `false` the number of hands depends on the play (unbounded in theory).
    inline constexpr bool kEastRepeatCountsAsHand = true;

    /// The part of the match the bookkeeping of the rules needs.
    struct MatchProgress {
        int handsPlayed = 0;
        Seat east = 0;

        bool operator==(const MatchProgress&) const = default;
    };

    /**
     * @brief The progress after a hand: pure bookkeeping, so a test covers every case without playing a hand. East wins when it is
     *        the winner or one of `alsoWon`.
     *
     * Under `RuleSet::dealerRepeats` East deals again after its win, after a drawn wall it waits at (`HandSettlement::waiting`,
     * nagashi or not) and after an abortive draw; else the deal passes. The count is of the passes only, so East moves exactly when
     * it does, and neither `settings.replayDrawnHand` nor `kEastRepeatCountsAsHand` is read.
     *
     * Without it: East wins and deals again (the hand counts as `kEastRepeatCountsAsHand` says). A drawn hand with
     * `settings.replayDrawnHand` moves nothing and does not count; a drawn hand without it is drawn, not replayed: the hand counts
     * and the deal moves on.
     */
    [[nodiscard]] MatchProgress NextProgress(MatchProgress progress, const HandSettlement& settlement, const MahjongSettings& settings) noexcept;

    /// The deals of one round wind: one per seat under `RuleSet::dealerRepeats`, else a quarter of `settings.handsPerMatch`.
    [[nodiscard]] int HandsPerRound(const MahjongSettings& settings) noexcept;

    /// The round wind of the hand that follows `handsPlayed` counted hands: one wind per `HandsPerRound`, North beyond the fourth,
    /// East for a round of no hands.
    [[nodiscard]] Wind RoundWindOf(int handsPlayed, const MahjongSettings& settings) noexcept;

    /// How high `handsPlayed` gets: `handsPerMatch`, and one wind more under a `RuleSet::targetScore`.
    [[nodiscard]] int MaxHandsPlayed(const MahjongSettings& settings) noexcept;

    /// The most honba, and stakes on the table, a position may start with: 0 under rules that do not pay them.
    [[nodiscard]] int MaxStartHonba(const RuleSet& rules) noexcept;
    [[nodiscard]] int MaxStartTableStakes(const RuleSet& rules) noexcept;

    /// Whether `handsPlayed` counted hands leave no hand to play, whatever the scores are; `Match::EndsMatch` knows the earlier ends.
    [[nodiscard]] bool IsMatchOver(int handsPlayed, const MahjongSettings& settings) noexcept;

    /// `handsPerMatch` a positive multiple of `kRoundsPerMatch` up to `kMaxHandsPerMatch`, `limit` in `0..kMaxLimit` and `startingScore` in
    /// `+-kMaxScore` (`MahjongSettings.h`), playable rules, and `flowers` on under rules that have them. The one place of these bounds:
    /// every start, from a request, a save or a log, goes through it.
    [[nodiscard]] bool IsPlayable(const MahjongSettings& settings) noexcept;

    /// Where a match stands: not started, a hand is in progress (`Hand()` may already be `Finished`, waiting for `EndHand`), or over.
    CORE_ENUM(MatchPhase, uint8_t, NotStarted, InHand, Finished)

    /// Why the match refused something. A refusal changes nothing.
    CORE_ENUM(MatchError, uint8_t,
              BadSettings,      // `IsPlayable` is false (the hands, the limit, the starting score or a rule is outside its bound)
              NotInHand,        // the match is not started or is over: there is no hand to end
              HandNotFinished,  // `EndHand` while the hand in progress has no result yet
              HandRefused,      // the next hand could not begin (cannot happen with winds made by `MakeSeatWinds`)
              BadDeal           // `Start` from a `FixedStart`: the deal, `handsPlayed`, a seat's score (beyond `+-kMaxScore`), honba, stakes or the first hand is refused
    )

    using MatchStatus = std::expected<void, MatchError>;

    /**
     * @brief A match of mahjong over `HandModel`s: the winds, the deal and the scores. Plain C++, no scene. The rules of the match:
     *        `Game/CLAUDE.md` ("Match").
     *
     * `Start(settings, seed)` seeds the match's own `MahjongRng`: the draw for East (`RollSeatWinds`), then one wall per hand
     * (`MakeWall`), so one seed is one match. The caller plays the hand through `Hand()` and calls `EndHand()` once it is
     * `Finished`; the match then deals the next hand, or is `Finished` after the last one (it keeps that last hand, and `EndHand` is
     * refused). `ApplySettlement` is the same step for a settlement made elsewhere, which is how the rules of the match are tested.
     */
    class Match {
    public:
        /// Starts a new match (whatever was going on is dropped) and deals the first hand. `BadSettings`, and nothing changes, unless
        /// `IsPlayable(settings)`.
        MatchStatus Start(const MahjongSettings& settings, uint32_t seed);

        /**
         * @brief Starts a match from a position: the first hand is the fixed wall of `state.deal` (East `state.deal.east`, no draw for
         *        East), `state.handsPlayed` hands already counted (the round wind follows), `state.scores` as the scores and
         *        `state.honba` and `state.tableStakes` on the table.
         *
         * `seed` seeds the match's own rng, which the **next** hands use (`MakeWall`), so one position and one seed are one match.
         * `BadSettings` unless `IsPlayable(settings)`; `BadDeal` for a deal `TryBuildFixedWall` refuses, `handsPlayed` outside
         * `0..MaxHandsPlayed(settings) - 1`, a score outside `+-kMaxScore`, honba or stakes outside `0..MaxStartHonba` and
         * `0..MaxStartTableStakes`, or a hand `Begin` refuses. A refusal changes nothing.
         */
        MatchStatus Start(const MahjongSettings& settings, uint32_t seed, const FixedStart& state);

        [[nodiscard]] MatchPhase GetPhase() const noexcept {
            return _phase;
        }
        [[nodiscard]] const MahjongSettings& GetSettings() const noexcept {
            return _settings;
        }
        /// The hand in progress, or the last hand once the match is over. A default `HandModel` (a finished, drawn hand) before `Start`.
        [[nodiscard]] const HandModel& Hand() const noexcept {
            return _hand;
        }
        /// The hand in progress, to play it.
        [[nodiscard]] HandModel& Hand() noexcept {
            return _hand;
        }
        [[nodiscard]] const SeatScores& Scores() const noexcept {
            return _scores;
        }
        /// The riichi stakes drawn hands have left on the table, for the next winner (`HandModel::TableStakes` of the hand in progress).
        [[nodiscard]] int TableStakes() const noexcept {
            return _tableStakes;
        }
        /// The honba of the hand in progress: under `RuleSet::honbaPayment`, the drawn hands and East's wins in a row up to it, to
        /// `kMaxHonba`; else 0.
        [[nodiscard]] int Honba() const noexcept {
            return _honba;
        }
        /// The dealer of the hand in progress (of the next hand once the match is over).
        [[nodiscard]] Seat East() const noexcept {
            return _progress.east;
        }
        /// The wind of each seat in the hand in progress (of the next hand once the match is over, like `East()`).
        [[nodiscard]] SeatWinds Winds() const noexcept {
            return MakeSeatWinds(_progress.east);
        }
        /// The round wind of the hand in progress (of the next hand once the match is over: North, `RoundWindOf` stops there).
        [[nodiscard]] Wind RoundWind() const noexcept {
            return RoundWindOf(_progress.handsPlayed, _settings);
        }
        [[nodiscard]] int HandsPlayed() const noexcept {
            return _progress.handsPlayed;
        }
        [[nodiscard]] int HandsTotal() const noexcept {
            return _settings.handsPerMatch;
        }
        /// The counted hands before the one on the table: `HandsPlayed()`, and those before the last hand once the match is over.
        [[nodiscard]] int HandsBeforeTableHand() const noexcept;
        /// Every hand settled so far, a replayed drawn hand too.
        [[nodiscard]] const Vector<HandSettlement>& History() const noexcept {
            return _history;
        }

        /**
         * @brief Settles the finished hand in progress and goes on: returns the settlement that was applied. Errors: `NotInHand`,
         *        `HandNotFinished`.
         */
        std::expected<HandSettlement, MatchError> EndHand();

        /**
         * @brief Whether applying `settlement` to the hand in progress finishes the match; changes nothing.
         *
         * Without `RuleSet::dealerRepeats` it does when the count reaches `handsPerMatch`, and under `bankruptEnds` when a score is
         * below 0 after the hand (0 plays on). With it, further:
         * - the deal passed and the count reached `handsPerMatch`: over when there is no `targetScore` or some seat holds it, else
         *   one more wind is played, after which it is over whatever the scores are;
         * - East kept the deal on the last scheduled hand: over only under `dealerFirstEnds`, after a win or a waiting draw (not an
         *   abortive one), when East is first in the standings and holds `targetScore`;
         * - East kept the deal in the extra wind: over when some seat holds `targetScore`;
         * - the hand is the `kMaxDealsPerMatch`th this match settled.
         */
        [[nodiscard]] bool EndsMatch(const HandSettlement& settlement) const;

        /// The points `ApplySettlement` of `settlement` leaves each seat with, the stakes included that a match ending with it gives
        /// to the first of the standings. Changes nothing.
        [[nodiscard]] SeatScores ScoresOnceSettled(const HandSettlement& settlement) const;

        /**
         * @brief Applies a settlement to the hand in progress, moves the deal and the count by `NextProgress`, then begins the next
         *        hand or finishes the match, as `EndsMatch` says.
         *
         * A match that ends with stakes on the table gives their points to the first of the standings; the settlement in `History()`
         * stays as it was. A score stops at the technical bound of `Match.cpp`, which only a match of endlessly replayed draws that
         * pay, or of very many of the largest hands, can reach.
         * `EndHand` calls it; it does not look at the hand in progress, so a test feeds it made-up settlements. Errors: `NotInHand`.
         */
        MatchStatus ApplySettlement(const HandSettlement& settlement);

        /// The seats by points, best first. Equal points rank in seat order, under `RuleSet::dealerRepeats` in the order of the deal
        /// from the match's first East.
        [[nodiscard]] Array<Seat, kSeatCount> Standings() const;

        /**
         * @brief Shows a match that is played elsewhere (an online room): everything is taken over as it is, nothing is checked or
         *        played. For a front end that draws the table of a server; the rules never call it.
         *
         * `hand` is a model made by `HandModel::ForDisplay`; `History()` stays empty. The match is **remote** (`IsRemote()`): `EndHand`
         * and `ApplySettlement` are refused with `NotInHand`, so it can never deal a real hand. `Start` makes a real match again.
         */
        void ShowRemote(const MahjongSettings& settings, MatchPhase phase, int handsPlayed, Seat east, const SeatScores& scores, HandModel hand);
        /// Set by `ShowRemote` and not started since.
        [[nodiscard]] bool IsRemote() const noexcept {
            return _hand.IsDisplayOnly();
        }

    private:
        /// Deals the hand of `progress` into `hand`; `scores` say who cannot pay the stake of a declaration in it.
        MatchStatus DealHand(const MatchProgress& progress, const SeatScores& scores, int honba, int tableStakes, HandModel& hand);

        MahjongSettings _settings;
        MahjongRng _rng;
        MatchPhase _phase = MatchPhase::NotStarted;
        MatchProgress _progress;
        SeatScores _scores{};
        int _tableStakes = 0;
        int _honba = 0;
        HandModel _hand;
        Vector<HandSettlement> _history;
    };

    /// Where the table stands for a front end: some seat has to act, the hand is over and waits for the next one, or the match is over.
    CORE_ENUM(SessionPhase, uint8_t, Playing, HandOver, MatchOver)

    /// The phase of a match by the one rule of `TableSession::GetPhase`; a user with no session (the room's game) calls it itself.
    [[nodiscard]] inline SessionPhase PhaseOfMatch(const Match& match) noexcept {
        if (match.GetPhase() != MatchPhase::InHand) {
            return SessionPhase::MatchOver;
        }
        return match.Hand().GetPhase() == Phase::Finished ? SessionPhase::HandOver : SessionPhase::Playing;
    }

}  // namespace BECore::Mahjong
