#include "ScoreTable.h"

namespace BECore::Mahjong {

    ScoreScope ScoreScopeOf(ScoreGroup group) noexcept {
        switch (group) {
            case ScoreGroup::Winner:
            case ScoreGroup::Suits:
            case ScoreGroup::Circumstances:
                return ScoreScope::Hand;
            case ScoreGroup::SetPoints:
            case ScoreGroup::SetDoubles:
                return ScoreScope::Set;
            case ScoreGroup::Pair:
                return ScoreScope::Pair;
            case ScoreGroup::BonusPoints:
            case ScoreGroup::BonusDoubles:
                return ScoreScope::Bonus;
            case ScoreGroup::Shape:
                return ScoreScope::Shape;
        }
        return ScoreScope::Hand;
    }

    bool IsWinnerGroup(ScoreGroup group) noexcept {
        return group == ScoreGroup::Winner || group == ScoreGroup::Shape || group == ScoreGroup::Circumstances;
    }

    bool OffersTileSource(ScoreGroup group, ScoreTileSource source) noexcept {
        const ScoreScope scope = ScoreScopeOf(group);
        switch (source) {
            case ScoreTileSource::None:
            case ScoreTileSource::Winning:
                return true;
            case ScoreTileSource::Set:
                return scope == ScoreScope::Set;
            case ScoreTileSource::Tile:
                return scope == ScoreScope::Pair || scope == ScoreScope::Bonus;
            case ScoreTileSource::Pair:
                return scope == ScoreScope::Shape;
        }
        return false;
    }

}  // namespace BECore::Mahjong
