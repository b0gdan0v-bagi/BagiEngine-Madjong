#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/HandModel.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kPungTiles = 3;
        constexpr int kKongTiles = 4;
        constexpr uint32_t kFirstRngSeed = 1;
        constexpr uint32_t kRngSeeds = 5;

        int VisibleTotal(const TableView& view) {
            int total = 0;
            for (const uint8_t copies : view.visible) {
                total += copies;
            }
            return total;
        }

        int Visible(const TableView& view, const char* tile) {
            return view.visible[T(tile).Id()];
        }

        String ViewText(const TableView& view) {
            String text =
                Format("seat {} phase {} current {} pending {} winds {}/{}", view.seat, Name(view.phase), view.currentSeat, ToString(view.pendingTile), Name(view.seatWind), Name(view.roundWind));
            text += " own";
            for (const Tile tile : view.own.concealed) {
                AppendFormat(text, " {}", ToString(tile));
            }
            for (const Meld& meld : view.own.melds) {
                AppendFormat(text, " | meld {} {} {}", Name(meld.kind), ToString(meld.first), meld.concealed);
            }
            AppendFormat(text, " bonus {} calling {}/{}/{}", view.own.bonus.size(), view.own.callingDeclared, view.own.callingAtDiscardCount, view.own.discardCount);
            for (const PublicSeat& seat : view.seats) {
                text += " || open";
                for (const Meld& meld : seat.openMelds) {
                    AppendFormat(text, " {}{}", Name(meld.kind), ToString(meld.first));
                }
                for (const Tile tile : seat.bonus) {
                    AppendFormat(text, " bonus:{}", ToString(tile));
                }
                AppendFormat(text, " ck {} bonus {} disc {} calling {}", seat.concealedKongs, seat.bonusCount, seat.discardCount, seat.callingDeclared);
                text += " discarded";
                for (const uint8_t copies : seat.discardedKinds) {
                    AppendFormat(text, " {}", copies);
                }
                text += " passed";
                for (const uint8_t copies : seat.passedKinds) {
                    AppendFormat(text, " {}", copies);
                }
            }
            text += " visible";
            for (const uint8_t copies : view.visible) {
                AppendFormat(text, " {}", copies);
            }
            AppendFormat(text, " live {} legal", view.liveCount);
            for (const HandAction& action : view.legal) {
                AppendFormat(text, " {}:{}{}", Name(action.kind), ToString(action.tile), action.declareCalling);
            }
            return text;
        }

        /// Seat 1 laid a flower (replaced by the loose 9m) and punged the 5p of East; seat 2 declared its calling hand in the lap that
        /// follows: a view of seat 1 has an own meld, an own bonus tile, moves and a declared seat.
        HandModel PlayedModel() {
            const char* seat1WithFlower = "5p 5p 8p 2s 5s 8s 2m 5m 8m F1 Nw Gd Wd";
            HandModel model = MakeModel(OpenPungSpec(seat1WithFlower, kSeat2Waits, kSeat3Waits), kSeat0, Wind::East, true);
            EXPECT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
            EXPECT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
            Lap(model, "Wd Rd Gd Wd", {kSeat2});
            return model;
        }

        /// How a changed member must show: not at all under `ViewIgnores::moves` / `visible`, or in every comparison.
        enum class Hidden { Never, ByMoves, ByVisible };

        struct ChangedView {
            String member;  // the text the failure has to name
            Hidden hidden;
            TableView view;
        };

        template <typename Change>
        void AddChange(Vector<ChangedView>& list, const TableView& base, String member, Hidden hidden, Change&& change) {
            TableView changed = base;
            change(changed);
            list.push_back({std::move(member), hidden, std::move(changed)});
        }

        Tile OtherTile(Tile tile) {
            return tile == T("1p") ? T("2p") : T("1p");
        }

        Seat NextSeat(Seat seat) {
            return (seat + 1) % kSeatCount;
        }

        /// A copy of `base` with one member changed, for every member of `TableView`, `PublicSeat`, `PlayerHand` and `Meld`.
        Vector<ChangedView> EveryChange(const TableView& base) {
            Vector<ChangedView> list;
            AddChange(list, base, "seat", Hidden::Never, [](TableView& v) { v.seat = NextSeat(v.seat); });
            AddChange(list, base, "phase", Hidden::Never, [](TableView& v) { v.phase = v.phase == Phase::Claim ? Phase::Discard : Phase::Claim; });
            AddChange(list, base, "currentSeat", Hidden::Never, [](TableView& v) { v.currentSeat = NextSeat(v.currentSeat); });
            AddChange(list, base, "pendingTile", Hidden::Never, [](TableView& v) { v.pendingTile = OtherTile(v.pendingTile); });
            AddChange(list, base, "the winds", Hidden::Never, [](TableView& v) { v.seatWind = v.seatWind == Wind::North ? Wind::West : Wind::North; });
            AddChange(list, base, "the winds", Hidden::Never, [](TableView& v) { v.roundWind = v.roundWind == Wind::North ? Wind::West : Wind::North; });
            AddChange(list, base, "own concealed", Hidden::Never, [](TableView& v) { v.own.concealed.push_back(T("9s")); });
            AddChange(list, base, "own concealed", Hidden::Never, [](TableView& v) { v.own.concealed[0] = OtherTile(v.own.concealed[0]); });
            AddChange(list, base, "own melds", Hidden::Never, [](TableView& v) { v.own.melds.push_back(Meld{}); });
            AddChange(list, base, "own bonus", Hidden::Never, [](TableView& v) { v.own.bonus[0] = OtherTile(v.own.bonus[0]); });
            AddChange(list, base, "own bonus", Hidden::Never, [](TableView& v) { v.own.bonus.push_back(T("F2")); });
            AddChange(list, base, "own calling or discard count", Hidden::Never, [](TableView& v) { v.own.callingDeclared = !v.own.callingDeclared; });
            AddChange(list, base, "own calling or discard count", Hidden::Never, [](TableView& v) { ++v.own.callingAtDiscardCount; });
            AddChange(list, base, "own calling or discard count", Hidden::Never, [](TableView& v) { ++v.own.discardCount; });
            AddChange(list, base, "own melds", Hidden::Never, [](TableView& v) { v.own.melds[0].kind = MeldKind::Kong; });
            AddChange(list, base, "own melds", Hidden::Never, [](TableView& v) { v.own.melds[0].concealed = !v.own.melds[0].concealed; });
            AddChange(list, base, "own melds", Hidden::Never, [](TableView& v) { v.own.melds[0].first = OtherTile(v.own.melds[0].first); });
            AddChange(list, base, "own melds", Hidden::Never, [](TableView& v) { v.own.melds[0].from = NextSeat(v.own.melds[0].from); });
            AddChange(list, base, "own melds", Hidden::Never, [](TableView& v) { v.own.melds[0].fromDiscard = !v.own.melds[0].fromDiscard; });
            AddChange(list, base, "own melds", Hidden::Never, [](TableView& v) { v.own.melds[0].claimed = OtherTile(v.own.melds[0].claimed); });
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const auto named = [seat](const char* member) { return Format("seat {} {}", seat, member); };
                AddChange(list, base, named("open melds"), Hidden::Never, [seat](TableView& v) { v.seats[seat].openMelds.push_back(Meld{}); });
                AddChange(list, base, named("concealedKongs"), Hidden::Never, [seat](TableView& v) { ++v.seats[seat].concealedKongs; });
                AddChange(list, base, named("bonus"), Hidden::Never, [seat](TableView& v) { v.seats[seat].bonus.push_back(T("F2")); });
                AddChange(list, base, named("bonus"), Hidden::Never, [seat](TableView& v) { ++v.seats[seat].bonusCount; });
                AddChange(list, base, named("discardCount or callingDeclared"), Hidden::Never, [seat](TableView& v) { ++v.seats[seat].discardCount; });
                AddChange(list, base, named("discardCount or callingDeclared"), Hidden::Never, [seat](TableView& v) { v.seats[seat].callingDeclared = !v.seats[seat].callingDeclared; });
                AddChange(list, base, named("discardedKinds"), Hidden::ByMoves, [seat](TableView& v) { ++v.seats[seat].discardedKinds[T("9s").Id()]; });
                AddChange(list, base, named("passedKinds"), Hidden::ByMoves, [seat](TableView& v) { ++v.seats[seat].passedKinds[T("9s").Id()]; });
            }
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (base.seats[seat].openMelds.empty()) {
                    continue;
                }
                const String member = Format("seat {} open melds", seat);
                AddChange(list, base, member, Hidden::Never, [seat](TableView& v) { v.seats[seat].openMelds[0].kind = MeldKind::Kong; });
                AddChange(list, base, member, Hidden::Never, [seat](TableView& v) { v.seats[seat].openMelds[0].first = OtherTile(v.seats[seat].openMelds[0].first); });
                AddChange(list, base, member, Hidden::Never, [seat](TableView& v) { v.seats[seat].openMelds[0].from = NextSeat(v.seats[seat].openMelds[0].from); });
                AddChange(list, base, member, Hidden::Never, [seat](TableView& v) { v.seats[seat].openMelds[0].fromDiscard = !v.seats[seat].openMelds[0].fromDiscard; });
            }
            AddChange(list, base, "visible", Hidden::ByVisible, [](TableView& v) { ++v.visible[T("9s").Id()]; });
            AddChange(list, base, "liveCount", Hidden::Never, [](TableView& v) { ++v.liveCount; });
            AddChange(list, base, "legal", Hidden::Never, [](TableView& v) { v.legal.push_back(HandAction::MakeClaim(ClaimKind::Mahjong)); });
            return list;
        }

        HandAction Choice(const TableView& view, uint32_t rngSeed) {
            MahjongRng rng(rngSeed);
            return ChooseTurnAction(view, rng);
        }

    }  // namespace

    TEST(ComputerViewTest, VisibleCountsTheOwnTilesThePileAndAnOpenPungOfAnotherSeat) {
        const HandModel model = UpgradeModel();

        // Seat 0: its 13 tiles; the pile Wd Rd Gd Wd (the 5p of the pung left the pile); the open pung of seat 1.
        const TableView view = MakeTableView(model, kSeat0);

        EXPECT_EQ(VisibleTotal(view), 13 + 4 + kPungTiles);
        EXPECT_EQ(Visible(view, "5p"), kPungTiles);
        EXPECT_EQ(Visible(view, "Wd"), 2);  // both in the pile
        EXPECT_EQ(Visible(view, "Rd"), 2);  // one held, one in the pile
        EXPECT_EQ(Visible(view, "Gd"), 2);
        EXPECT_EQ(Visible(view, "1p"), 1);
        EXPECT_EQ(Visible(view, "9s"), 0);
        EXPECT_EQ(UnseenCopies(view, T("5p")), 1);
        EXPECT_EQ(UnseenCopies(view, T("9s")), kCopiesPerTile);

        // The public facts of seat 1: the pung is named, nothing is hidden in a concealed kong.
        ASSERT_EQ(view.seats[kSeat1].openMelds.size(), 1u);
        EXPECT_EQ(view.seats[kSeat1].openMelds[0].kind, MeldKind::Pung);
        EXPECT_EQ(view.seats[kSeat1].openMelds[0].first, T("5p"));
        EXPECT_EQ(view.seats[kSeat1].concealedKongs, 0);
        EXPECT_TRUE(view.seats[kSeat0].openMelds.empty());
        EXPECT_EQ(view.seats[kSeat0].discardCount, 2);  // the 5p and the white dragon
        EXPECT_EQ(view.seats[kSeat0].discardCount, model.GetHand(kSeat0).discardCount);
    }

    TEST(ComputerViewTest, TheOwnerSeesItsOwnPungOnceAndItsDrawnTile) {
        const HandModel model = UpgradeModel();

        const TableView view = MakeTableView(model, kSeat1);

        EXPECT_EQ(Visible(view, "5p"), kPungTiles + 1);  // the pung and the fourth tile in hand, not the pung twice
        EXPECT_EQ(UnseenCopies(view, T("5p")), 0);
        EXPECT_EQ(view.seat, kSeat1);
        EXPECT_EQ(view.phase, Phase::Discard);
        EXPECT_EQ(view.currentSeat, kSeat1);
        EXPECT_EQ(view.own.melds.size(), 1u);
        EXPECT_EQ(view.seatWind, Wind::South);
        EXPECT_EQ(view.roundWind, Wind::East);
    }

    TEST(ComputerViewTest, ARobbedKongShowsItsTileToTheOthersWithoutCountingItTwiceForTheOwner) {
        HandModel model = UpgradeModel({kSeat2});
        ASSERT_TRUE(model.Apply(kSeat1, HandAction::MakeUpgradeKong(T("5p"))).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::RobKong);

        const TableView robber = MakeTableView(model, kSeat2);
        const TableView owner = MakeTableView(model, kSeat1);

        EXPECT_EQ(robber.phase, Phase::RobKong);
        EXPECT_EQ(robber.pendingTile, T("5p"));
        EXPECT_EQ(Visible(robber, "5p"), kKongTiles);  // the open pung and the tile that is being added to it
        EXPECT_EQ(Visible(owner, "5p"), kKongTiles);   // the same four tiles: three in the pung, one in its hand
        EXPECT_TRUE(Has(robber.legal, HandAction::MakeClaim(ClaimKind::Mahjong)));
        EXPECT_TRUE(owner.legal.empty());
    }

    TEST(ComputerViewTest, AConcealedKongOfAnotherSeatIsOnlyCountedNeverNamed) {
        FixedWallSpec spec;
        spec.hands[kSeat0] = "Ew Ew Ew 1p 4p 7p 1s 4s 7s 1m 4m 7m Gd";
        spec.hands[kSeat1] = kQuiet1;
        spec.hands[kSeat2] = kQuiet2;
        spec.hands[kSeat3] = kQuiet3;
        spec.live = "Ew 2p";
        spec.loose = "9p";
        HandModel model = MakeModel(spec);
        ASSERT_TRUE(model.Apply(kSeat0, HandAction::MakeConcealedKong(T("Ew"))).has_value());
        ASSERT_TRUE(model.Apply(kSeat0, HandAction::MakeDiscard(T("Gd"))).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Discard);
        ASSERT_EQ(model.CurrentSeat(), kSeat1);

        const TableView other = MakeTableView(model, kSeat1);
        const TableView owner = MakeTableView(model, kSeat0);

        EXPECT_EQ(other.seats[kSeat0].concealedKongs, 1);
        EXPECT_TRUE(other.seats[kSeat0].openMelds.empty());
        EXPECT_EQ(Visible(other, "Ew"), 0) << "a concealed kong is face down";
        EXPECT_EQ(UnseenCopies(other, T("Ew")), kCopiesPerTile);
        EXPECT_EQ(Visible(other, "Gd"), 2);  // the discard and the seat's own
        EXPECT_EQ(Visible(owner, "Ew"), kKongTiles) << "the owner sees its own kong";
        EXPECT_EQ(owner.own.melds.size(), 1u);
        EXPECT_TRUE(owner.own.melds[0].concealed);
    }

    TEST(ComputerViewTest, TheOthersDeclarationBonusTilesAndDiscardsArePublic) {
        FixedWallSpec spec;
        spec.hands[kSeat0] = "F1 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd";  // the 1p from the loose tiles replaces the flower
        spec.hands[kSeat1] = kQuiet1;
        spec.hands[kSeat2] = kQuiet2;
        spec.hands[kSeat3] = kQuiet3;
        spec.live = "9p Wd Gd Nw Rd";
        spec.loose = "1p";
        HandModel model = MakeModel(spec, kSeat0, Wind::East, true);
        // East then waits on the red dragon and declares with its first discard, the 9p it draws.
        ASSERT_EQ(model.GetHand(kSeat0).bonus.size(), 1u);
        Lap(model, "9p Wd Gd Nw", {kSeat0});

        const TableView view = MakeTableView(model, kSeat1);

        EXPECT_TRUE(view.seats[kSeat0].callingDeclared);
        EXPECT_FALSE(view.seats[kSeat1].callingDeclared);
        EXPECT_EQ(view.seats[kSeat0].bonusCount, 1);
        EXPECT_EQ(view.seats[kSeat1].bonusCount, 0);
        // The bonus tiles themselves are listed, as many as are counted (they lie open).
        ASSERT_EQ(view.seats[kSeat0].bonus.size(), 1u);
        EXPECT_EQ(view.seats[kSeat0].bonus[0], T("F1"));
        EXPECT_TRUE(view.seats[kSeat1].bonus.empty());
        for (const PublicSeat& seat : view.seats) {
            EXPECT_EQ(static_cast<size_t>(seat.bonusCount), seat.bonus.size());
        }
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(view.seats[seat].discardCount, 1) << "seat " << seat;
        }
        EXPECT_EQ(VisibleTotal(view), 13 + 4) << "the 13 own tiles and the four discards; the bonus tile is not counted";
        EXPECT_EQ(view.phase, Phase::Discard);
        EXPECT_EQ(view.currentSeat, kSeat0);
        EXPECT_TRUE(view.legal.empty());  // seat 1 has nothing to do
    }

    TEST(ComputerViewTest, ClaimedDiscardsStayInTheDiscardedKindsOfTheirSeat) {
        const HandModel model = UpgradeModel();  // seat 0 discarded the 5p (claimed by seat 1) and the white dragon

        const TableView view = MakeTableView(model, kSeat2);

        EXPECT_EQ(view.seats[kSeat0].discardedKinds[T("5p").Id()], 1);
        EXPECT_EQ(view.visible[T("5p").Id()], kPungTiles) << "the claimed tile left the pile and shows in the pung";
        EXPECT_EQ(view.seats[kSeat0].discardedKinds[T("Wd").Id()], 1);
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            int discarded = 0;
            for (const uint8_t copies : view.seats[seat].discardedKinds) {
                discarded += copies;
            }
            EXPECT_EQ(discarded, view.seats[seat].discardCount) << "seat " << seat;
            for (const uint8_t copies : view.seats[seat].passedKinds) {
                EXPECT_EQ(copies, 0) << "nobody has declared";
            }
        }
    }

    TEST(ComputerViewTest, TheLiveCountAndTheLegalActionsAreTheModels) {
        const HandModel model = UpgradeModel();
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const TableView view = MakeTableView(model, seat);
            EXPECT_EQ(view.liveCount, static_cast<int>(model.GetWall().LiveCount())) << "seat " << seat;
            EXPECT_EQ(view.legal, model.LegalActions(seat)) << "seat " << seat;
        }
        EXPECT_FALSE(MakeTableView(model, kSeat1).legal.empty());
        EXPECT_TRUE(MakeTableView(model, kSeat2).legal.empty());
    }

    TEST(ComputerViewTest, AViewDoesNotChangeWhenOnlyTheOtherHandsAndTheLiveWallDiffer) {
        // The two models give seat 0 the same hand and the same first draw; every other tile of the other seats and of the wall differs.
        FixedWallSpec first;
        first.hands[kSeat0] = "1p 4p 7p 1s 4s 7s 1m 4m 7m Sw Ew Gd Rd";
        first.hands[kSeat1] = kQuiet1;
        first.hands[kSeat2] = kQuiet2;
        first.hands[kSeat3] = kQuiet3;
        first.live = "Wd Nw Ww Sw";
        FixedWallSpec second = first;
        second.hands[kSeat1] = "4p 7p 4s 7s 4m 7m Ew Ew Ew Gd Gd Rd Rd";
        second.hands[kSeat2] = "2p 2p 5p 5p 8p 8p 2s 2s 5s 5s 8s 8s Wd";
        second.hands[kSeat3] = "Ww Ww Nw Nw Sw Sw 1p 1p 1s 1s 1m 1m Nw";
        second.live = "Wd Gd Rd Wd";

        HandModel modelA = MakeModel(first);
        HandModel modelB = MakeModel(second);

        const TableView viewA = MakeTableView(modelA, kSeat0);
        const TableView viewB = MakeTableView(modelB, kSeat0);
        EXPECT_EQ(ViewText(viewA), ViewText(viewB));
        ASSERT_FALSE(viewA.legal.empty());
        for (uint32_t seed = kFirstRngSeed; seed < kFirstRngSeed + kRngSeeds; ++seed) {
            EXPECT_EQ(Choice(viewA, seed), Choice(viewB, seed)) << "rng seed " << seed;
        }

        // After the same discard the views of seat 0 (the pile, the live count) are still equal, and so are the others' public facts.
        ASSERT_TRUE(modelA.Apply(kSeat0, HandAction::MakeDiscard(T("Wd"))).has_value());
        ASSERT_TRUE(modelB.Apply(kSeat0, HandAction::MakeDiscard(T("Wd"))).has_value());
        ASSERT_EQ(modelA.GetPhase(), Phase::Discard);
        ASSERT_EQ(modelB.GetPhase(), Phase::Discard);
        EXPECT_EQ(ViewText(MakeTableView(modelA, kSeat0)), ViewText(MakeTableView(modelB, kSeat0)));
        EXPECT_EQ(MakeTableView(modelA, kSeat0).liveCount, MakeTableView(modelB, kSeat0).liveCount);
        // The hands of the other seats do differ: seat 1 sees something else of its own.
        EXPECT_NE(ViewText(MakeTableView(modelA, kSeat1)), ViewText(MakeTableView(modelB, kSeat1)));
    }

    TEST(ComputerViewTest, TheComparatorSeesAChangeOfEveryMemberOfAView) {
        const HandModel model = PlayedModel();
        const TableView base = MakeTableView(model, kSeat1);
        // The position holds what the changes below need to change: a meld of its own and of the table, a bonus tile, a declared seat.
        ASSERT_FALSE(base.own.melds.empty());
        ASSERT_FALSE(base.own.bonus.empty());
        ASSERT_FALSE(base.own.concealed.empty());
        ASSERT_FALSE(base.seats[kSeat1].openMelds.empty());
        ASSERT_TRUE(base.seats[kSeat2].callingDeclared);
        ASSERT_FALSE(base.legal.empty());

        for (const ViewIgnores ignores : {ViewIgnores{}, ViewIgnores{.moves = true}, ViewIgnores{.visible = true}, ViewIgnores{.moves = true, .visible = true}}) {
            EXPECT_TRUE(SameTableView(base, base, ignores));
        }

        for (const ChangedView& changed : EveryChange(base)) {
            const ::testing::AssertionResult full = SameTableView(base, changed.view);
            ASSERT_FALSE(full) << "a change of " << changed.member.c_str() << " was not seen";
            EXPECT_NE(String(full.message()).find(changed.member), String::npos) << "named: " << full.message() << ", expected: " << changed.member.c_str();
            EXPECT_FALSE(SameTableView(changed.view, base)) << changed.member.c_str();

            // Each option leaves out its own members and nothing else.
            EXPECT_EQ(static_cast<bool>(SameTableView(base, changed.view, {.moves = true})), changed.hidden == Hidden::ByMoves) << changed.member.c_str();
            EXPECT_EQ(static_cast<bool>(SameTableView(base, changed.view, {.visible = true})), changed.hidden == Hidden::ByVisible) << changed.member.c_str();
            EXPECT_EQ(static_cast<bool>(SameTableView(base, changed.view, {.moves = true, .visible = true})), changed.hidden != Hidden::Never) << changed.member.c_str();
        }
    }

    TEST(ComputerViewTest, ANumberThatIsNoSeatGivesAnEmptyView) {
        const HandModel model = UpgradeModel();
        for (const Seat seat : {-1, kSeatCount, kSeatCount + 3}) {
            const TableView view = MakeTableView(model, seat);
            EXPECT_EQ(view.seat, kNoSeat) << "seat " << seat;
            EXPECT_TRUE(view.legal.empty());
            EXPECT_TRUE(view.own.concealed.empty());
            EXPECT_TRUE(view.own.melds.empty());
            EXPECT_EQ(VisibleTotal(view), 0);
            EXPECT_EQ(view.liveCount, 0);
            EXPECT_EQ(view.phase, Phase::Finished);
            for (const PublicSeat& other : view.seats) {
                EXPECT_TRUE(other.openMelds.empty());
                EXPECT_EQ(other.discardCount, 0);
            }
        }
    }

}  // namespace BECore::Mahjong::Tests
