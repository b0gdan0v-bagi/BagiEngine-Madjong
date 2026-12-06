#include "ArenaTester.h"

#include <EASTL/sort.h>
#include <Mahjong/Game/ComputerPlayer.h>

namespace BECore::Mahjong::Arena {

    namespace {

        constexpr uint32_t kFnvBasis = 2166136261U;
        constexpr uint32_t kFnvPrime = 16777619U;
        constexpr int kByteBits = 8;
        constexpr int kBytesPerNumber = 4;
        constexpr uint32_t kByteMask = 0xFFU;

        void MixByte(uint32_t& hash, uint32_t byte) {
            hash ^= byte;
            hash *= kFnvPrime;
        }

        void MixNumber(uint32_t& hash, uint32_t number) {
            for (int byte = 0; byte < kBytesPerNumber; ++byte) {
                MixByte(hash, (number >> (byte * kByteBits)) & kByteMask);
            }
        }

        bool IsBefore(const TesterDifference& a, const TesterDifference& b) {
            return a.hand != b.hand ? a.hand < b.hand : a.actionIndex < b.actionIndex;
        }

    }  // namespace

    TesterPhase TesterPhaseOf(Phase phase) noexcept {
        return phase == Phase::Discard ? TesterPhase::DiscardTurn : TesterPhase::ClaimWindow;
    }

    TesterChoice AnalyzeTesterDecision(const TableView& view, const HandAction& logged, const ArenaPlayer& bot, uint32_t seed) {
        ASSERT(!bot.random);
        ASSERT(bot.oracle == OracleKind::None);
        ASSERT(!bot.netSearch.has_value());
        TesterChoice choice;
        choice.phase = TesterPhaseOf(view.phase);
        if (view.legal.size() < 2 || bot.random) {
            choice.forced = true;
            return choice;
        }
        choice.chosen = bot.net ? ChooseByNet(view, *bot.net) : ComputerPlayer(seed, bot.profile).Choose(view);
        choice.equal = choice.chosen == logged;
        return choice;
    }

    uint32_t DecisionSeed(StringView logName, int hand, int actionIndex) {
        uint32_t hash = kFnvBasis;
        for (const char letter : logName) {
            MixByte(hash, static_cast<uint8_t>(letter));
        }
        MixNumber(hash, static_cast<uint32_t>(hand));
        MixNumber(hash, static_cast<uint32_t>(actionIndex));
        return hash;
    }

    String ValidateTesterBots(const Vector<ArenaPlayer>& bots) {
        if (bots.empty()) {
            return "no bot to compare the people with";
        }
        for (const ArenaPlayer& bot : bots) {
            if (bot.random) {
                return Format("{} is no bot to compare with: the random seats do not look at the table", bot.name.c_str());
            }
            if (bot.oracle != OracleKind::None) {
                return Format("{} is no bot to compare with: an oracle needs the real hand, a log position is a view", bot.name.c_str());
            }
            if (bot.netSearch.has_value()) {
                return Format("{} is no bot to compare with: the search with a network's rollouts is the arena's, and a log position is asked of a fresh player at once", bot.name.c_str());
            }
            if (bot.profile.planMemory || bot.profile.planDecideGap != 0 || bot.profile.planDecideFrom != 0 || bot.profile.planSearchWorlds != 0) {
                return Format("{} is no bot to compare with: it remembers the hand (planMemory, planDecideGap, planDecideFrom, planSearchWorlds), and a log position is asked of a fresh player",
                              bot.name.c_str());
            }
        }
        return {};
    }

    std::expected<TesterMatch, String> AnalyzeTesterMatch(StringView logName, const Vector<MatchLogEvent>& events, const Vector<ArenaPlayer>& bots) {
        const std::expected<Vector<Analyzer::LogPosition>, String> positions = Analyzer::PositionsOfPersons(events);
        if (!positions.has_value()) {
            return std::unexpected(Format("{}: {}", logName, positions.error().c_str()));
        }
        TesterMatch match;
        match.bots.resize(bots.size());
        for (const Analyzer::LogPosition& position : *positions) {
            const uint32_t seed = DecisionSeed(logName, position.hand, position.actionIndex);
            for (size_t bot = 0; bot < bots.size(); ++bot) {
                const TesterChoice choice = AnalyzeTesterDecision(position.view, position.logged, bots[bot], seed);
                if (choice.forced) {
                    continue;
                }
                PhaseCount& count = match.bots[bot][static_cast<size_t>(choice.phase)];
                ++count.decisions;
                count.equal += choice.equal ? 1 : 0;
                if (bot == 0 && !choice.equal) {
                    match.differences.push_back({String(logName.data(), logName.size()), position.hand, position.actionIndex, position.seat, position.logged, choice.chosen});
                }
            }
        }
        eastl::sort(match.differences.begin(), match.differences.end(), IsBefore);
        return match;
    }

    TesterResult MergeTesterMatches(const Vector<ArenaPlayer>& bots, const Vector<TesterMatch>& matches) {
        TesterResult result;
        result.matches = static_cast<int>(matches.size());
        for (size_t bot = 0; bot < bots.size(); ++bot) {
            BotAgreement agreement;
            agreement.player = bots[bot];
            Array<Vector<double>, kTesterRowCount> shares;
            for (const TesterMatch& match : matches) {
                if (bot >= match.bots.size()) {
                    continue;
                }
                PhaseCount both;
                for (size_t phase = 0; phase < kTesterPhaseCount; ++phase) {
                    const PhaseCount& count = match.bots[bot][phase];
                    both.decisions += count.decisions;
                    both.equal += count.equal;
                    agreement.decisions[phase] += count.decisions;
                    agreement.equal[phase] += count.equal;
                    if (count.decisions > 0) {
                        shares[phase].push_back(kPercent * static_cast<double>(count.equal) / static_cast<double>(count.decisions));
                    }
                }
                agreement.decisions[kTesterBothRow] += both.decisions;
                agreement.equal[kTesterBothRow] += both.equal;
                if (both.decisions > 0) {
                    shares[kTesterBothRow].push_back(kPercent * static_cast<double>(both.equal) / static_cast<double>(both.decisions));
                }
            }
            for (size_t row = 0; row < kTesterRowCount; ++row) {
                agreement.share[row] = MeanCi(shares[row]);
            }
            result.bots.push_back(eastl::move(agreement));
        }
        for (const TesterMatch& match : matches) {
            result.differences.insert(result.differences.end(), match.differences.begin(), match.differences.end());
        }
        return result;
    }

}  // namespace BECore::Mahjong::Arena
