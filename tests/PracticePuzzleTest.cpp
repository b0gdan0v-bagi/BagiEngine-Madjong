#include <Common/Require.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Table/Hints.h>
#include <Mahjong/Table/PracticePuzzle.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>

/** The positions of the practice mode (`Table/PracticePuzzle.h`): fixed walls for what is refused, seeds for what comes out. */
namespace BECore::Mahjong::Tests {

    namespace {

        using BECore::Tests::Require;

        constexpr uint32_t kSeedsAsked = 30;
        constexpr uint32_t kMatchSeed = 7;

        // 123s 456s, a pung of 5m and two partial chows: one step from ready, and a lonely tile drawn is the clear discard.
        constexpr const char* kClearHand = "1s 2s 3s 4s 5s 6s 2p 3p 6p 7p 5m 5m 5m";
        // Five pairs (1p 6s 7s 8s and the red dragon): a drawn east wind is the clear discard by the count of four sets and a pair.
        constexpr const char* kFivePairs = "1p 1p 8p 6s 6s 7s 7s 8s 8s 9s 7m Rd Rd";

        /// The first hand of a match on the fixed wall of `spec`, East (seat 0) to act.
        Match MatchOn(const FixedWallSpec& spec) {
            Match match;
            EXPECT_TRUE(match.Start(MahjongSettings{}, kMatchSeed, MakeSamplePosition(kSeat0, 0, spec)).has_value());
            return match;
        }

        Vector<DiscardOption> Rated(const TableView& view) {
            return RateDiscards(CountTiles(view.own.concealed), MeldCountOf(view), view);
        }

        /// The advice on `view` is a plain discard that stands clearly apart, so only a filter of its own can refuse the position.
        bool AsksAClearDiscard(const TableView& view) {
            const Optional<Explanation> explained = ExplainAdviceFor(view);
            return explained.has_value() && explained->turn.has_value() && explained->turn->step == TurnStep::Discard && IsClearBest(Rated(view));
        }

        void AppendTiles(String& text, const Vector<Tile>& tiles) {
            for (const Tile tile : tiles) {
                AppendFormat(text, " {}", tile.IsValid() ? ToString(tile) : String("?"));
            }
        }

        /// Every member of a table to show, so that two compare as texts.
        String TableText(const PracticePuzzle& puzzle) {
            const HandState& table = puzzle.table;
            String text = Format("match {} east {} scores {} {} {} {} rules {}/{}/{}", puzzle.handsPlayed, puzzle.east, puzzle.scores[0], puzzle.scores[1], puzzle.scores[2], puzzle.scores[3],
                                 puzzle.settings.handsPerMatch, puzzle.settings.limit, puzzle.settings.startingScore);
            AppendFormat(text, " winds {} {} {} {} round {} east {} phase {} current {}", static_cast<int>(table.seatWinds[0]), static_cast<int>(table.seatWinds[1]),
                         static_cast<int>(table.seatWinds[2]), static_cast<int>(table.seatWinds[3]), static_cast<int>(table.roundWind), table.east, static_cast<int>(table.phase), table.current);
            for (const PlayerHand& hand : table.hands) {
                text += " | hand";
                AppendTiles(text, hand.concealed);
                for (const Meld& meld : hand.melds) {
                    AppendFormat(text, " meld {}/{}/{}/{}/{}", static_cast<int>(meld.kind), meld.concealed, meld.first.IsValid() ? ToString(meld.first) : String("?"), meld.from, meld.fromDiscard);
                }
                text += " bonus";
                AppendTiles(text, hand.bonus);
                AppendFormat(text, " calling {}/{}/{}", hand.callingDeclared, hand.callingAtDiscardCount, hand.discardCount);
            }
            text += " | loose";
            AppendTiles(text, table.loose);
            text += " | live";
            AppendTiles(text, table.live);
            text += " | dead";
            AppendTiles(text, table.dead);
            text += " | pile";
            for (const DiscardEntry& entry : table.discards) {
                AppendFormat(text, " {}@{}", ToString(entry.tile), entry.seat);
            }
            text += " | moves";
            for (const HandMove& move : table.moves) {
                AppendFormat(text, " {}/{}/{}/{}/{}", static_cast<int>(move.kind), move.seat, move.tile.IsValid() ? ToString(move.tile) : String("?"), move.from, move.meld);
            }
            AppendFormat(text, " | drawn {} {} pending {} result {} window {}/{}", table.drawnTile.IsValid() ? ToString(table.drawnTile) : String("?"), table.drawnLoose, table.pendingTile.IsValid(),
                         table.result.has_value(), table.lastWindow.has_value(), table.windowSerial);
            for (int seat = 0; seat < kSeatCount; ++seat) {
                AppendFormat(text, " status {} claim {}", static_cast<int>(table.claimStatus[seat]), table.claims[seat] == ClaimOption{});
            }
            return text;
        }

