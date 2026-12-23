#include "ArenaPlayer.h"

#include <Mahjong/Game/ComputerSearch.h>
#include <Mahjong/ToolsCommon/CliNumbers.h>

namespace BECore::Mahjong::Arena {

    namespace {

        // The binding below names every field, so it stops compiling when a field of `LevelProfile` has no row in `kProfileKnobs`.
        // `rating` is the one field with no row: it is no knob (no number a text could set).
        constexpr bool ProfileHasKnownFields() {
            [[maybe_unused]] const auto& [skipAcceptance, skipDeclaration, skipClaim, takeValue, searchWorlds, searchCandidates, searchMargin, planSearchWorlds, planSearchDealWorlds, planSearchFade,
                                          planSearchKeepChanged, planSearchPungs, ownDrawsDepth, ownDrawsPickWait, ownDrawsDiscardWins, ownDrawsClaimDepth, ownDrawsDeclareDepth, readDanger,
                                          waitingKongByPoints, waitsReachMinimum, yakuPlay, foldShanten, weighted, wShanten, wAcceptance, wKeep, wSafe, wClaimRank, wClaimValue, wClaimMargin,
                                          wClaimWall, wValueDiscard, wValueClaim, weightedValueDepth, handPlan, planFromDiscard, planByHand, planMemory, planLeaveFrom, planLeaveAbove, planDecideGap,
                                          planDecideFrom, planDecideUnlessLifted, planWorthMin, classicNet, rating] = kNormalProfile;
            return true;
        }
        static_assert(ProfileHasKnownFields());

        const ProfileKnob* FindKnob(StringView name) {
            for (const ProfileKnob& knob : kProfileKnobs) {
                if (name == knob.name) {
                    return &knob;
                }
            }
            return nullptr;
        }

        String KnobNamesText() {
            String names;
            for (const ProfileKnob& knob : kProfileKnobs) {
                names += names.empty() ? "" : ", ";
                names.append(knob.name.data(), knob.name.size());
            }
            return names;
        }

        String LevelAndRandomNamesText() {
            return Format("a level {}..{}, normal (Normal, no level of the scale), easy or old1..old{} (the levels before the scale) or random", kMinLevel, kMaxLevel, kOldProfileCount);
        }

        struct OracleSpec {
            StringView name;
            OracleKind kind;
        };
        constexpr Array<OracleSpec, 4> kOracleSpecs{{
            {"oracle-acceptance", OracleKind::Acceptance},
            {"oracle-hands", OracleKind::Hands},
            {"oracle-whole", OracleKind::WholeHand},
            {"oracle-defence", OracleKind::Defence},
        }};
        constexpr StringView kOracleHeadPrefix = "oracle-";
        constexpr StringView kOracleNamesText = "oracle-acceptance, oracle-hands, oracle-whole, oracle-defence";

        /// The knobs of the search: `oracle-acceptance` plays no search, so a spec that sets one is refused.
        constexpr Array<StringView, 3> kSearchKnobNames = {{"searchWorlds", "searchCandidates", "searchMargin"}};

        /// What the names of the plan search's knobs start with: no oracle takes one.
        constexpr StringView kPlanSearchKnobPrefix = "planSearch";

        /// The oracles that are a search player: their profile starts from the shipped search budget.
        bool IsSearchOracle(OracleKind kind) {
            return kind == OracleKind::Hands || kind == OracleKind::WholeHand;
        }

        const OracleSpec* FindOracle(StringView head) {
            for (const OracleSpec& oracle : kOracleSpecs) {
                if (head == oracle.name) {
                    return &oracle;
                }
            }
            return nullptr;
        }

        /// Why the player of `spec` is refused for keeping the network, if it is: it has to be level 8 as it stands.
        Optional<String> RefusalOfNetKnob(StringView spec, const LevelProfile& profile) {
            if (!profile.classicNet || profile == kLevel8Profile) {
                return std::nullopt;
            }
            return Format("\"{}\": a player with classicNet on (level 8 has it) is the network under the classic rules, where nothing else of its profile is read, so it has to be "
                          "level 8 as it stands; a player of other knobs sets classicNet=0 (as 8:classicNet=0)",
                          spec);
        }

        /// The parts of a `netsearch:` spec before its path, in the order they are written.
        constexpr Array<StringView, 5> kNetSearchParts = {{"base", "rollouts", "worlds", "candidates", "margin"}};

