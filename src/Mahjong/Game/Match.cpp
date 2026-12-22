#include "Match.h"

#include <EASTL/algorithm.h>
#include <EASTL/sort.h>

namespace BECore::Mahjong {

    namespace {

        /// The most the stakes and the honba of one hand move between seats (`SettleTableMoney`).
        constexpr int64_t kMaxTableMoney = static_cast<int64_t>(kMaxTableStakes + kSeatCount + (kSeatCount - 1) * kMaxHonba) * kMaxRulePoints;
        /// The most a seat's points change in one hand, whatever the rules' payment formula answers: a hand calls `Settle` at most once
        /// per seat (four nagashi, three winners of one tile), a call moves at most `kMaxPayment` between two seats, and tenpai payments are below one call.
        constexpr int64_t kMaxChangeInHand = static_cast<int64_t>(kSeatCount) * (kSeatCount - 1) * kMaxPayment + kMaxTableMoney;
        /// What a seat reaches in `kMaxHandsPerMatch` hands. A replayed drawn hand may pay and is not counted, so the hands of a match
        /// have no bound and the scores are held here.
        constexpr int64_t kMaxMatchScore = kMaxScore + kMaxHandsPerMatch * kMaxChangeInHand;
        static_assert(kMaxMatchScore + kMaxChangeInHand <= std::numeric_limits<int>::max(), "the points of a seat with one hand's change stay in the range of an int");

        [[nodiscard]] constexpr bool IsScoreInBounds(int score) noexcept {
            return score >= -kMaxScore && score <= kMaxScore;
        }

        /// Who has fewer points than the stake of a declaration (`HandModel::Begin` drops the answer under rules with no stake).
        [[nodiscard]] Array<bool, kSeatCount> ShortOfStake(const SeatScores& scores, int stake) noexcept {
            Array<bool, kSeatCount> shortOfStake{};
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                shortOfStake[seat] = scores[seat] < stake;
            }
            return shortOfStake;
        }

        [[nodiscard]] bool IsEastWin(const HandSettlement& settlement, Seat east) noexcept {
            return settlement.kind == ResultKind::Win && (settlement.winner == east || settlement.alsoWon[east]);
        }

    }  // namespace

    MatchProgress NextProgress(MatchProgress progress, const HandSettlement& settlement, const MahjongSettings& settings) noexcept {
        const bool eastWon = IsEastWin(settlement, progress.east);
        const bool drawn = settlement.kind == ResultKind::Drawn;
        if (settings.rules.dealerRepeats) {
            const bool eastStays = eastWon || (drawn && (settlement.draw != DrawnKind::Exhaustive || settlement.waiting[progress.east]));
            if (!eastStays) {
                ++progress.handsPlayed;
                progress.east = NextSeat(progress.east);
            }
            return progress;
        }
        if (drawn && settings.replayDrawnHand) {
            return progress;
        }
        if (!eastWon || kEastRepeatCountsAsHand) {
            ++progress.handsPlayed;
        }
        if (!eastWon) {
            progress.east = NextSeat(progress.east);
        }
        return progress;
    }

    int HandsPerRound(const MahjongSettings& settings) noexcept {
        return settings.rules.dealerRepeats ? kSeatCount : settings.handsPerMatch / kRoundsPerMatch;
    }

    Wind RoundWindOf(int handsPlayed, const MahjongSettings& settings) noexcept {
        const int handsPerRound = HandsPerRound(settings);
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
               (settings.flowers || !settings.rules.flowers) && !(settings.flowers && settings.rules.doraWall);
    }

    MatchStatus Match::DealHand(const MatchProgress& progress, const SeatScores& scores, int honba, int tableStakes, HandModel& hand) {
        BE_PROFILE_SCOPE("Match::DealHand");
        Wall wall = MakeWall(_rng, _settings, progress.east);
        const HandStatus begun = hand.Begin(_settings, eastl::move(wall), MakeSeatWinds(progress.east), RoundWindOf(progress.handsPlayed, _settings),
                                            ShortOfStake(scores, _settings.rules.callingStake), honba, tableStakes);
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
        if (const MatchStatus dealt = next.DealHand(next._progress, next._scores, next._honba, next._tableStakes, next._hand); !dealt.has_value()) {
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
        std::expected<Wall, String> wall = TryBuildFixedWall(state.deal, settings.flowers, WallShapeOf(settings.rules));
        if (!wall.has_value()) {
            return std::unexpected(MatchError::BadDeal);
        }
        Match next;
        next._settings = settings;
        next._rng.Seed(seed);
        next._progress = MatchProgress{state.handsPlayed, state.deal.east};
        next._scores = state.scores;
        const HandStatus begun =
            next._hand.Begin(settings, eastl::move(*wall), MakeSeatWinds(state.deal.east), RoundWindOf(state.handsPlayed, settings), ShortOfStake(state.scores, settings.rules.callingStake));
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
        const MatchProgress next = NextProgress(_progress, settlement, _settings);
        const bool over = IsMatchOver(next.handsPlayed, _settings);
        SeatScores scores = _scores;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            scores[seat] = static_cast<int>(eastl::clamp(int64_t{scores[seat]} + settlement.deltas[seat], -kMaxMatchScore, kMaxMatchScore));
        }
        const int tableStakes = eastl::clamp(settlement.stakesLeft, 0, kMaxTableStakes);
        const bool addsHonba = _settings.rules.honbaPayment > 0 && (settlement.kind == ResultKind::Drawn || IsEastWin(settlement, _progress.east));
        const int honba = addsHonba ? eastl::min(_honba + 1, kMaxHonba) : 0;
        HandModel nextHand;
        if (!over) {
            // Before anything changes, so a refusal leaves the scores, the history and the hand as they were.
            if (const MatchStatus dealt = DealHand(next, scores, honba, tableStakes, nextHand); !dealt.has_value()) {
                return dealt;
            }
        }
        _scores = scores;
        _tableStakes = tableStakes;
        _honba = honba;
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