        bool AllHidden(const Vector<Tile>& tiles) {
            return eastl::all_of(tiles.begin(), tiles.end(), [](Tile tile) { return !tile.IsValid(); });
        }

        /// Nothing the seat of `puzzle` cannot see is in the table to show, and the counts are those of `position`.
        void ExpectMasked(const PracticePuzzle& puzzle, const HandModel& position) {
            const HandState full = position.Capture();
            EXPECT_TRUE(AllHidden(puzzle.table.live) && AllHidden(puzzle.table.loose) && AllHidden(puzzle.table.dead));
            EXPECT_EQ(puzzle.table.live.size(), full.live.size());
            EXPECT_EQ(puzzle.table.loose.size(), full.loose.size());
            EXPECT_EQ(puzzle.table.dead.size(), full.dead.size());
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const PlayerHand& shown = puzzle.table.hands[seat];
                ASSERT_EQ(shown.concealed.size(), full.hands[seat].concealed.size());
                ASSERT_EQ(shown.melds.size(), full.hands[seat].melds.size());
                if (seat == puzzle.view.seat) {
                    EXPECT_TRUE(shown == full.hands[seat]);
                    continue;
                }
                EXPECT_TRUE(AllHidden(shown.concealed)) << "seat " << seat;
                EXPECT_TRUE(shown.bonus == full.hands[seat].bonus);
                for (size_t meld = 0; meld < shown.melds.size(); ++meld) {
                    if (shown.melds[meld].concealed) {
                        EXPECT_FALSE(shown.melds[meld].first.IsValid()) << "seat " << seat;
                    } else {
                        EXPECT_TRUE(shown.melds[meld] == full.hands[seat].melds[meld]) << "seat " << seat;
                    }
                }
            }
        }

        /// What a puzzle from a seed has to be, held against the position it was made from.
        void ExpectSoundPuzzle(const PracticePuzzle& puzzle, const Match& position) {
            const HandModel& hand = position.Hand();
            const std::expected<HandModel, String> restored = HandModel::Restore(hand.Capture());
            ASSERT_TRUE(restored.has_value()) << restored.error().c_str();
            EXPECT_EQ(puzzle.view.seat, hand.CurrentSeat());
            EXPECT_TRUE(puzzle.view == MakeTableView(hand, puzzle.view.seat));
            EXPECT_EQ(puzzle.view.own.concealed.size() % 3, 2u);
            for (const uint8_t seen : puzzle.view.visible) {
                EXPECT_LE(seen, kCopiesPerTile);
            }
            const HandAction answer = puzzle.explained.Action();
            EXPECT_TRUE(Require(AdviceFor(puzzle.view)) == answer);
            EXPECT_EQ(answer.kind, ActionKind::Discard);
            EXPECT_FALSE(answer.declareCalling);
            const Vector<DiscardOption> rated = Rated(puzzle.view);
            EXPECT_TRUE(IsClearBest(rated));
            ASSERT_FALSE(rated.empty());
            EXPECT_EQ(answer.tile, rated.front().tile);
            ExpectMasked(puzzle, hand);
            // The table to show gives the seat the same view, apart from the actions a display model has none of
            TableView shown = MakeTableView(HandModel::ForDisplay(puzzle.table), puzzle.view.seat);
            shown.legal = puzzle.view.legal;
            EXPECT_TRUE(SameTableView(shown, puzzle.view));
            EXPECT_EQ(puzzle.east, position.East());
            EXPECT_EQ(puzzle.handsPlayed, position.HandsPlayed());
            EXPECT_TRUE(puzzle.scores == position.Scores());
        }

