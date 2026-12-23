#include "MahjongSeatedGame.h"

#include <BECore/Control/ControlParams.h>
#include <Mahjong/MahjongOptions.h>
#include <Mahjong/MahjongStateJson.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/Online/MahjongSeatAnswers.h>
#include <Mahjong/Online/RatingRule.h>

namespace BECore::Mahjong {

    namespace {

        constexpr uint64_t kMixIncrement = 0x9E3779B97F4A7C15ULL;
        constexpr uint64_t kMixFirstMultiplier = 0xBF58476D1CE4E5B9ULL;
        constexpr uint64_t kMixSecondMultiplier = 0x94D049BB133111EBULL;
        constexpr int kMixFirstShift = 30;
        constexpr int kMixSecondShift = 27;
        constexpr int kMixLastShift = 31;
        constexpr int kHalfSeedBits = 32;

        std::unexpected<ControlError> Fail(StringView code, String message) {
            return std::unexpected(MakeControlError(code, std::move(message)));
        }

        std::unexpected<ControlError> InvalidSeat(int seat) {
            return Fail(SeatedGameErrors::kInvalidSeat, Format("seat {} is out of range", seat));
        }

        /// The 64-bit seed of the room as the 32-bit seed of a match.
        uint32_t FoldSeed(uint64_t seed) noexcept {
            return static_cast<uint32_t>((seed ^ (seed >> kHalfSeedBits)) & std::numeric_limits<uint32_t>::max());
        }

    }  // namespace

    uint32_t MixSeed(uint32_t seed, uint64_t version) noexcept {
        // splitmix64 over both numbers: the same on every platform
        uint64_t z = (static_cast<uint64_t>(seed) << kHalfSeedBits) ^ version;
        z += kMixIncrement;
        z = (z ^ (z >> kMixFirstShift)) * kMixFirstMultiplier;
        z = (z ^ (z >> kMixSecondShift)) * kMixSecondMultiplier;
        z ^= z >> kMixLastShift;
        return FoldSeed(z);
    }

    SeatedGameInfo MahjongSeatedGame::Info() {
        // Every member sees these options of the host in the lobby, before the start
        return SeatedGameInfo{String(kSeatedGameName), kSeatCount, {String(kHandsOptionKey), String(kLevelOptionKey), String(kHintsAllowedKey), String(kRulesCodeKey)}};
    }

    int MahjongSeatedGame::GetSeatCount() const {
        return kSeatCount;
    }

    MahjongSeatedGame::SeatMoves MahjongSeatedGame::MovesOf(Seat seat) const {
        SeatMoves moves;
        if (!IsSeat(seat)) {
            return moves;
        }
        switch (PhaseOfMatch(_match)) {
            case SessionPhase::Playing:
                moves.hand = _match.Hand().LegalActions(seat);
                break;
            case SessionPhase::HandOver:
                moves.nextHand = !_ready[static_cast<size_t>(seat)];
                break;
            case SessionPhase::MatchOver:
                break;
        }
        return moves;
    }

    bool MahjongSeatedGame::AllReadyBut(Seat seat) const {
        for (Seat other = 0; other < kSeatCount; ++other) {
            if (other != seat && !_ready[static_cast<size_t>(other)]) {
                return false;
            }
        }
        return true;
    }

