#pragma once

#include <Mahjong/Arena/ArenaPlayer.h>
#include <Mahjong/Game/ComputerSearch.h>

/**
 * The player `netsearch:` (`docs/bot-arena.md`, "The search with the network's rollouts"): the search of the game with a trained
 * network in the place of Normal's choosers. **It exists only here**: no level, `ComputerPlayer` or `TableSession` can make it
 * (`SearchRun::UseRolloutNet` is set by the arena alone), and the network it reads is the one the player's spec names.
 */
namespace BECore::Mahjong::Arena {

    /// Why `player` cannot play a hand under `settings`, if it cannot: a `netsearch` player plays the classic rules only, which the
    /// network was trained under. Empty for every other player and for the classic rules.
    [[nodiscard]] Optional<String> NetSearchRulesRefusal(const ArenaPlayer& player, const MahjongSettings& settings);

    /**
     * @brief The action of a `base=net` player (`NetSearchBase::Net`) of `spec`: the network's own best action is the baseline, its best
     *        `candidates` actions the candidates, each played in `worlds` sampled worlds with the rollouts of `spec`, and a candidate
     *        replaces the baseline only beyond `margin`.
     *
     * A decision with one legal action or a win listed (a self-draw, or a mahjong claim) is the network's answer at once and draws
     * nothing, as the search of the game never looks at them; every other decision draws exactly one number from `rng` (the base seed
     * of its worlds). The worlds go through `worlds` (null: one by one); the answer is the same either way. Always an element of the
     * view's `legal`. `spec.net` is set.
     */
    [[nodiscard]] HandAction ChooseNetSearch(const TableView& view, const NetSearch& spec, MahjongRng& rng, const WorldLoop* worlds);

}  // namespace BECore::Mahjong::Arena