        /// `value` as the whole number of the part `part` of `spec`, within `low..high`.
        std::expected<int, String> NetSearchNumber(StringView spec, StringView part, StringView value, int low, int high) {
            const Optional<int> number = Tools::ParseWhole<int>(value);
            if (!number.has_value()) {
                return std::unexpected(Format("\"{}\": the {} \"{}\" is no whole number", spec, part, value));
            }
            if (*number < low || *number > high) {
                return std::unexpected(Format("\"{}\": the {} {} is outside {}..{}", spec, part, value, low, high));
            }
            return *number;
        }

        /// The player of `netsearch:<base>:<rollouts>:<worlds>:<candidates>:<margin>:<path>`.
        std::expected<ArenaPlayer, String> ParseNetSearchPlayer(StringView spec) {
            StringView rest = spec.substr(kNetSearchPrefix.size());
            Array<StringView, kNetSearchParts.size()> fields;
            for (size_t i = 0; i < fields.size(); ++i) {
                const size_t colon = rest.find(':');
                if (colon == StringView::npos) {
                    return std::unexpected(Format("\"{}\": a netsearch player is netsearch:<base>:<rollouts>:<worlds>:<candidates>:<margin>:<path>, and the {} is missing", spec,
                                                  i + 1 < fields.size() ? kNetSearchParts[i + 1] : StringView("path")));
                }
                fields[i] = rest.substr(0, colon);
                rest = rest.substr(colon + 1);
            }
            NetSearch search;
            if (fields[0] == "net") {
                search.base = NetSearchBase::Net;
            } else if (fields[0] == "normal") {
                search.base = NetSearchBase::Normal;
            } else {
                return std::unexpected(Format("\"{}\": the base \"{}\" is neither net (the network proposes and is the baseline) nor normal (Normal's search proposes)", spec, fields[0]));
            }
            if (fields[1] == "net") {
                search.netRollouts = true;
            } else if (fields[1] == "normal") {
                search.netRollouts = false;
            } else {
                return std::unexpected(Format("\"{}\": the rollouts \"{}\" is neither net nor normal (who plays the hands out)", spec, fields[1]));
            }
            if (search.base == NetSearchBase::Normal && !search.netRollouts) {
                return std::unexpected(
                    Format("\"{}\": normal:normal is the plain search over Normal (a level with the knobs searchWorlds, searchCandidates and searchMargin, as normal:searchWorlds=2), "
                           "not a netsearch player",
                           spec));
            }
            std::expected<int, String> worlds = NetSearchNumber(spec, kNetSearchParts[2], fields[2], 1, kSearchMaxWorlds);
            std::expected<int, String> candidates = worlds ? NetSearchNumber(spec, kNetSearchParts[3], fields[3], kSearchMinCandidates, kSearchMaxCandidates) : worlds;
            std::expected<int, String> margin = candidates ? NetSearchNumber(spec, kNetSearchParts[4], fields[4], 0, kSearchMaxMargin) : candidates;
            if (!margin.has_value()) {
                return std::unexpected(!worlds ? worlds.error() : (!candidates ? candidates.error() : margin.error()));
            }
            search.worlds = *worlds;
            search.candidates = *candidates;
            search.margin = *margin;
            if (rest.empty()) {
                return std::unexpected(Format("\"{}\": the path of the network file is missing (it runs to the end of the spec)", spec));
            }
            std::expected<IntrusivePtr<const ComputerNet>, String> net = ComputerNet::Read(rest);
            if (!net.has_value()) {
                return std::unexpected(Format("the network of \"{}\": {}", spec, net.error()));
            }
            search.net = eastl::move(*net);
            ArenaPlayer player;
            player.name = Format("{}", spec);
            if (search.base == NetSearchBase::Normal) {
                player.profile.searchWorlds = search.worlds;
                player.profile.searchCandidates = search.candidates;
                player.profile.searchMargin = search.margin;
            }
            player.netSearch = eastl::move(search);
            return player;
        }

        /// One `name=value` of a spec.
        Optional<String> ApplyKnob(StringView part, LevelProfile& profile, KnobsSet& set) {
            const size_t equals = part.find('=');
            if (equals == StringView::npos) {
                return Format("\"{}\" is no knob=value (a knob is set as name=number)", part);
            }
            return SetProfileKnob(part.substr(0, equals), part.substr(equals + 1), profile, set);
        }