    std::expected<void, ControlError> MahjongSeatedGame::Start(uint64_t seed, JsonView options) {
        ComputerLevel level = kDefaultLevel;
        if (const std::expected<void, ControlError> read = ReadLevelOption(options, level); !read) {
            return read;
        }
        bool hintsAllowed = false;
        if (FindParam(options, kHintsAllowedKey)) {
            const Optional<bool> flag = GetParamBool(options, kHintsAllowedKey);
            if (!flag) {
                return InvalidParams(Format("'{}' has to be true or false", kHintsAllowedKey));
            }
            hintsAllowed = *flag;
        }

        MahjongSettings settings;
        if (const std::expected<void, ControlError> read = ReadRulesOption(options, kRulesOptionKey, kRulesOptionKey, settings); !read) {
            return read;
        }
        if (!IsPlayedInRooms(RulesNameOf(settings))) {
            return InvalidParams(Format("'{}': a room does not play the rules preset '{}'", kRulesOptionKey, RulesNameOf(settings)));
        }
        // After the rules, which say how many hands a match of each length has
        if (const std::expected<void, ControlError> read = ReadHandsOption(options, kHandsOptionKey, kHandsOptionKey, settings.rules, settings.handsPerMatch); !read) {
            return read;
        }
        // The lobby has shown this number to everyone as the rules of the room: one that names other rules must not be played
        if (FindParam(options, kRulesCodeKey)) {
            const Optional<int64_t> code = GetParamInt(options, kRulesCodeKey);
            const Optional<int> played = RulesCodeOf(RulesNameOf(settings));
            if (!code || !played || *code != *played) {
                return InvalidParams(Format("'{}' has to be the code of the rules preset '{}', or absent", kRulesCodeKey, RulesNameOf(settings)));
            }
        }

        // Every option is read and checked: from here on a failure of the match leaves the previous one in place.
        Match match;
        const uint32_t matchSeed = FoldSeed(seed);
        // The settings are playable, so a refusal here is a fault of the server and not of the client's options.
        if (const MatchStatus started = match.Start(settings, matchSeed); !started) {
            return Fail(ControlErrors::kInternalError, Format("the match did not start: {}", EnumUtils<MatchError>::ToString(started.error())));
        }
        _match = std::move(match);
        _level = level;
        _hintsAllowed = hintsAllowed;
        _matchSeed = matchSeed;
        _ready = {};
        _computers = {};
        _computerPlayed = {};
        ++_version;
        return {};
    }

    std::expected<UniquePtr<SeatedView>, ControlError> MahjongSeatedGame::GetSeatView(int seat) const {
        if (!IsSeat(seat)) {
            return InvalidSeat(seat);
        }
        String document;
        if (_match.GetPhase() == MatchPhase::NotStarted) {
            document = "{}";
        } else {
            const OnlineViewParts online{_ready, kOnlineViewFormat, _hintsAllowed};
            StateJsonContext context{_match};
            context.phase = PhaseOfMatch(_match);
            context.version = _version;
            context.viewSeat = seat;
            context.online = &online;
            JsonWriter writer(document);
            WriteTableState(writer, context, MakeTableView(_match.Hand(), seat));
        }
        return UniquePtr<SeatedView>(MakeUnique<MahjongSeatView>(std::move(document)));
    }

    std::expected<UniquePtr<SeatedActions>, ControlError> MahjongSeatedGame::GetSeatActions(int seat) const {
        if (!IsSeat(seat)) {
            return InvalidSeat(seat);
        }
        const SeatMoves moves = MovesOf(seat);
        auto actions = MakeUnique<SeatedActionList<MahjongSeatAction>>();
        for (const HandAction& action : moves.hand) {
            MahjongSeatAction entry;
            entry.hand = action;
            actions->Add(std::move(entry));
        }
        if (moves.nextHand) {
            MahjongSeatAction entry;
            entry.nextHand = true;
            actions->Add(std::move(entry));
        }
        return UniquePtr<SeatedActions>(std::move(actions));
    }

