#include "HandReview.h"

namespace BECore::Mahjong {

    namespace {

        /// The index of the last `Start` of `events`, whose match is the one reviewed.
        size_t LastStart(const Vector<MatchLogEvent>& events) {
            for (size_t index = events.size(); index > 0; --index) {
                if (events[index - 1].kind == MatchLogKind::Start) {
                    return index - 1;
                }
            }
            return 0;
        }

        /// For each event from the last `Start` on, the hand it belongs to: the `Settlement`s since that `Start` that come before it.
        Vector<int> HandOfEach(const Vector<MatchLogEvent>& events, size_t firstEvent) {
            Vector<int> hands(events.size(), 0);
            int hand = 0;
            for (size_t index = firstEvent; index < events.size(); ++index) {
                hands[index] = hand;
                hand += events[index].kind == MatchLogKind::Settlement ? 1 : 0;
            }
            return hands;
        }

        /// Collects the decisions of the people of one hand while the replay passes them.
        class DecisionCollector final : public IReplayWatcher {
        public:
            DecisionCollector(const Vector<int>& handOfEach, size_t firstEvent, int ordinal, HandReview& review)
                : _handOfEach(handOfEach), _firstEvent(firstEvent), _ordinal(ordinal), _review(review) {}

            void BeforeAction(size_t index, const MatchLogEvent& event, const Match& match) override {
                if (index < _firstEvent || _handOfEach[index] != _ordinal || event.by != SeatKind::Person) {
                    return;
                }
                ReviewedDecision decision;
                decision.seat = event.seat;
                decision.eventIndex = index;
                decision.before = MakeTableView(match.Hand(), event.seat);
                decision.taken = event.action;
                decision.explained = ExplainAdviceFor(decision.before);
                decision.note = JudgeMove(decision.before, decision.taken);
                if (CanJudge(decision.before, decision.taken)) {
                    ++_review.tally.moves;
                    _review.tally.agreed += decision.note.has_value() ? 0 : 1;
                }
                _review.decisions.push_back(eastl::move(decision));
            }

        private:
            const Vector<int>& _handOfEach;
            size_t _firstEvent = 0;
            int _ordinal = 0;
            HandReview& _review;
        };

        /// The hand of the last `Action` since `firstEvent`: the last hand the events hold (0 with no action).
        int LastHand(const Vector<MatchLogEvent>& events, const Vector<int>& handOfEach, size_t firstEvent) {
            for (size_t index = events.size(); index > firstEvent; --index) {
                if (events[index - 1].kind == MatchLogKind::Action) {
                    return handOfEach[index - 1];
                }
            }
            return 0;
        }

    }  // namespace

    std::expected<HandReview, ReplayError> BuildHandReview(const Vector<MatchLogEvent>& events, Optional<int> handOrdinal) {
        const size_t firstEvent = LastStart(events);
        const Vector<int> handOfEach = HandOfEach(events, firstEvent);
        HandReview review;
        review.handOrdinal = handOrdinal.value_or(LastHand(events, handOfEach, firstEvent));
        DecisionCollector collector(handOfEach, firstEvent, review.handOrdinal, review);
        Match scratch;
        if (const ReplayStatus replayed = ReplayMatchLog(events, scratch, nullptr, &collector); !replayed) {
            return std::unexpected(replayed.error());
        }
        return review;
    }

}  // namespace BECore::Mahjong
