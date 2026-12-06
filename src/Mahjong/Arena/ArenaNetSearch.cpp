#include "ArenaNetSearch.h"

#include <Mahjong/Arena/ArenaHand.h>
#include <Mahjong/Game/ComputerTurn.h>

namespace BECore::Mahjong::Arena {

    Optional<String> NetSearchRulesRefusal(const ArenaPlayer& player, const MahjongSettings& settings) {
        if (!player.netSearch.has_value() || settings.rules == ClassicRules()) {
            return std::nullopt;
        }
        return Format("{} plays only the classic rules, which its network was trained under; these are {}", player.name, RulesNameOf(settings));
    }

    HandAction ChooseNetSearch(const TableView& view, const NetSearch& spec, MahjongRng& rng, const WorldLoop* worlds) {
        ASSERT(spec.net != nullptr && !view.legal.empty());
        const bool win = FindAction(view, ActionKind::DeclareWin) != nullptr || FindMahjong(view) != nullptr;
        if (win || static_cast<int>(view.legal.size()) < kSearchMinCandidates) {
            return ChooseByNet(view, *spec.net);
        }
        Vector<HandAction> candidates = RankByNet(view, *spec.net);
        candidates.resize(eastl::min(candidates.size(), static_cast<size_t>(spec.candidates)));
        Optional<SearchRun> run = BeginSearchOver(view, eastl::move(candidates), rng.Below(kSearchBaseSeedRange), spec.worlds, spec.margin);
        ASSERT(run.has_value(), "a search over the network's best actions did not begin");
        if (!run.has_value()) {
            return ChooseByNet(view, *spec.net);
        }
        if (spec.netRollouts) {
            [[maybe_unused]] const bool taken = run->UseRolloutNet(spec.net);
            ASSERT(taken, "a run did not take its network of rollouts");
        }
        return PlayRun(*run, worlds);
    }

}  // namespace BECore::Mahjong::Arena