        TEST(PracticePuzzle, EverySeedGivesASoundPositionAndAlwaysTheSameOne) {
            Set<String> positions;
            for (uint32_t seed = 1; seed <= kSeedsAsked; ++seed) {
                SCOPED_TRACE(Format("seed {}", seed).c_str());
                Match position;
                const Optional<PracticePuzzle> puzzle = PracticePuzzleFromSeed(seed, &position);
                ASSERT_TRUE(puzzle.has_value());
                ExpectSoundPuzzle(*puzzle, position);
                const Optional<PracticePuzzle> again = PracticePuzzleFromSeed(seed);
                ASSERT_TRUE(again.has_value());
                EXPECT_TRUE(again->view == puzzle->view);
                EXPECT_TRUE(again->explained.Action() == puzzle->explained.Action());
                EXPECT_EQ(TableText(*again), TableText(*puzzle));
                positions.insert(TableText(*puzzle));
            }
            EXPECT_EQ(positions.size(), kSeedsAsked);
        }

        TEST(PracticePuzzle, TheBestIsClearByStepsOrByAWholeKindOfHelpingTiles) {
            const auto rated = [](int bestSteps, int bestTiles, int nextSteps, int nextTiles) { return Vector<DiscardOption>{{T("1p"), bestSteps, bestTiles}, {T("2p"), nextSteps, nextTiles}}; };
            EXPECT_TRUE(IsClearBest(rated(1, 4, 2, 30)));
            EXPECT_TRUE(IsClearBest(rated(1, 10, 1, 6)));
            EXPECT_FALSE(IsClearBest(rated(1, 10, 1, 7)));
            EXPECT_FALSE(IsClearBest(rated(1, 10, 1, 10)));
            EXPECT_FALSE(IsClearBest(Vector<DiscardOption>{{T("1p"), 0, 8}}));
            EXPECT_FALSE(IsClearBest(Vector<DiscardOption>{}));
        }

        TEST(PracticePuzzle, AClearDiscardIsAskedOfTheSeatToActOnly) {
            Match match = MatchOn(SpecOf(kClearHand, "Ww"));
            const Optional<PracticePuzzle> puzzle = MakePracticePuzzle(match, kSeat0);
            ASSERT_TRUE(puzzle.has_value());
            EXPECT_EQ(puzzle->explained.Action().tile, T("Ww"));
            EXPECT_TRUE(puzzle->scores == kSampleScores);
            ExpectMasked(*puzzle, match.Hand());
            EXPECT_FALSE(MakePracticePuzzle(match, kSeat1).has_value());
            EXPECT_FALSE(MakePracticePuzzle(match, kNoSeat).has_value());
            EXPECT_FALSE(MakePracticePuzzle(Match{}, kSeat0).has_value());
        }

        TEST(PracticePuzzle, AClaimWindowIsNotAsked) {
            Match match = MatchOn(SouthWindowSpec("Rd Rd 1s 2s 3s 4s 5s 6s 7m 8m 9m 4p 4p", "Rd"));
            ASSERT_TRUE(match.Hand().Discard(kSeat0, T("Rd")).has_value());
            ASSERT_EQ(match.Hand().GetPhase(), Phase::Claim);
            EXPECT_FALSE(MakePracticePuzzle(match, kSeat0).has_value());
            EXPECT_FALSE(MakePracticePuzzle(match, kSeat1).has_value());
        }

        TEST(PracticePuzzle, ATieIsNotAsked) {
            const Match match = MatchOn(SpecOf("1s 2s 3s 4s 5s 6s 7m 8m 9m 5p 6p Ww Nw", "1p"));
            const TableView view = MakeTableView(match.Hand(), kSeat0);
            const Vector<DiscardOption> rated = Rated(view);
            ASSERT_GE(rated.size(), 2u);
            ASSERT_EQ(rated[0].shanten, rated[1].shanten);
            ASSERT_EQ(rated[0].acceptance, rated[1].acceptance);
            EXPECT_FALSE(MakePracticePuzzle(match, kSeat0).has_value());
        }

