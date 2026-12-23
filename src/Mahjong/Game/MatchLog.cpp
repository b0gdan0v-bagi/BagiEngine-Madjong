#include "MatchLog.h"

namespace BECore::Mahjong {

    namespace {

        bool SameSettings(const MahjongSettings& a, const MahjongSettings& b) noexcept {
            return a.handsPerMatch == b.handsPerMatch && a.flowers == b.flowers && a.replayDrawnHand == b.replayDrawnHand && a.limit == b.limit && a.startingScore == b.startingScore &&
                   a.rules == b.rules && a.rulesName == b.rulesName;
        }

        /// What replays of a settlement: the outcome and the money, not the breakdowns.
        bool SameSettlement(const HandSettlement& a, const HandSettlement& b) noexcept {
            return a.kind == b.kind && a.winner == b.winner && a.alsoWon == b.alsoWon && a.draw == b.draw && a.east == b.east && a.roundWind == b.roundWind && a.scores == b.scores &&
                   a.deltas == b.deltas && a.stakesLeft == b.stakesLeft;
        }

        ReplayError At(size_t index, ReplayProblem problem) noexcept {
            return ReplayError{index, problem};
        }

    }  // namespace

    MatchLogEvent MakeHandEvent(const Match& match) {
        MatchLogEvent event;
        event.kind = MatchLogKind::Hand;
        event.number = match.HandsPlayed();
        event.east = match.East();
        event.roundWind = match.RoundWind();
        event.winds = match.Winds();
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const PlayerHand& hand = match.Hand().GetHand(seat);
            event.concealed[static_cast<size_t>(seat)] = hand.concealed;
            event.bonus[static_cast<size_t>(seat)] = hand.bonus;
        }
        return event;
    }

    MatchLogEvent MakeEndEvent(const Match& match) {
        MatchLogEvent event;
        event.kind = MatchLogKind::End;
        event.scores = match.Scores();
        event.standings = match.Standings();
        return event;
    }

    bool MatchLogEvent::operator==(const MatchLogEvent& other) const {
        if (kind != other.kind) {
            return false;
        }
        switch (kind) {
            case MatchLogKind::Start:
                return seed == other.seed && SameSettings(settings, other.settings) && seats == other.seats && levels == other.levels && origin == other.origin && state == other.state;
            case MatchLogKind::Hand:
                return number == other.number && east == other.east && roundWind == other.roundWind && winds == other.winds && concealed == other.concealed && bonus == other.bonus;
            case MatchLogKind::Action:
                return seat == other.seat && by == other.by && action == other.action;
            case MatchLogKind::Settlement:
                return SameSettlement(settlement, other.settlement);
            case MatchLogKind::End:
                return scores == other.scores && standings == other.standings;
        }
        return false;
    }

    bool IsDecisionOfASettledWindow(const Match& match, const HandAction& action) {
        if (action.kind != ActionKind::Claim && action.kind != ActionKind::Pass) {
            return false;
        }
        if (match.GetPhase() != MatchPhase::InHand) {
            return true;
        }
        const Phase phase = match.Hand().GetPhase();
        return phase != Phase::Claim && phase != Phase::RobKong;
    }

    ReplayStatus ReplayMatchLog(Span<const MatchLogEvent> events, Match& match, IMatchLogSink* echo, IReplayWatcher* watcher) {
        if (events.empty() || events.front().kind != MatchLogKind::Start) {
            return std::unexpected(At(0, ReplayProblem::NoStart));
        }
        // An older log holds the decisions of seats that a window now settles without asking: skip them after the deciding one.
        bool windowJustSettled = false;
        for (size_t index = 0; index < events.size(); ++index) {
            const MatchLogEvent& event = events[index];
            switch (event.kind) {
                case MatchLogKind::Start:
                    if (const MatchStatus started = event.state ? match.Start(event.settings, event.seed, *event.state) : match.Start(event.settings, event.seed); !started) {
                        return std::unexpected(At(index, started.error() == MatchError::BadDeal ? ReplayProblem::BadState : ReplayProblem::BadSettings));
                    }
                    if (echo != nullptr) {
                        echo->OnEvent(event);
                        echo->OnEvent(MakeHandEvent(match));
                    }
                    break;
                case MatchLogKind::Hand:
                    if (match.GetPhase() != MatchPhase::InHand) {
                        return std::unexpected(At(index, ReplayProblem::NoStart));
                    }
                    if (!(event == MakeHandEvent(match))) {
                        return std::unexpected(At(index, ReplayProblem::HandMismatch));
                    }
                    break;
                case MatchLogKind::Action: {
                    if (windowJustSettled && IsDecisionOfASettledWindow(match, event.action)) {
                        break;
                    }
                    if (watcher != nullptr && match.GetPhase() == MatchPhase::InHand) {
                        watcher->BeforeAction(index, event, match);
                    }
                    if (match.GetPhase() != MatchPhase::InHand || !match.Hand().Apply(event.seat, event.action)) {
                        return std::unexpected(At(index, ReplayProblem::ActionRefused));
                    }
                    windowJustSettled = IsDecisionOfASettledWindow(match, event.action);
                    if (echo != nullptr) {
                        echo->OnEvent(event);
                    }
                    break;
                }
                case MatchLogKind::Settlement: {
                    const std::expected<HandSettlement, MatchError> settled = match.EndHand();
                    if (!settled) {
                        return std::unexpected(At(index, ReplayProblem::SettlementRefused));
                    }
                    if (!SameSettlement(*settled, event.settlement)) {
                        return std::unexpected(At(index, ReplayProblem::SettlementMismatch));
                    }
                    if (echo != nullptr) {
                        MatchLogEvent settlement;
                        settlement.kind = MatchLogKind::Settlement;
                        settlement.settlement = *settled;
                        echo->OnEvent(settlement);
                        echo->OnEvent(match.GetPhase() == MatchPhase::InHand ? MakeHandEvent(match) : MakeEndEvent(match));
                    }
                    break;
                }
                case MatchLogKind::End:
                    if (match.GetPhase() != MatchPhase::Finished || match.Scores() != event.scores || match.Standings() != event.standings) {
                        return std::unexpected(At(index, ReplayProblem::EndMismatch));
                    }
                    break;
            }
        }
        return {};
    }

}  // namespace BECore::Mahjong