        /// The profile a head of a spec names: a level of the scale, `normal` (Normal, which is none of them), `easy` or `old<N>` (a
        /// level before the scale, `kOldProfiles`); null for any other text.
        const LevelProfile* ProfileOfHead(StringView head) {
            if (const Optional<ComputerLevel> level = TryParseLevel(head)) {
                return &ProfileOf(*level);
            }
            if (head == "normal") {
                return &kNormalProfile;
            }
            if (head == "easy") {
                return kOldProfiles[0];
            }
            if (head.starts_with(kOldPlayerPrefix) && head.size() == kOldPlayerPrefix.size() + 1) {
                const int number = head.back() - '0';
                if (number >= 1 && number <= kOldProfileCount) {
                    return kOldProfiles[number - 1];
                }
            }
            return nullptr;
        }

        /// The player of `<level>@<path>.xml`; `marker` is the place of the first `@` of `spec`, so the path may hold more of them.
        std::expected<ArenaPlayer, String> ParseFilePlayer(StringView spec, size_t marker) {
            const LevelProfile* const base = ProfileOfHead(spec.substr(0, marker));
            if (base == nullptr) {
                return std::unexpected(Format("\"{}\": a profile file goes over a level {}..{}, normal, easy or old1..old{}, as <level>@<path>{} with the knobs written in the file; \"{}\" is none",
                                              spec, kMinLevel, kMaxLevel, kOldProfileCount, kProfileFileExtension, spec.substr(0, marker)));
            }
            const StringView path = spec.substr(marker + 1);
            if (!path.ends_with(kProfileFileExtension)) {
                return std::unexpected(
                    Format("\"{}\": the path after the '{}' runs to the end of the spec and ends in {} (knobs are written in the file)", spec, kProfileFileMarker, kProfileFileExtension));
            }
            std::expected<ArenaProfile, String> file = ReadArenaProfile(path, *base);
            if (!file.has_value()) {
                return std::unexpected(file.error());
            }
            ArenaPlayer player;
            player.name = Format("{}", spec);
            player.profile = file->profile;
            player.rating = eastl::move(file->rating);
            if (const Optional<String> refusal = RefusalOfNetKnob(spec, player.profile)) {
                return std::unexpected(*refusal);
            }
            return player;
        }

    }  // namespace

    Optional<String> SetProfileKnob(StringView name, StringView value, LevelProfile& profile, KnobsSet& set) {
        const ProfileKnob* const knob = FindKnob(name);
        if (knob == nullptr) {
            return Format("unknown knob \"{}\" (the knobs are {})", name, KnobNamesText());
        }
        const size_t index = static_cast<size_t>(knob - kProfileKnobs.data());
        if (set[index]) {
            return Format("knob \"{}\" is set twice", name);
        }
        const Optional<int> number = Tools::ParseWhole<int>(value);
        if (!number.has_value()) {
            return Format("the value \"{}\" of \"{}\" is no whole number", value, name);
        }
        if (*number < 0 || *number > knob->maxValue) {
            return Format("the value {} of \"{}\" is outside 0..{}", value, name, knob->maxValue);
        }
        set[index] = true;
        if (knob->percent != nullptr) {
            profile.*(knob->percent) = *number;
        } else {
            profile.*(knob->flag) = *number != 0;
        }
        return std::nullopt;
    }

