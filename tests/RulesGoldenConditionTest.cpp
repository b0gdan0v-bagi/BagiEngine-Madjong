#include <Mahjong/Game/Deal.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Game/ScoreHand.h>
#include <tests/RulesGoldenSupport.h>

// The record of what is legal: at every state of a hand the phase, who acts, who is still asked and `LegalActions` of all four seats,
// and the settlement of a finished hand. `golden/rules/conditions/hands.txt` holds one hash per rule set and seeded hand, `whole.txt`
// the text of a few of them, `positions.txt` the text of the hands laid out here at the places the conditions of a win and of a claim
// decide. The seeded hands are played by the chooser below, which draws from `MahjongRng` and reads no player: a change of the chooser
// changes every hash, so it is written again only while the C++ that scored it still stands.
namespace BECore::Mahjong::Tests {

    using BECore::Tests::At;

    namespace {

        constexpr const char* kRecord = "legal actions";
        constexpr const char* kHandsFile = "conditions/hands.txt";
        constexpr const char* kWholeFile = "conditions/whole.txt";
        constexpr const char* kPositionsFile = "conditions/positions.txt";

        // ----- a state as text -----

        [[nodiscard]] String ActionText(const HandAction& action) {
            switch (action.kind) {
                case ActionKind::Discard:
                    return Format("D{}{}", GoldenTile(action.tile), action.declareCalling ? "*" : "");
                case ActionKind::DeclareWin:
                    return String("W");
                case ActionKind::ConcealedKong:
                    return Format("K{}", GoldenTile(action.tile));
                case ActionKind::UpgradeKong:
                    return Format("U{}", GoldenTile(action.tile));
                case ActionKind::Claim:
                    return Format("{}{}", EnumUtils<ClaimKind>::ToString(action.claim), action.chowFirst.IsValid() ? GoldenTile(action.chowFirst) : StringView(""));
                case ActionKind::Pass:
                    return String("P");
            }
            return String("?");
        }

        [[nodiscard]] String StateText(const HandModel& model) {
            String text = Format("{} cur={} pending=", EnumUtils<Phase>::ToString(model.GetPhase()), model.CurrentSeat());
            const Vector<Seat> pending = model.PendingClaimSeats();
            for (size_t index = 0; index < pending.size(); ++index) {
                AppendFormat(text, "{}{}", index == 0 ? "" : ",", pending[index]);
            }
            text += pending.empty() ? "-" : "";
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                AppendFormat(text, " {}=", seat);
                const Vector<HandAction> actions = model.LegalActions(seat);
                for (size_t index = 0; index < actions.size(); ++index) {
                    AppendFormat(text, "{}{}", index == 0 ? "" : ",", ActionText(actions[index]));
                }
                text += actions.empty() ? "-" : "";
            }
            return text;
        }