        TEST(PracticePuzzle, ADeclaringTurnIsNotAsked) {
            const Match match = MatchOn(SpecOf(kTwoSidedWait, "Ww"));
            const TableView view = MakeTableView(match.Hand(), kSeat0);
            ASSERT_TRUE(IsClearBest(Rated(view)));
            ASSERT_EQ(Require(ExplainAdviceFor(view)).turn->step, TurnStep::Declare);
            EXPECT_FALSE(MakePracticePuzzle(match, kSeat0).has_value());
        }

        TEST(PracticePuzzle, NothingIsAskedAgainstADeclaredHand) {
            FixedWallSpec spec = SpecOf(kRedDragonHand, "9p Ww");
            spec.hands[kSeat1] = kClearHand;
            for (const bool declared : {false, true}) {
                Match match = MatchOn(spec);
                ASSERT_TRUE(match.Hand().Discard(kSeat0, T("9p"), declared).has_value());
                ASSERT_EQ(match.Hand().CurrentSeat(), kSeat1);
                ASSERT_TRUE(AsksAClearDiscard(MakeTableView(match.Hand(), kSeat1)));
                EXPECT_EQ(MakePracticePuzzle(match, kSeat1).has_value(), !declared);
            }
        }

        TEST(PracticePuzzle, AHandNearSevenPairsIsNotAsked) {
            const Match match = MatchOn(SpecOf(kFivePairs, "Ew"));
            ASSERT_TRUE(AsksAClearDiscard(MakeTableView(match.Hand(), kSeat0)));
            EXPECT_FALSE(MakePracticePuzzle(match, kSeat0).has_value());
        }

        /// Seat 1 declares a concealed kong of `kong` behind the back of seat 2, which then draws. The two matches differ only in what
        /// seat 2 cannot see: the kong's tile, the hand of seat 3 and the rest of the wall.
        Match BehindTheBackOfSeat2(const char* kong, const char* seat3, const char* rest) {
            FixedWallSpec spec;
            spec.hands[kSeat0] = "1p 4p 8p 1s 4s 7s 1m 7m 9m Sw Ew Wd Wd";
            spec.hands[kSeat1] = Format("{0} {0} {0} 2p 5p 8p 2s 5s 8s 2m 5m 8m Sw", kong);
            spec.hands[kSeat2] = kClearHand;
            spec.hands[kSeat3] = seat3;
            spec.live = Format("Gd {} Rd {}", kong, rest);
            spec.loose = "9p";
            Match match = MatchOn(spec);
            HandModel& hand = match.Hand();
            EXPECT_TRUE(hand.Discard(kSeat0, T("Gd")).has_value());
            EXPECT_TRUE(hand.DeclareConcealedKong(kSeat1, T(kong)).has_value());
            EXPECT_TRUE(hand.Discard(kSeat1, T("9p")).has_value());
            EXPECT_EQ(hand.CurrentSeat(), kSeat2);
            return match;
        }

        TEST(PracticePuzzle, APositionDoesNotDependOnWhatItsSeatCannotSee) {
            const Match first = BehindTheBackOfSeat2("Ww", "3p 6p 9p 3s 6s 9s 3m 6m 9m Ew Ew Rd Gd", "1m 2m 3m");
            const Match second = BehindTheBackOfSeat2("Nw", "1p 1p 7p 7s 8s 9s 3m 6m 7m Ew Sw Ww Ww", "9s 8m 7p");
            const Optional<PracticePuzzle> a = MakePracticePuzzle(first, kSeat2);
            const Optional<PracticePuzzle> b = MakePracticePuzzle(second, kSeat2);
            ASSERT_TRUE(a.has_value() && b.has_value());
            EXPECT_TRUE(SameTableView(a->view, b->view));
            EXPECT_TRUE(a->explained.Action() == b->explained.Action());
            EXPECT_EQ(TableText(*a), TableText(*b));
            ASSERT_EQ(a->table.hands[kSeat1].melds.size(), 1u);
            EXPECT_TRUE(a->table.hands[kSeat1].melds.front().concealed);
            ExpectMasked(*a, first.Hand());
            ExpectMasked(*b, second.Hand());
        }

    }  // namespace

}  // namespace BECore::Mahjong::Tests
