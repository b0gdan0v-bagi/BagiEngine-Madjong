#include "Match.h"

#include <EASTL/algorithm.h>
#include <EASTL/sort.h>

namespace BECore::Mahjong {

    namespace {

        /// The most a seat's points change in one hand under any playable settings (`Settle`): the winner collects its score from each of
        /// the other seats, and a loser pays it and settles with the two other losers, each at most one score gap; so a seat moves by
        /// `kSeatCount - 1` payments, each at most `kMaxLimit` (no rounding takes a score past the limit) times East's factor. The worst
        /// seat is East, whose every payment is multiplied.
        constexpr int64_t kMaxChangeInHand = static_cast<int64_t>(kSeatCount - 1) * kMaxEastPaymentFactor * kMaxLimit;
        /// A match is exactly `handsPerMatch` hands of points (a drawn hand moves none) only while an East repeat counts as a hand.
        static_assert(kEastRepeatCountsAsHand, "without it the number of hands of a match is unbounded and so are the points");
        static_assert(kMaxScore + kMaxHandsPerMatch * kMaxChangeInHand <= std::numeric_limits<int>::max(), "the points of a seat stay in the range of an int in every playable match");

        [[nodiscard]] constexpr bool IsScoreInBounds(int score) noexcept {
            return score >= -kMaxScore && score <= kMaxScore;
        }

    }  // namespace

    MatchProgress NextProgress(MatchProgress progress, ResultKind kind, Seat winner, const MahjongSettings& settings) noexcept {
        if (kind == ResultKind::Drawn && settings.replayDrawnHand) {
            return progress;
        }
        const bool eastKeeps = kind == ResultKind::Win && winner == progress.east;
        if (!eastKeeps || kEastRepeatCountsAsHand) {
            ++progress.handsPlayed;
        }
        if (!eastKeeps) {
            progress.east = NextSeat(progress.east);
        }
        return progress;
    }

    Wind RoundWindOf(int handsPlayed, const MahjongSettings& settings) noexcept {
        const int handsPerRound = settings.handsPerMatch / kRoundsPerMatch;
        if (handsPerRound <= 0 || handsPlayed <= 0) {
            return Wind::East;
        }
        return static_cast<Wind>(eastl::min(handsPlayed / handsPerRound, kRoundsPerMatch - 1));
    }

    bool IsMatchOver(int handsPlayed, const MahjongSettings& settings) noexcept {
        return handsPlayed >= settings.handsPerMatch;
    }

    bool IsPlayable(const MahjongSettings& settings) noexcept {
        return settings.handsPerMatch > 0 && settings.handsPerMatch <= kMaxHandsPerMatch && settings.handsPerMatch % kRoundsPerMatch == 0 && settings.limit >= 0 && settings.limit <= kMaxLimit &&
               IsScoreInBounds(settings.startingScore) && IsPlayable(settings.rules) && settings.rules.play.minimumScore <= LimitCap(settings.limit, settings.rules.rounding) &&
               (settings.flowers || !settings.rules.flowers);
    }

    MatchStatus Match::DealHand(const MatchProgress& progress, HandModel& hand) {
        BE_PROFILE_SCOPE("Match::DealHand");
        Wall wall = MakeWall(_rng, _settings, progress.east);
        const HandStatus begun = hand.Begin(_settings, eastl::move(wall), MakeSeatWinds(progress.east), RoundWindOf(progress.handsPlayed, _settings));
        if (!begun.has_value()) {
            return std::unexpected(MatchError::HandRefused);
        }
        return {};
    }

    MatchStatus Match::Start(const MahjongSettings& settings, uint32_t seed) {
        if (!IsPlayable(settings)) {
            return std::unexpected(MatchError::BadSettings);
        }
        Match next;
        next._settings = settings;
        next._rng.Seed(seed);
        next._progress = MatchProgress{0, EastOf(RollSeatWinds(next._rng))};
        ASSERT(IsSeat(next._progress.east));
        next._scores.fill(settings.startingScore);
        if (const MatchStatus dealt = next.DealHand(next._progress, next._hand); !dealt.has_value()) {
            return dealt;
        }
        next._phase = MatchPhase::InHand;
        *this = eastl::move(next);
        return {};
    }

