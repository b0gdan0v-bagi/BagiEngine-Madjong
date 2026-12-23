#pragma once

#include <Mahjong/Arena/ArenaProfileFile.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/ComputerNet.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Game/OwnDraws.h>

namespace BECore::Mahjong::Arena {

    /// One knob of `LevelProfile` the arena can set from a text: the member's name, where it lives and its largest value (the smallest
    /// is always 0). **The one place to add a knob for an experiment:** a new field of `LevelProfile` needs a row here and a larger
    /// `kProfileFieldCount`; the build stops in ArenaPlayer.cpp until it has.
    struct ProfileKnob {
        StringView name;
        /// Exactly one of the two members is set: the field is an `int` percent, or a `bool`.
        int LevelProfile::* percent = nullptr;
        bool LevelProfile::* flag = nullptr;
        int maxValue = kPercentBase;
    };

    /// One row of `kProfileKnobs` per knob: every field of `LevelProfile` but `rating`.
    inline constexpr size_t kProfileFieldCount = 45;

    inline constexpr Array<ProfileKnob, kProfileFieldCount> kProfileKnobs{{
        {"skipAcceptancePercent", &LevelProfile::skipAcceptancePercent, nullptr, kPercentBase},
        {"skipDeclarationPercent", &LevelProfile::skipDeclarationPercent, nullptr, kPercentBase},
        {"skipClaimPercent", &LevelProfile::skipClaimPercent, nullptr, kPercentBase},
        {"takeValueClaimsAtEqualShanten", nullptr, &LevelProfile::takeValueClaimsAtEqualShanten, 1},
        {"searchWorlds", &LevelProfile::searchWorlds, nullptr, kSearchMaxWorlds},
        {"searchCandidates", &LevelProfile::searchCandidates, nullptr, kSearchMaxCandidates},
        {"searchMargin", &LevelProfile::searchMargin, nullptr, kSearchMaxMargin},
        {"planSearchWorlds", &LevelProfile::planSearchWorlds, nullptr, kSearchMaxWorlds},
        {"planSearchDealWorlds", &LevelProfile::planSearchDealWorlds, nullptr, kSearchMaxWorlds},
        {"planSearchFade", &LevelProfile::planSearchFade, nullptr, kPercentBase},
        {"planSearchKeepChanged", &LevelProfile::planSearchKeepChanged, nullptr, kPercentBase},
        {"planSearchPungs", nullptr, &LevelProfile::planSearchPungs, 1},
        {"ownDrawsDepth", &LevelProfile::ownDrawsDepth, nullptr, kOwnDrawsMaxDepth},
        {"ownDrawsPickWait", nullptr, &LevelProfile::ownDrawsPickWait, 1},
        {"ownDrawsDiscardWins", nullptr, &LevelProfile::ownDrawsDiscardWins, 1},
        {"ownDrawsClaimDepth", &LevelProfile::ownDrawsClaimDepth, nullptr, kOwnDrawsMaxDepth},
        {"ownDrawsDeclareDepth", &LevelProfile::ownDrawsDeclareDepth, nullptr, kOwnDrawsMaxDepth},
        {"readDanger", nullptr, &LevelProfile::readDanger, 1},
        {"waitingKongByPoints", nullptr, &LevelProfile::waitingKongByPoints, 1},
        {"waitsReachMinimum", nullptr, &LevelProfile::waitsReachMinimum, 1},
        {"yakuPlay", nullptr, &LevelProfile::yakuPlay, 1},
        {"foldShanten", &LevelProfile::foldShanten, nullptr, kFoldShantenMax},
        {"weighted", nullptr, &LevelProfile::weighted, 1},
        {"wShanten", &LevelProfile::wShanten, nullptr, kWeightMax},
        {"wAcceptance", &LevelProfile::wAcceptance, nullptr, kWeightMax},
        {"wKeep", &LevelProfile::wKeep, nullptr, kWeightMax},
        {"wSafe", &LevelProfile::wSafe, nullptr, kWeightMax},
        {"wClaimRank", &LevelProfile::wClaimRank, nullptr, kWeightMax},
        {"wClaimValue", &LevelProfile::wClaimValue, nullptr, kWeightMax},
        {"wClaimMargin", &LevelProfile::wClaimMargin, nullptr, kWeightMax},
        {"wClaimWall", &LevelProfile::wClaimWall, nullptr, kWeightMax},
        {"wValueDiscard", &LevelProfile::wValueDiscard, nullptr, kWeightMax},
        {"wValueClaim", &LevelProfile::wValueClaim, nullptr, kWeightMax},
        {"weightedValueDepth", &LevelProfile::weightedValueDepth, nullptr, kOwnDrawsMaxDepth},
        {"handPlan", &LevelProfile::handPlan, nullptr, kHandPlanMax},
        {"planFromDiscard", &LevelProfile::planFromDiscard, nullptr, kPlanFromDiscardMax},
        {"planByHand", nullptr, &LevelProfile::planByHand, 1},
        {"planMemory", nullptr, &LevelProfile::planMemory, 1},
        {"planLeaveFrom", &LevelProfile::planLeaveFrom, nullptr, kPlanFromDiscardMax},
        {"planLeaveAbove", &LevelProfile::planLeaveAbove, nullptr, kPlanLeaveAboveMax},
        {"planDecideGap", &LevelProfile::planDecideGap, nullptr, kPlanDecideGapMax},
        {"planDecideFrom", &LevelProfile::planDecideFrom, nullptr, kPlanFromDiscardMax},
        {"planDecideUnlessLifted", nullptr, &LevelProfile::planDecideUnlessLifted, 1},
        {"planWorthMin", &LevelProfile::planWorthMin, nullptr, kPlanWorthMinMax},
        {"classicNet", nullptr, &LevelProfile::classicNet, 1},
    }};