    std::expected<ArenaPlayer, String> ParseArenaPlayer(StringView spec) {
        if (spec.empty()) {
            return std::unexpected(Format("empty player spec (use {}, or a level with knobs: easy:skipClaimPercent=20)", LevelAndRandomNamesText()));
        }
        if (spec.starts_with(kNetPlayerPrefix)) {
            std::expected<IntrusivePtr<const ComputerNet>, String> net = ComputerNet::Read(spec.substr(kNetPlayerPrefix.size()));
            if (!net.has_value()) {
                return std::unexpected(Format("the network of \"{}\": {}", spec, net.error()));
            }
            ArenaPlayer player;
            player.name = Format("{}", spec);
            player.net = eastl::move(*net);
            return player;
        }
        if (spec.starts_with(kNetSearchPrefix)) {
            return ParseNetSearchPlayer(spec);
        }
        if (const size_t marker = spec.find(kProfileFileMarker); marker != StringView::npos) {
            return ParseFilePlayer(spec, marker);
        }
        const size_t colon = spec.find(':');
        const StringView head = spec.substr(0, colon);
        ArenaPlayer player;
        player.name = Format("{}", spec);
        if (head == "random") {
            if (colon != StringView::npos) {
                return std::unexpected(Format("\"random\" takes no knobs: \"{}\"", spec));
            }
            player.random = true;
            player.profile = kNormalProfile;
            return player;
        }
        if (head.starts_with(kOracleHeadPrefix)) {
            const OracleSpec* const oracle = FindOracle(head);
            if (oracle == nullptr) {
                return std::unexpected(Format("unknown oracle \"{}\" in \"{}\" (the oracles are {})", head, spec, kOracleNamesText));
            }
            player.oracle = oracle->kind;
            player.profile = kNormalProfile;
            if (IsSearchOracle(player.oracle)) {
                player.profile.searchWorlds = kSearchWorlds;
                player.profile.searchCandidates = kSearchCandidates;
                player.profile.searchMargin = kSearchMargin;
            }
        } else {
            const LevelProfile* const base = ProfileOfHead(head);
            if (base == nullptr) {
                return std::unexpected(Format("unknown player \"{}\" in \"{}\" (use {}, all lowercase, or an oracle: {})", head, spec, LevelAndRandomNamesText(), kOracleNamesText));
            }
            player.profile = *base;
        }
        if (colon == StringView::npos) {
            return player;
        }
        const StringView knobs = spec.substr(colon + 1);
        if (knobs.empty()) {
            return std::unexpected(Format("no knobs after the colon in \"{}\"", spec));
        }
        KnobsSet seen{};
        size_t begin = 0;
        while (begin <= knobs.size()) {
            const size_t comma = knobs.find(',', begin);
            const size_t end = comma == StringView::npos ? knobs.size() : comma;
            if (const Optional<String> error = ApplyKnob(knobs.substr(begin, end - begin), player.profile, seen)) {
                return std::unexpected(*error);
            }
            begin = end + 1;
        }
        if (player.oracle == OracleKind::Acceptance) {
            for (const StringView searchKnob : kSearchKnobNames) {
                const ProfileKnob* const knob = FindKnob(searchKnob);
                if (knob != nullptr && seen[static_cast<size_t>(knob - kProfileKnobs.data())]) {
                    return std::unexpected(Format("\"{}\": oracle-acceptance plays no search, so \"{}\" would do nothing there (the search oracles are oracle-hands and "
                                                  "oracle-whole)",
                                                  spec, searchKnob));
                }
            }
        }
        if (player.oracle != OracleKind::None) {
            for (const ProfileKnob& knob : kProfileKnobs) {
                if (knob.name.starts_with(kPlanSearchKnobPrefix) && seen[static_cast<size_t>(&knob - kProfileKnobs.data())]) {
                    return std::unexpected(Format("\"{}\": an oracle plays no plan search (its runs take no true worlds), so \"{}\" is refused there", spec, knob.name));
                }
            }
        }
        if (IsSearchOracle(player.oracle) && (player.profile.searchWorlds < 1 || player.profile.searchCandidates < kSearchMinCandidates)) {
            return std::unexpected(Format("\"{}\" would be plain Normal: a search oracle needs searchWorlds of at least 1 and searchCandidates of at least {}", spec, kSearchMinCandidates));
        }
        if (const Optional<String> refusal = RefusalOfNetKnob(spec, player.profile)) {
            return std::unexpected(*refusal);
        }
        return player;
    }

    HandAction ChooseSeekWin(const Vector<HandAction>& actions, MahjongRng& rng) {
        Vector<HandAction> wanted;
        for (const HandAction& action : actions) {
            const bool wins = action.kind == ActionKind::DeclareWin || (action.kind == ActionKind::Claim && action.claim == ClaimKind::Mahjong);
            if (wins) {
                return action;
            }
            const bool declares = action.kind == ActionKind::Discard && action.declareCalling;
            const bool buildsSet = action.kind == ActionKind::Claim || action.kind == ActionKind::ConcealedKong || action.kind == ActionKind::UpgradeKong;
            if (declares || buildsSet) {
                wanted.push_back(action);
            }
        }
        const Vector<HandAction>& from = wanted.empty() ? actions : wanted;
        return from[rng.Below(static_cast<uint32_t>(from.size()))];
    }

}  // namespace BECore::Mahjong::Arena