    MatchStatus Match::Start(const MahjongSettings& settings, uint32_t seed, const FixedStart& state) {
        if (!IsPlayable(settings)) {
            return std::unexpected(MatchError::BadSettings);
        }
        if (state.handsPlayed < 0 || IsMatchOver(state.handsPlayed, settings) || !eastl::all_of(state.scores.begin(), state.scores.end(), IsScoreInBounds)) {
            return std::unexpected(MatchError::BadDeal);
        }
        std::expected<Wall, String> wall = TryBuildFixedWall(state.deal, settings.flowers);
        if (!wall.has_value()) {
            return std::unexpected(MatchError::BadDeal);
        }
        Match next;
        next._settings = settings;
        next._rng.Seed(seed);
        next._progress = MatchProgress{state.handsPlayed, state.deal.east};
        next._scores = state.scores;
        const HandStatus begun = next._hand.Begin(settings, eastl::move(*wall), MakeSeatWinds(state.deal.east), RoundWindOf(state.handsPlayed, settings));
        if (!begun.has_value()) {
            return std::unexpected(MatchError::BadDeal);
        }
        next._phase = MatchPhase::InHand;
        *this = eastl::move(next);
        return {};
    }

    std::expected<HandSettlement, MatchError> Match::EndHand() {
        BE_PROFILE_SCOPE("Match::EndHand");
        if (_phase != MatchPhase::InHand || IsRemote()) {
            return std::unexpected(MatchError::NotInHand);
        }
        if (_hand.GetPhase() != Phase::Finished) {
            return std::unexpected(MatchError::HandNotFinished);
        }
        HandSettlement settlement = SettleHand(_hand);
        if (const MatchStatus applied = ApplySettlement(settlement); !applied.has_value()) {
            return std::unexpected(applied.error());
        }
        return settlement;
    }

    MatchStatus Match::ApplySettlement(const HandSettlement& settlement) {
        if (_phase != MatchPhase::InHand || IsRemote()) {
            return std::unexpected(MatchError::NotInHand);
        }
        const MatchProgress next = NextProgress(_progress, settlement.kind, settlement.winner, _settings);
        const bool over = IsMatchOver(next.handsPlayed, _settings);
        HandModel nextHand;
        if (!over) {
            // Before anything changes, so a refusal leaves the scores, the history and the hand as they were.
            if (const MatchStatus dealt = DealHand(next, nextHand); !dealt.has_value()) {
                return dealt;
            }
        }
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            _scores[seat] += settlement.deltas[seat];
        }
        _history.push_back(settlement);
        _progress = next;
        if (over) {
            _phase = MatchPhase::Finished;
        } else {
            _hand = eastl::move(nextHand);
        }
        return {};
    }

    void Match::ShowRemote(const MahjongSettings& settings, MatchPhase phase, int handsPlayed, Seat east, const SeatScores& scores, HandModel hand) {
        Match next;
        next._settings = settings;
        next._phase = phase;
        next._progress = MatchProgress{handsPlayed, east};
        next._scores = scores;
        next._hand = eastl::move(hand);
        *this = eastl::move(next);
    }

    Array<Seat, kSeatCount> Match::Standings() const {
        Array<Seat, kSeatCount> seats{};
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            seats[seat] = seat;
        }
        // A total order (the seat breaks a tie), so the unstable sort gives one answer.
        eastl::sort(seats.begin(), seats.end(), [this](Seat a, Seat b) { return _scores[a] != _scores[b] ? _scores[a] > _scores[b] : a < b; });
        return seats;
    }

}  // namespace BECore::Mahjong