        void AppendDeal(String& text, StringView hand, const HandModel& model) {
            AppendFormat(text, "{}.deal east={} round={} limit={}", hand, model.East(), EnumUtils<Wind>::ToString(model.RoundWind()), model.GetSettings().limit);
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                AppendFormat(text, " {}=", seat);
                for (const Tile tile : model.GetHand(seat).concealed) {
                    AppendFormat(text, "{},", GoldenTile(tile));
                }
                for (const Tile tile : model.GetHand(seat).bonus) {
                    AppendFormat(text, "+{}", GoldenTile(tile));
                }
            }
            text += "\n";
        }

        /// The result of a finished hand, what each seat scores and how the points move.
        void AppendEnd(String& text, StringView hand, const HandModel& model) {
            const HandSettlement settlement = SettleHand(model);
            const HandResult result = model.Result().value_or(HandResult{});
            AppendFormat(text, "{}.end {} winner={} tile={} from={} giver={} loose={} last={}", hand, EnumUtils<ResultKind>::ToString(result.kind), result.winner, GoldenTile(result.winningTile),
                         EnumUtils<WinSource>::ToString(result.source), result.from, result.loose ? 1 : 0, result.lastLiveTile ? 1 : 0);
            AppendFormat(text, " scores={},{},{},{} deltas={},{},{},{}\n", settlement.scores[0], settlement.scores[1], settlement.scores[2], settlement.scores[3], settlement.deltas[0],
                         settlement.deltas[1], settlement.deltas[2], settlement.deltas[3]);
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                text += GoldenBreakdownText(Format("{}.s{}", hand, seat), settlement.breakdowns[seat]);
                text += "\n";
            }
        }

        // ----- the chooser -----

        /// This seat never declares its calling hand, so that under rules which ask for it a winning shape is refused again and again.
        constexpr Seat kNeverDeclares = 3;

        [[nodiscard]] bool Chance(MahjongRng& rng, int percent) {
            return rng.Below(100) < static_cast<uint32_t>(percent);
        }

        /// How much a tile of a hand is worth keeping: its copies first, then the neighbours of its suit.
        [[nodiscard]] int Ties(const TileCounts& counts, Tile tile) {
            int ties = 10 * (counts[tile.Id()] - 1);
            if (tile.IsSuit()) {
                ++ties;
                for (int step = -kChowReachRanks; step <= kChowReachRanks; ++step) {
                    const int rank = tile.Rank() + step;
                    if (step != 0 && rank >= 1 && rank <= kRanksPerSuit && counts[tile.Id() + step] > 0) {
                        ties += step == -1 || step == 1 ? 4 : 2;
                    }
                }
            }
            return ties;
        }

        /// The discard of `discards` (not empty) whose tile is tied least to the rest of the hand; `rng` breaks a tie.
        [[nodiscard]] HandAction LeastTied(const PlayerHand& hand, const Vector<HandAction>& discards, MahjongRng& rng) {
            const TileCounts counts = CountTiles(hand.concealed);
            Vector<HandAction> least;
            int lowest = std::numeric_limits<int>::max();
            for (const HandAction& action : discards) {
                const int ties = Ties(counts, action.tile);
                if (ties < lowest) {
                    lowest = ties;
                    least.clear();
                }
                if (ties == lowest) {
                    least.push_back(action);
                }
            }
            return At(least, rng.Below(static_cast<uint32_t>(least.size())));
        }

        /// One of `actions`, the legal actions of `seat`: a win only sometimes, a kong nearly always, claims often (rarely once the
        /// seat has declared), a discard that leaves the hand waiting when there is one, otherwise the least tied tile.
        [[nodiscard]] HandAction Choose(const HandModel& model, Seat seat, const Vector<HandAction>& actions, MahjongRng& rng) {
            const PlayerHand& hand = model.GetHand(seat);
            Vector<HandAction> discards;
            Vector<HandAction> waiting;
            Vector<HandAction> chows;
            for (const HandAction& action : actions) {
                const bool wins = action.kind == ActionKind::DeclareWin || (action.kind == ActionKind::Claim && action.claim == ClaimKind::Mahjong);
                if (wins && Chance(rng, 60)) {
                    return action;
                }
                if ((action.kind == ActionKind::UpgradeKong) || (action.kind == ActionKind::ConcealedKong && Chance(rng, 90))) {
                    return action;
                }
                if (action.kind == ActionKind::Claim && !wins) {
                    if (action.claim == ClaimKind::Chow) {
                        chows.push_back(action);
                    } else if (Chance(rng, hand.callingDeclared ? 20 : 80)) {
                        return action;
                    }
                }
                if (action.kind == ActionKind::Discard) {
                    (action.declareCalling ? waiting : discards).push_back(action);
                }
            }
            if (discards.empty()) {
                if (!chows.empty() && Chance(rng, hand.callingDeclared ? 10 : 70)) {
                    return At(chows, rng.Below(static_cast<uint32_t>(chows.size())));
                }
                return HandAction::MakePass();
            }
            if (!waiting.empty()) {
                HandAction chosen = LeastTied(hand, waiting, rng);
                chosen.declareCalling = seat != kNeverDeclares && Chance(rng, 80);
                return chosen;
            }
            const Tile drawn = model.DrawnTile(seat);
            if (hand.callingDeclared && drawn.IsValid() && Chance(rng, 90)) {
                return HandAction::MakeDiscard(drawn);
            }
            return LeastTied(hand, discards, rng);
        }

        // ----- what a run of hands has met -----

        struct Counters {
            int offered = 0;
            int refusedByDeclaration = 0;
            int refusedByMinimum = 0;
            int chowsListed = 0;
            /// A discard the next seat holds the tiles of a chow for, with no chow listed.
            int chowsMissing = 0;
            int robbingOpened = 0;
            int upgradesWithoutWindow = 0;
        };

        [[nodiscard]] bool MakesWinningShape(const PlayerHand& hand, Tile added) {
            TileCounts counts = CountTiles(hand.concealed);
            if (added.IsValid()) {
                ++counts[added.Id()];
            }
            return IsWinningShape(counts, static_cast<int>(hand.melds.size()));
        }

        [[nodiscard]] bool HoldsChowFor(const PlayerHand& hand, Tile tile) {
            if (!tile.IsSuit()) {
                return false;
            }
            for (int rank = eastl::max(1, tile.Rank() - kChowReachRanks); rank <= eastl::min(kLastChowStartRank, static_cast<int>(tile.Rank())); ++rank) {
                const Array<Tile, kTilesPerSet> members = ChowTiles(Tile{static_cast<uint8_t>(tile.Id() - tile.Rank() + rank)});
                if (eastl::all_of(members.begin(), members.end(), [&](Tile member) { return member == tile || hand.CountConcealed(member) > 0; })) {
                    return true;
                }
            }
            return false;
        }

        /// A seat holds a winning shape: either it is offered the win, or the declaration or the minimum score is why it is not.
        void CountWinningShape(const HandModel& model, Seat seat, bool offered, Counters& counters) {
            const PlayRules& play = model.GetSettings().rules.play;
            if (offered) {
                ++counters.offered;
            } else if (play.callingRequired && !model.GetHand(seat).callingDeclared) {
                ++counters.refusedByDeclaration;
            } else {
                EXPECT_GT(play.minimumScore, 0) << "a winning shape of seat " << seat << " is not offered and no rule says why";
                ++counters.refusedByMinimum;
            }
        }

        [[nodiscard]] bool Lists(const Vector<HandAction>& actions, const HandAction& wanted) {
            return eastl::find(actions.begin(), actions.end(), wanted) != actions.end();
        }

        /// After an accepted upgrade of a pung.
        void CountUpgrade(const HandModel& model, Counters& counters) {
            ++(model.GetPhase() == Phase::RobKong ? counters.robbingOpened : counters.upgradesWithoutWindow);
        }

        /// Applies the chosen action and counts what it opens: the wins on the tile it puts up, the chows, the robbing window.
        void ApplyAndCount(HandModel& model, Seat seat, const HandAction& action, Counters& counters) {
            const bool discards = action.kind == ActionKind::Discard;
            const bool upgrades = action.kind == ActionKind::UpgradeKong;
            const PlayRules play = model.GetSettings().rules.play;
            const Seat next = NextSeat(seat);
            Array<bool, kSeatCount> shapes{};
            bool chowHeld = false;
            if (discards || (upgrades && play.robbingKongAllowed)) {
                for (Seat other = 0; other < kSeatCount; ++other) {
                    shapes[static_cast<size_t>(other)] = other != seat && MakesWinningShape(model.GetHand(other), action.tile);
                }
                chowHeld = discards && HoldsChowFor(model.GetHand(next), action.tile);
            }
            ASSERT_TRUE(model.Apply(seat, action).has_value()) << "seat " << seat << " cannot take " << ActionText(action).c_str();
            if (upgrades) {
                CountUpgrade(model, counters);
            }
            for (Seat other = 0; other < kSeatCount; ++other) {
                if (shapes[static_cast<size_t>(other)]) {
                    CountWinningShape(model, other, Lists(model.LegalActions(other), HandAction::MakeClaim(ClaimKind::Mahjong)), counters);
                }
            }
            if (chowHeld) {
                const Vector<HandAction> actions = model.LegalActions(next);
                const bool listed = eastl::any_of(actions.begin(), actions.end(), [](const HandAction& item) { return item.kind == ActionKind::Claim && item.claim == ClaimKind::Chow; });
                ++(listed ? counters.chowsListed : counters.chowsMissing);
            }
        }

        // ----- the seeded hands -----

        constexpr int kHandsPerSet = 48;
        constexpr uint32_t kFirstWallSeed = 52600;
        constexpr uint32_t kFirstChoiceSeed = 91700;
        /// The last of every so many hands is played under a limit below every score of the classic, so a minimum refuses all its wins.
        constexpr int kLowLimitEvery = 8;
        constexpr int kLowLimit = 20;

        struct WholeHand {
            const char* set;
            int hand;
        };

        /// The hands whose text is stored whole, so that a difference shows its state.
        constexpr Array<WholeHand, 6> kWholeHands = {{{"classic", 0}, {"classic", 1}, {"classic-flowers", 2}, {"no-calling", 3}, {"no-chow", 4}, {"min-60", 5}}};

        [[nodiscard]] bool IsWholeHand(StringView set, int hand) {
            return eastl::any_of(kWholeHands.begin(), kWholeHands.end(), [&](const WholeHand& item) { return item.hand == hand && set == item.set; });
        }

        [[nodiscard]] String HandName(int hand) {
            return Format("h{:02}", hand);
        }

        /// The text of one seeded hand under a rule set: the deal, every state with the action taken there, the settlement.
        [[nodiscard]] String PlaySeededHand(const RulePreset& set, int hand, Counters& counters) {
            const String name = HandName(hand);
            MahjongSettings settings = GoldenSettings(set);
            if (hand % kLowLimitEvery == kLowLimitEvery - 1) {
                settings.limit = kLowLimit;
            }
            const Seat east = static_cast<Seat>(hand % kSeatCount);
            const Wind round = static_cast<Wind>((hand / kSeatCount) % kWindCount);
            MahjongRng wall(kFirstWallSeed + static_cast<uint32_t>(hand));
            MahjongRng choices(kFirstChoiceSeed + static_cast<uint32_t>(hand));
            HandModel model;
            String text;
            if (!model.Begin(settings, MakeWall(wall, settings, east), MakeSeatWinds(east), round).has_value()) {
                ADD_FAILURE() << "the hand does not begin";
                return text;
            }
            AppendDeal(text, name, model);
            for (int step = 0; model.GetPhase() != Phase::Finished; ++step) {
                // Far more than the draws and claims of a wall.
                if (step >= 2000) {
                    ADD_FAILURE() << "the hand does not end";
                    return text;
                }
                const Seat current = model.CurrentSeat();
                if (model.GetPhase() == Phase::Discard && model.DrawnTile(current).IsValid() && MakesWinningShape(model.GetHand(current), Tile{})) {
                    CountWinningShape(model, current, Lists(model.LegalActions(current), HandAction::MakeDeclareWin()), counters);
                }
                Seat actor = current;
                if (model.GetPhase() != Phase::Discard) {
                    const Vector<Seat> pending = model.PendingClaimSeats();
                    actor = At(pending, choices.Below(static_cast<uint32_t>(pending.size())));
                }
                const Vector<HandAction> actions = model.LegalActions(actor);
                if (actions.empty()) {
                    ADD_FAILURE() << "seat " << actor << " has nothing to do";
                    return text;
                }
                const HandAction action = Choose(model, actor, actions, choices);
                AppendFormat(text, "{}.{:03} {} do={}:{}\n", name, step, StateText(model), actor, ActionText(action));
                ApplyAndCount(model, actor, action, counters);
                if (::testing::Test::HasFatalFailure()) {
                    return text;
                }
            }
            AppendEnd(text, name, model);
            return text;
        }

        [[nodiscard]] String HashLine(const char* set, int hand, StringView text) {
            return Format("{}/{} {:016x}", set, HandName(hand), GoldenHash(text));
        }

        /// The lines of a hand's text as `whole.txt` holds them: the rule set before each.
        [[nodiscard]] String WithRuleSet(const char* set, StringView text) {
            String named;
            for (const StringView line : GoldenLinesOf(text)) {
                AppendFormat(named, "{}/{}\n", set, line);
            }
            return named;
        }

        /// The lines of `file` that begin with `prefix`, each with its newline.
        [[nodiscard]] String LinesBeginning(StringView file, StringView prefix) {
            String found;
            for (const StringView line : GoldenLinesOf(file)) {
                if (line.starts_with(prefix)) {
                    AppendFormat(found, "{}\n", line);
                }
            }
            return found;
        }

        // ----- the positions -----

        /// What a position comes to under a rule set: the score the scripted winner settles at, or `kNoWin`.
        struct Under {
            const char* set;
            int score;
        };

        constexpr int kNoWin = 0;

        struct Position {
            const char* name;
            FixedWallSpec spec;
            int limit;
            Vector<GoldenStep> script;
            /// The seat whose win the script tries; `kNoSeat` for a script about no win.
            Seat winner;
            Vector<Under> under;
        };

        /// Four chows to be and a pair; the edge wait on the 3 dots is the only one.
        constexpr const char* kEdgeWait = "1p 2p 4s 5s 6s 7m 8m 9m 2m 3m 4m 5s 5s";
        /// The same wait beside a concealed pung of simples.
        constexpr const char* kEdgeWaitWithPung = "1p 2p 8s 8s 8s 7m 8m 9m 2m 3m 4m 5s 5s";
        constexpr const char* kOrphans = "1p 9p 1s 9s 1m 9m Ew Sw Ww Nw Rd Wd Gd";
        constexpr const char* kPairsOneSuit = "1p 1p 2p 2p 4p 4p 5p 5p 7p 7p 8p 8p 9p";
        constexpr const char* kPairsHonours = "Ew Ew Sw Sw Ww Ww Nw Nw Rd Rd Wd Wd Gd";
        constexpr const char* kPairsMixed = "1p 1p 2p 2p 3s 3s 5s 5s 6m 6m 8m 8m 9m";

        /// Seat 2 holds `hand`; the seats discard `before`, then seat 3 draws and discards `winning`, which seat 2 claims for the win.
        [[nodiscard]] Position ClaimedWin(const char* name, const char* hand, const char* before, const char* winning, int declareAt, int limit, Vector<Under> under) {
            const String live = Format("{} {}", before, winning);
            return {name, GoldenSeats(hand, live.c_str()), limit, GoldenClaimedWin(live.c_str(), declareAt), 2, eastl::move(under)};
        }

        /// East waits on the red dragon; `live` and `script` bring it.
        [[nodiscard]] Position SelfDrawnWin(const char* name, const char* live, Vector<GoldenStep> script, Vector<Under> under) {
            FixedWallSpec spec = GoldenSeats(kGoldenSuits0, live);
            spec.hands[0] = "1p 2p 3p 4s 5s 6s 7m 8m 9m 2m 3m 4m Rd";
            script.push_back({0, HandAction::MakeDeclareWin()});
            return {name, spec, kDefaultLimit, eastl::move(script), 0, eastl::move(under)};
        }

        /// `GoldenUpgradedKong`, then `answer` to the upgrade.
        [[nodiscard]] Position UpgradedKong(const char* name, bool declare, GoldenStep answer, Vector<Under> under) {
            GoldenScript rob = GoldenUpgradedKong(declare);
            rob.steps.push_back(answer);
            return {name, rob.spec, kDefaultLimit, eastl::move(rob.steps), 2, eastl::move(under)};
        }

        [[nodiscard]] const Vector<Position>& Positions() {
            static const Vector<Position> positions = [] {
                const GoldenStep win{2, HandAction::MakeClaim(ClaimKind::Mahjong)};
                const char* const lap = "Rd Wd Gd";
                const char* const twoLaps = "Rd Wd Gd Rd Wd Gd Sw";
                const char* const suitLap = "4m 5m 7m";
                Vector<Position> list;

                // The minimum score: exactly at it, and the nearest score below it.
                list.push_back(ClaimedWin("min-30-exact", kEdgeWait, twoLaps, "3p", kSecondDiscard, kDefaultLimit, {{"classic", 30}, {"min-30", 30}, {"min-30-no-calling", 30}, {"min-60", kNoWin}}));
                list.push_back(ClaimedWin("min-30-under", kEdgeWait, twoLaps, "3p", kSecondDiscard, kLowLimit, {{"classic", 20}, {"min-30", kNoWin}, {"min-30-no-calling", kNoWin}}));
                list.push_back(
                    ClaimedWin("min-60-exact", kEdgeWaitWithPung, lap, "3p", kFirstDiscard, kDefaultLimit, {{"classic", 60}, {"min-60", 60}, {"min-60-no-calling", 60}, {"min-300", kNoWin}}));
                list.push_back(ClaimedWin("min-60-under", kEdgeWait, lap, "3p", kFirstDiscard, kDefaultLimit, {{"classic", 50}, {"min-30", 50}, {"min-60", kNoWin}, {"min-60-no-calling", kNoWin}}));
                list.push_back(ClaimedWin("min-300-exact", kOrphans, suitLap, "1p", kFirstDiscard, 300, {{"classic", 300}, {"min-300", 300}, {"min-300-no-calling", 300}}));
                list.push_back(ClaimedWin("min-300-under", kOrphans, suitLap, "1p", kFirstDiscard, 290, {{"classic", 290}, {"min-300", kNoWin}, {"min-300-no-calling", kNoWin}}));

                // The declaration.
                list.push_back(ClaimedWin("discard-undeclared", kEdgeWait, lap, "3p", kNoDeclaration, kDefaultLimit, {{"classic", kNoWin}, {"no-calling", 30}, {"min-30-no-calling", 30}}));
                list.push_back(ClaimedWin("discard-declared", kEdgeWait, lap, "3p", kFirstDiscard, kDefaultLimit, {{"classic", 50}, {"no-calling", 50}}));
                list.push_back(SelfDrawnWin("draw-undeclared", "Rd", {}, {{"classic", kNoWin}, {"no-calling", 60}, {"min-60-no-calling", 60}}));
                Vector<GoldenStep> declared = GoldenDiscards("Gd Wd Sw Wd", 0);
                list.push_back(SelfDrawnWin("draw-declared", "Gd Wd Sw Wd Rd", eastl::move(declared), {{"classic", 110}, {"no-calling", 110}, {"min-60", 110}, {"min-300", kNoWin}}));

                // A chow: only the next seat, and only under rules that have it.
                FixedWallSpec chow = GoldenSeats("4p 6p 1s 4s 7s 1m 4m 7m 2s 8s Ew Sw Ww", "5p 9m");
                chow.hands[1] = "4p 6p 2s 5s 8s 2m 5m 8m Sw Ww Nw Rd Wd";
                const Tile four = GoldenTileOf("4p");
                const Vector<GoldenStep> chows = {
                    {0, HandAction::MakeDiscard(GoldenTileOf("5p"))}, {2, HandAction::MakeClaim(ClaimKind::Chow, four)}, {1, HandAction::MakeClaim(ClaimKind::Chow, four)}};
                list.push_back({"chow", chow, kDefaultLimit, chows, kNoSeat, {{"classic", kNoWin}, {"no-chow", kNoWin}}});

                // A kong upgrade: robbed, closed to robbing, let go, and with nobody who may rob it.
                list.push_back(UpgradedKong("rob", true, win, {{"classic", 200}, {"no-robbing", kNoWin}, {"no-calling", 200}, {"min-60", 200}, {"min-300", kNoWin}}));
                list.push_back(UpgradedKong("rob-passed", true, {}, {{"classic", kNoWin}, {"no-robbing", kNoWin}}));
                list.push_back(UpgradedKong("rob-undeclared", false, win, {{"classic", kNoWin}, {"no-calling", 100}}));

                // Seven pairs: of one suit, of honours, and of mixed suits, which are no win.
                list.push_back(
                    ClaimedWin("pairs-one-suit", kPairsOneSuit, lap, "9p", kFirstDiscard, kDefaultLimit, {{"classic", 500}, {"no-seven-pairs-one-suit", 360}, {"no-limits", 360}, {"min-300", 500}}));
                list.push_back(ClaimedWin("pairs-honours", kPairsHonours, suitLap, "Gd", kFirstDiscard, kDefaultLimit, {{"classic", 500}, {"no-seven-pairs-honours", 50}, {"min-300", 500}}));
                list.push_back(ClaimedWin("pairs-mixed", kPairsMixed, lap, "9m", kNoDeclaration, kDefaultLimit, {{"classic", kNoWin}, {"no-calling", kNoWin}, {"no-limits", kNoWin}}));
                return list;
            }();
            return positions;
        }

        /// The text of a position under one rule set, and what it came to.
        [[nodiscard]] String PlayPosition(const Position& position, const Under& under, Counters& counters) {
            const String name = Format("{}/{}", position.name, under.set);
            MahjongSettings settings = GoldenSettings(GoldenPreset(under.set));
            settings.limit = position.limit;
            HandModel model;
            String text;
            if (!model.Begin(settings, MakeFixedWall(position.spec, settings.flowers), MakeSeatWinds(0), Wind::East).has_value()) {
                ADD_FAILURE() << name.c_str() << " does not begin";
                return text;
            }
            AppendDeal(text, name, model);
            int step = 0;
            const auto apply = [&](Seat seat, const HandAction& action) {
                const String before = StateText(model);
                const HandStatus status = model.Apply(seat, action);
                if (status && action.kind == ActionKind::UpgradeKong) {
                    CountUpgrade(model, counters);
                }
                AppendFormat(text, "{}.{:02} {} do={}:{}{}{}\n", name, step++, before, seat, ActionText(action),
                             status ? "" : " refused=", status ? StringView("") : EnumUtils<HandError>::ToString(status.error()));
            };
            for (const GoldenStep& item : position.script) {
                if (item.seat != kNoSeat) {
                    apply(item.seat, item.action);
                    continue;
                }
                while (!model.PendingClaimSeats().empty()) {
                    apply(At(model.PendingClaimSeats(), 0), HandAction::MakePass());
                }
            }
            AppendFormat(text, "{}.last {}\n", name, StateText(model));
            const bool won = model.Result().has_value() && model.Result()->kind == ResultKind::Win;
            EXPECT_EQ(won, under.score != kNoWin) << name.c_str() << "\n" << text.c_str();
            if (won) {
                EXPECT_EQ(model.Result()->winner, position.winner) << name.c_str();
                EXPECT_EQ(SettleHand(model).scores[static_cast<size_t>(position.winner)], under.score) << name.c_str() << "\n" << text.c_str();
                AppendEnd(text, name, model);
            }
            return text;
        }

        /// The stored text of a position under a rule set without the case names, so that two rule sets compare.
        [[nodiscard]] String PositionBody(StringView file, const char* position, const char* set) {
            const String name = Format("{}/{}.", position, set);
            String body;
            for (StringView line : GoldenLinesOf(file)) {
                if (line.starts_with(StringView(name))) {
                    line.remove_prefix(name.size());
                    AppendFormat(body, "{}\n", line);
                }
            }
            return body;
        }

        /// Whether a stored record of `set` differs from that of `other`: a seeded hand's hash, or a position both are recorded under.
        [[nodiscard]] bool RecordsDiffer(const char* set, const char* other) {
            const String hands = ReadGoldenRules(kHandsFile);
            for (int hand = 0; hand < kHandsPerSet; ++hand) {
                const auto hash = [&hands, hand](const char* of) {
                    const String line = GoldenLineOfCase(hands, Format("{}/{}", of, HandName(hand)));
                    EXPECT_FALSE(line.empty()) << of << " " << hand;
                    return line.empty() ? String() : String(StringView(line).substr(line.find(' ')));
                };
                if (hash(set) != hash(other)) {
                    return true;
                }
            }
            const String positions = ReadGoldenRules(kPositionsFile);
            return eastl::any_of(Positions().begin(), Positions().end(), [&](const Position& position) {
                const String body = PositionBody(positions, position.name, set);
                const String otherBody = PositionBody(positions, position.name, other);
                return !body.empty() && !otherBody.empty() && body != otherBody;
            });
        }

        class RulesGoldenConditionRecord : public ::testing::TestWithParam<const char*> {};

    }  // namespace

    TEST_P(RulesGoldenConditionRecord, EverySeededHandPlaysAsStored) {
        const char* const set = GetParam();
        const RulePreset& rules = GoldenPreset(set);
        const String hashes = ReadGoldenRules(kHandsFile);
        const String whole = ReadGoldenRules(kWholeFile);
        Counters counters;
        for (int hand = 0; hand < kHandsPerSet; ++hand) {
            const String text = PlaySeededHand(rules, hand, counters);
            ASSERT_FALSE(::testing::Test::HasFatalFailure());
            if (IsWholeHand(set, hand)) {
                const String prefix = Format("{}/{}.", set, HandName(hand));
                ASSERT_TRUE(SameGoldenText(kRecord, set, LinesBeginning(whole, prefix), WithRuleSet(set, text)));
            }
            const String actual = HashLine(set, hand, text);
            ASSERT_TRUE(SameGoldenLine(kRecord, set, Format("hand {}", hand), GoldenLineOfCase(hashes, actual), actual));
        }

        // What the hands met, so that the record holds each condition of these rules.
        const PlayRules& play = rules.rules.play;
        if (play.minimumScore > 0) {
            EXPECT_GT(counters.refusedByMinimum, 0);
        } else {
            EXPECT_GT(counters.offered, 0);
            EXPECT_EQ(counters.refusedByMinimum, 0);
        }
        if (play.callingRequired) {
            EXPECT_GT(counters.refusedByDeclaration, 0);
        } else {
            EXPECT_EQ(counters.refusedByDeclaration, 0);
        }
        if (play.chowAllowed) {
            EXPECT_GT(counters.chowsListed, 0);
            EXPECT_EQ(counters.chowsMissing, 0);
        } else {
            EXPECT_EQ(counters.chowsListed, 0);
            EXPECT_GT(counters.chowsMissing, 0);
        }
        // A robbing window needs a waiting hand and the one tile of it at once: the positions hold that.
        EXPECT_GT(counters.upgradesWithoutWindow, 0);
        if (!play.robbingKongAllowed) {
            EXPECT_EQ(counters.robbingOpened, 0);
        }
    }

    INSTANTIATE_TEST_SUITE_P(RulesGoldenConditionSets, RulesGoldenConditionRecord, ::testing::ValuesIn(kGoldenRuleSets), GoldenSetTestName);

    TEST(RulesGoldenConditionTest, EveryPositionPlaysAsStored) {
        const String file = ReadGoldenRules(kPositionsFile);
        String actual;
        Counters robbing;
        Counters closed;
        for (const Position& position : Positions()) {
            for (const Under& under : position.under) {
                const bool robs = GoldenPreset(under.set).rules.play.robbingKongAllowed;
                const String text = PlayPosition(position, under, robs ? robbing : closed);
                ASSERT_TRUE(SameGoldenText(kRecord, under.set, LinesBeginning(file, Format("{}/{}.", position.name, under.set)), text));
                actual += text;
            }
        }
        EXPECT_TRUE(SameGoldenText(kRecord, "every", file, actual));
        EXPECT_GT(robbing.robbingOpened, 0);
        EXPECT_GT(robbing.upgradesWithoutWindow, 0);
        EXPECT_EQ(closed.robbingOpened, 0);
        EXPECT_GT(closed.upgradesWithoutWindow, 0);
    }

    TEST(RulesGoldenConditionTest, TheProcedureOfARuleSetShowsInItsRecord) {
        struct Pair {
            const char* set;
            const char* other;
        };
        constexpr Array<Pair, 12> kPairs = {{{"no-chow", "classic"},
                                             {"no-robbing", "classic"},
                                             {"no-calling", "classic"},
                                             {"min-30", "classic"},
                                             {"min-60", "classic"},
                                             {"min-300", "classic"},
                                             {"min-30-no-calling", "classic"},
                                             {"min-60-no-calling", "classic"},
                                             {"min-300-no-calling", "classic"},
                                             {"min-30-no-calling", "no-calling"},
                                             {"min-60-no-calling", "no-calling"},
                                             {"min-300-no-calling", "no-calling"}}};
        for (const Pair& pair : kPairs) {
            EXPECT_TRUE(RecordsDiffer(pair.set, pair.other)) << pair.set << " reads as " << pair.other;
        }
    }

    TEST(RulesGoldenConditionTest, DISABLED_WriteSeededHands) {
        String hashes;
        String whole;
        for (const char* const set : kGoldenRuleSets) {
            Counters counters;
            for (int hand = 0; hand < kHandsPerSet; ++hand) {
                const String text = PlaySeededHand(GoldenPreset(set), hand, counters);
                hashes += HashLine(set, hand, text) + "\n";
                if (IsWholeHand(set, hand)) {
                    whole += WithRuleSet(set, text);
                }
            }
        }
        WriteGoldenRules(kHandsFile, hashes);
        WriteGoldenRules(kWholeFile, whole);
    }

    TEST(RulesGoldenConditionTest, DISABLED_WritePositions) {
        String text;
        Counters counters;
        for (const Position& position : Positions()) {
            for (const Under& under : position.under) {
                text += PlayPosition(position, under, counters);
            }
        }
        WriteGoldenRules(kPositionsFile, text);
    }

}  // namespace BECore::Mahjong::Tests