    std::expected<UniquePtr<SeatedOutcome>, ControlError> MahjongSeatedGame::PerformSeatAction(int seat, JsonView action) {
        if (!IsSeat(seat)) {
            return InvalidSeat(seat);
        }
        const std::expected<ControlAction, ControlError> parsed = ActionFromJson(action);
        if (!parsed) {
            return std::unexpected(parsed.error());
        }
        const SeatMoves moves = MovesOf(seat);
        if (moves.Empty()) {
            return Fail(SeatedGameErrors::kNotYourTurn, Format("it is not the turn of seat {}", seat));
        }

        auto outcome = MakeUnique<MahjongSeatOutcome>();
        if (parsed->nextHand) {
            if (!moves.nextHand) {
                return Fail(AppControlErrors::kIllegalAction, "next_hand is possible only when the hand is over");
            }
            if (AllReadyBut(seat)) {
                const std::expected<HandSettlement, MatchError> settled = _match.EndHand();
                if (!settled) {
                    return Fail(AppControlErrors::kIllegalAction, Format("the hand cannot be settled: {}", EnumUtils<MatchError>::ToString(settled.error())));
                }
                _ready = {};
                // The flags of the last hand outlive the match: the rule reads them when it is settled
                if (_match.GetPhase() != MatchPhase::Finished) {
                    _computerPlayed = {};
                }
                for (Optional<ComputerPlayer>& player : _computers) {
                    if (player) {
                        player->StartHand();
                    }
                }
                outcome->settlement = *settled;
            } else {
                _ready[static_cast<size_t>(seat)] = true;
            }
        } else {
            if (eastl::find(moves.hand.begin(), moves.hand.end(), parsed->hand) == moves.hand.end()) {
                return Fail(AppControlErrors::kIllegalAction, "the action is not among the legal actions now (see the actions of the seat)");
            }
            if (const HandStatus done = _match.Hand().Apply(seat, parsed->hand); !done) {
                return Fail(AppControlErrors::kIllegalAction, Format("the action was refused: {}", EnumUtils<HandError>::ToString(done.error())));
            }
        }
        ++_version;
        outcome->nextHand = parsed->nextHand;
        // A pass says nothing: it would tell which seat could claim.
        if (!parsed->nextHand && parsed->hand.kind != ActionKind::Pass) {
            outcome->applied = parsed->hand;
        }
        outcome->phase = PhaseOfMatch(_match);
        outcome->version = _version;
        return UniquePtr<SeatedOutcome>(std::move(outcome));
    }

    bool MahjongSeatedGame::ChooseComputerAction(int seat, JsonWriter& action) const {
        const SeatMoves moves = MovesOf(seat);
        if (moves.Empty()) {
            return false;
        }
        if (moves.nextHand) {
            WriteNextHandAction(action);
            return true;
        }
        Optional<ComputerPlayer>& player = _computers[static_cast<size_t>(seat)];
        if (!player) {
            if (_computerProfile != nullptr) {
                player.emplace(SeatSeed(_matchSeed, seat), *_computerProfile);
            } else {
                player.emplace(SeatSeed(_matchSeed, seat), _level);
            }
        }
        // The player is kept for what it remembers of the hand; its rng follows the state alone
        player->Reseed(SeatSeed(MixSeed(_matchSeed, _version), seat));
        const Optional<HandAction> chosen = player->Decide(_match.Hand(), seat);
        if (!chosen) {
            return false;
        }
        _computerPlayed[static_cast<size_t>(seat)] = true;
        WriteAction(action, *chosen);
        return true;
    }

    PlanDecision::State MahjongSeatedGame::PlanDecisionOf(Seat seat) const noexcept {
        if (!IsSeat(seat)) {
            return PlanDecision::State::Unread;
        }
        const Optional<ComputerPlayer>& player = _computers[static_cast<size_t>(seat)];
        return player ? player->PlanDecisionState() : PlanDecision::State::Unread;
    }

    bool MahjongSeatedGame::IsFinished() const {
        return _match.GetPhase() == MatchPhase::Finished;
    }

    bool MahjongSeatedGame::WriteMatchResult(JsonWriter& result) const {
        if (_match.GetPhase() == MatchPhase::NotStarted) {
            return false;
        }
        RatingMatchResult facts;
        facts.rules = String(RulesNameOf(_match.GetSettings()));
        facts.hands = _match.HandsTotal();
        facts.level = LevelNumber(_level);
        facts.decided = IsFinished();
        facts.scores = _match.Scores();
        facts.computerPlayed = _computerPlayed;
        // Over the last score table only the ready check is missing, so who leaves before it changes nothing. Settled on a copy: the
        // match itself stays where its seats see it
        if (PhaseOfMatch(_match) == SessionPhase::HandOver) {
            Match settled = _match;
            if (settled.EndHand() && settled.GetPhase() == MatchPhase::Finished) {
                facts.decided = true;
                facts.scores = settled.Scores();
            }
        }
        WriteRatingMatchResult(result, facts);
        return true;
    }

    uint64_t MahjongSeatedGame::GetStateVersion() const {
        return _version;
    }

}  // namespace BECore::Mahjong