    /// The knobs already set, by their index in `kProfileKnobs`.
    using KnobsSet = Array<bool, kProfileFieldCount>;

    /// Sets the knob `name` of `profile` to the number `value`, for a spec and for a profile file alike. An unknown name, a knob
    /// already in `set` and a value that is no whole number in the knob's range are an error text, and nothing changes.
    [[nodiscard]] Optional<String> SetProfileKnob(StringView name, StringView value, LevelProfile& profile, KnobsSet& set);

    /// What stands between the level and the path of a player of a profile file, `<level>@<path>.xml`.
    inline constexpr char kProfileFileMarker = '@';

    /// How the spec of a player of the levels before the scale of even steps begins: `old1`..`old7` (`kOldProfiles`).
    inline constexpr StringView kOldPlayerPrefix = "old";

    /// How the spec of a player of a trained network begins; the path of its file runs to the end of the spec.
    inline constexpr StringView kNetPlayerPrefix = "net:";

    /// How the spec of a player of the network's search begins: `netsearch:<base>:<rollouts>:<worlds>:<candidates>:<margin>:<path>`. The
    /// path runs to the end of the spec (no comma after it: `--focus` splits on commas).
    inline constexpr StringView kNetSearchPrefix = "netsearch:";

    /// Who proposes the candidates of a `netsearch` player and is its baseline: `Normal`, the search of the game over Normal's
    /// choosers (`BeginTurnSearch` / `BeginClaimSearch` with the three knobs), or `Net`, the network's own best action and its next
    /// best ones (`RankByNet`).
    enum class NetSearchBase : uint8_t { Normal, Net };

    /// What a `netsearch:` spec says (`docs/bot-arena.md`, "The search with the network's rollouts (arena only)"). The knobs are
    /// within their bounds: `1..kSearchMaxWorlds` worlds, `kSearchMinCandidates..kSearchMaxCandidates` candidates, a margin of
    /// `0..kSearchMaxMargin` (tenths of a standard error).
    struct NetSearch {
        NetSearchBase base = NetSearchBase::Net;
        /// Whether the rollouts are played by `net` (else by Normal's choosers; never with `base` `Normal`).
        bool netRollouts = true;
        int worlds = 0;
        int candidates = 0;
        int margin = 0;
        /// The network of the spec's file, shared by the copies of the player.
        IntrusivePtr<const ComputerNet> net;
    };

    /// What an arena-only player knows beyond a computer player's view (`ArenaOracle.h`). `None` is every ordinary player.
    CORE_ENUM(OracleKind, uint8_t, None, Acceptance, Hands, WholeHand, Defence)

    /// Who sits on a seat: the random "seek win" chooser, a computer player of `profile`, a trained network, or an oracle (plays through
    /// `ChooseOracle`, on the Normal profile with the spec's knobs), or a search with a network's rollouts (`netSearch`). `name` is the
    /// spec it was made from, what a report prints.
    struct ArenaPlayer {
        bool random = false;
        OracleKind oracle = OracleKind::None;
        LevelProfile profile = kNormalProfile;
        String name = "normal";
        /// The rating of a player of a profile file, which `profile.rating` points into: held here, so every copy keeps it alive.
        IntrusivePtr<const ArenaRating> rating;
        /// The network that chooses for this player (`ChooseByNet`), whose `profile` is then never asked; shared by its copies.
        IntrusivePtr<const ComputerNet> net;
        /// A `netsearch:` player: with `base` `Normal` its `profile` holds the search knobs and plays through `ComputerPlayer`, with
        /// `base` `Net` it plays through `ChooseNetSearch` (`ArenaNetSearch.h`) and its `profile` is never asked.
        Optional<NetSearch> netSearch;
    };

    /// The grammar is `ArenaUsage()` and `docs/bot-arena.md`. A bad spec is an error text that names the part that is wrong; nothing
    /// is thrown. A player with `LevelProfile::classicNet` on has to be level 8 as it stands: under the classic rules nothing else of
    /// its profile would be read, so a run would not measure what its spec says.
    [[nodiscard]] std::expected<ArenaPlayer, String> ParseArenaPlayer(StringView spec);

    [[nodiscard]] inline const String& PlayerName(const ArenaPlayer& player) noexcept {
        return player.name;
    }

    /**
     * @brief The random seats' choice, and the "seek win" player of the tests (`Choose(actions, Mode::SeekWin, rng)` of
     *        `tests/HandTestSupport.h` is this function), so the arena plays the hands of `ComputerStrengthTest`.
     *
     * A win when it can; else one of the declaring discards, kongs and claims, picked by `rng`; else any listed action. `actions` must
     * not be empty.
     */
    [[nodiscard]] HandAction ChooseSeekWin(const Vector<HandAction>& actions, MahjongRng& rng);

}  // namespace BECore::Mahjong::Arena
