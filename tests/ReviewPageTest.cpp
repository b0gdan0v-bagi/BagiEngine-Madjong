#include <BECore/Text/Utf8.h>
#include <Mahjong/Table/ReviewPage.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/StringsTestSupport.h>

/** The words and tiles of a page of the review (`Table/ReviewPage.h`) over hand-made decisions. Pure logic: the shipped words, no services. */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr const char* kEast = "1p 4p 7p 1s 4s 7s 1m 4m 7m 2m 5m 8m 9s";
        constexpr const char* kOther2 = "2p 5p 8p 2s 5s 8s 3m 6m 9m Gd Wd 9p 8m";
        constexpr const char* kOther3 = "3p 6p 9p 3s 6s 9s 4m 7m Gd Wd 2m 7p 8s";
        constexpr const char* kPairedEast = "1s 2s 3s 4s 5s 6s 7m 8m 9m 5p 5p Rd Ew";
        constexpr SeatSetup kOnePerson{SeatKind::Person, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer};
        constexpr SeatSetup kTwoPeople{SeatKind::Person, SeatKind::Computer, SeatKind::Person, SeatKind::Computer};

        const UIStrings& Words() {
            static UIStrings strings;
            [[maybe_unused]] static const bool loaded = [] {
                EXPECT_TRUE(LoadShippedStrings(strings).empty());
                return true;
            }();
            return strings;
        }

        /// East holds 5p 5p and three single honours beside 123s 456s 789m, and draws Nw: a 5p discard is worse than the advice.
        TableView TurnView() {
            return MakeTableView(MakeModel(SpecOf(kPairedEast, "Nw")), kSeat0);
        }

        /// East throws a 5p that seat 1 holds a pair of.
        TableView WindowView() {
            FixedWallSpec spec;
            spec.hands[kSeat0] = kEast;
            spec.hands[kSeat1] = "5p 5p 1s 2s 3s 4s 5s 6s 7m 8m 9m Nw Wd";
            spec.hands[kSeat2] = kOther2;
            spec.hands[kSeat3] = kOther3;
            spec.live = "5p";
            HandModel model = MakeModel(spec);
            EXPECT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
            return MakeTableView(model, kSeat1);
        }

        ReviewedDecision Decide(const TableView& view, const HandAction& taken) {
            ReviewedDecision decision;
            decision.seat = view.seat;
            decision.before = view;
            decision.taken = taken;
            decision.explained = ExplainAdviceFor(view);
            decision.note = JudgeMove(view, taken);
            return decision;
        }

        HandReview ReviewOf(Vector<ReviewedDecision> decisions) {
            HandReview review;
            for (const ReviewedDecision& decision : decisions) {
                if (CanJudge(decision.before, decision.taken)) {
                    ++review.tally.moves;
                    review.tally.agreed += decision.note.has_value() ? 0 : 1;
                }
            }
            review.decisions = std::move(decisions);
            return review;
        }

        /// An agreeing discard, a differing one and a pass of a claim the computer takes.
        HandReview SampleReview() {
            const TableView turn = TurnView();
            const TableView window = WindowView();
            return ReviewOf({Decide(turn, *AdviceFor(turn)), Decide(turn, HandAction::MakeDiscard(T("5p"))), Decide(window, HandAction::MakePass())});
        }

        String TallyOf(const UIStrings& strings, const CoachTally& tally) {
            return Tr(strings, "review.tally", {{"agreed", Format("{}", tally.agreed)}, {"moves", Format("{}", tally.moves)}});
        }

        void ExpectSameCard(const HintCard& got, const HintCard& want, const String& where) {
            EXPECT_EQ(got.title, want.title) << where;
            EXPECT_EQ(got.now, want.now) << where;
            ASSERT_EQ(got.rows.size(), want.rows.size()) << where;
            for (size_t row = 0; row < got.rows.size(); ++row) {
                EXPECT_EQ(got.rows[row].kind, want.rows[row].kind) << where;
                EXPECT_EQ(got.rows[row].tiles, want.rows[row].tiles) << where;
                EXPECT_EQ(got.rows[row].who, want.rows[row].who) << where;
                EXPECT_EQ(got.rows[row].move, want.rows[row].move) << where;
                EXPECT_EQ(got.rows[row].steps, want.rows[row].steps) << where;
                EXPECT_EQ(got.rows[row].useful, want.rows[row].useful) << where;
                EXPECT_EQ(got.rows[row].trend, want.rows[row].trend) << where;
            }
            EXPECT_EQ(got.footer, want.footer) << where;
        }

        void ExpectReadable(const String& text, size_t most, const String& where) {
            EXPECT_FALSE(text.empty()) << where;
            EXPECT_EQ(text.find('{'), String::npos) << where << ": " << text.c_str();
            EXPECT_EQ(text.find("review."), String::npos) << where << ": a key is missing: " << text.c_str();
            EXPECT_LE(Utf8::CountCodePoints(text), most) << where << ": " << text.c_str();
        }

    }  // namespace

    TEST(ReviewPageTest, TheCardOfEachDecisionIsTheCoachsOwnWithTheHandsTallyLast) {
        const UIStrings& strings = Words();
        const HandReview review = SampleReview();
        ASSERT_EQ(ReviewPageCount(review), 3);
        ASSERT_FALSE(review.decisions[0].note.has_value()) << "the advice agrees with itself";
        ASSERT_TRUE(review.decisions[1].note.has_value());
        ASSERT_TRUE(review.decisions[2].note.has_value());
        const SeatWho who(kOnePerson);
        const String tally = TallyOf(strings, review.tally);

        for (int index = 0; index < ReviewPageCount(review); ++index) {
            const ReviewedDecision& decision = review.decisions[static_cast<size_t>(index)];
            const ReviewPage page = FormatReviewPage(strings, review, index, who);
            const HintCard want = decision.note ? MakeNoteCard(strings, *decision.note, tally) : MakeAdviceCard(strings, decision.before, *decision.explained, tally);
            ExpectSameCard(page.card, want, Format("decision {}", index));
            ASSERT_FALSE(page.card.footer.empty());
            EXPECT_EQ(page.card.footer.back(), tally) << "the hand's tally is the last line";
            EXPECT_EQ(page.differs, decision.note.has_value());
        }
        EXPECT_EQ(review.tally, (CoachTally{1, 3}));
    }

    TEST(ReviewPageTest, TheVerdictSaysWhetherTheMoveDiffers) {
        const UIStrings& strings = Words();
        const HandReview review = SampleReview();
        const SeatWho who(kOnePerson);
        const ReviewPage agrees = FormatReviewPage(strings, review, 0, who);
        const ReviewPage differs = FormatReviewPage(strings, review, 1, who);
        EXPECT_EQ(agrees.verdict, Tr(strings, "review.verdict.same"));
        EXPECT_EQ(differs.verdict, Tr(strings, "review.verdict.differs"));
        EXPECT_NE(agrees.verdict, differs.verdict);
        EXPECT_FALSE(agrees.differs);
        EXPECT_TRUE(differs.differs);

        // A move that is not listed has nothing to judge: no note, a word of its own.
        HandReview unjudged = ReviewOf({Decide(TurnView(), HandAction::MakeDiscard(T("9p")))});
        ASSERT_FALSE(CanJudge(unjudged.decisions[0].before, unjudged.decisions[0].taken));
        const ReviewPage none = FormatReviewPage(strings, unjudged, 0, who);
        EXPECT_EQ(none.verdict, Tr(strings, "review.verdict.none"));
        EXPECT_FALSE(none.differs);
        EXPECT_FALSE(none.card.title.empty()) << "the advice is still shown";
        EXPECT_EQ(unjudged.tally, (CoachTally{}));
        for (const String& line : none.card.footer) {
            EXPECT_NE(line, TallyOf(strings, unjudged.tally)) << "no judged move, no tally line";
        }
    }

    TEST(ReviewPageTest, TheTraysHoldOnlyTheViewersOwnTilesTheirMeldsAndBonusTiles) {
        const UIStrings& strings = Words();
        TableView view = TurnView();
        const SeatWho who(kOnePerson);

        const ReviewPage plain = FormatReviewPage(strings, ReviewOf({Decide(view, *AdviceFor(view))}), 0, who);
        EXPECT_EQ(plain.hand, view.own.concealed) << "the order of the view";
        EXPECT_TRUE(plain.open.empty());

        // Open sets and bonus tiles of the viewer; a set of another seat is public but is not the viewer's own.
        Meld chow;
        chow.kind = MeldKind::Chow;
        chow.first = T("4m");
        Meld pung;
        pung.kind = MeldKind::Pung;
        pung.first = T("Rd");
        Meld kong;
        kong.kind = MeldKind::Kong;
        kong.first = T("5s");
        kong.concealed = true;
        view.own.melds = {chow, pung, kong};
        view.own.bonus = {Tile::FromFlower(0), Tile::FromSeason(2)};
        Meld theirs;
        theirs.first = T("9p");
        view.seats[kSeat1].openMelds = {theirs};

        const ReviewPage open = FormatReviewPage(strings, ReviewOf({Decide(view, *AdviceFor(view))}), 0, who);
        const Vector<Tile> expected{T("4m"), T("5m"), T("6m"), T("Rd"), T("Rd"), T("Rd"), T("5s"), T("5s"), T("5s"), T("5s"), Tile::FromFlower(0), Tile::FromSeason(2)};
        EXPECT_EQ(open.open, expected);
        EXPECT_EQ(open.hand, view.own.concealed);
    }

    TEST(ReviewPageTest, TheTitleNamesTheSeatAndThePagerTheDecision) {
        const UIStrings& strings = Words();
        const HandReview review = SampleReview();
        const SeatWho one(kOnePerson);
        const ReviewPage page = FormatReviewPage(strings, review, 1, one);
        EXPECT_NE(page.title.find(SeatLabel(strings, kSeat0, review.decisions[1].before.seatWind, one).c_str()), String::npos) << page.title.c_str();
        EXPECT_EQ(page.pager, Tr(strings, "review.pager", {{"n", "2"}, {"total", "3"}}));

        // The window decision is the seat 1's: its own name and wind.
        const ReviewPage window = FormatReviewPage(strings, review, 2, one);
        EXPECT_NE(window.title, page.title);
        EXPECT_NE(window.title.find(SeatLabel(strings, kSeat1, review.decisions[2].before.seatWind, one).c_str()), String::npos) << window.title.c_str();

        // With two people at the table nobody is "you": the seat is named by its number.
        const SeatWho two(kTwoPeople);
        EXPECT_NE(FormatReviewPage(strings, review, 0, one).title.find(Tr(strings, "seat.you").c_str()), String::npos);
        EXPECT_EQ(FormatReviewPage(strings, review, 0, two).title.find(Tr(strings, "seat.you").c_str()), String::npos);
    }

    TEST(ReviewPageTest, AnIndexOutOfRangeIsClampedAndAReviewWithNoDecisionGivesAnEmptyPage) {
        const UIStrings& strings = Words();
        const HandReview review = SampleReview();
        const SeatWho who(kOnePerson);
        const ReviewPage first = FormatReviewPage(strings, review, 0, who);
        const ReviewPage last = FormatReviewPage(strings, review, 2, who);
        EXPECT_EQ(FormatReviewPage(strings, review, -7, who).title, first.title);
        EXPECT_EQ(FormatReviewPage(strings, review, -7, who).pager, first.pager);
        EXPECT_EQ(FormatReviewPage(strings, review, 99, who).title, last.title);
        EXPECT_EQ(FormatReviewPage(strings, review, 99, who).pager, last.pager);

        const HandReview none;
        EXPECT_EQ(ReviewPageCount(none), 0);
        const ReviewPage empty = FormatReviewPage(strings, none, 0, who);
        EXPECT_TRUE(empty.title.empty());
        EXPECT_TRUE(empty.pager.empty());
        EXPECT_TRUE(empty.verdict.empty());
        EXPECT_TRUE(empty.hand.empty());
        EXPECT_TRUE(empty.open.empty());
        EXPECT_TRUE(empty.card.rows.empty());
        EXPECT_TRUE(empty.card.title.empty());
        EXPECT_FALSE(empty.differs);
    }

    TEST(ReviewPageTest, EveryTextOfEveryPageIsWordedWithinItsLengthInBothLanguages) {
        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());
        // The longest page of the review: a hundred decisions, a note with every number, the other seat's name.
        const HandReview review = SampleReview();
        HandReview many = review;
        constexpr int kDecisions = 99;
        while (ReviewPageCount(many) < kDecisions) {
            many.decisions.push_back(review.decisions[static_cast<size_t>(ReviewPageCount(many)) % review.decisions.size()]);
        }
        many.tally = {kDecisions, kDecisions};
        const SeatWho who(kOnePerson);
        ForEachLanguage(strings, [&](PoolString language) {
            for (int index = 0; index < ReviewPageCount(many); ++index) {
                const ReviewPage page = FormatReviewPage(strings, many, index, who);
                const String where = Format("{} decision {}", language.ToStringView().data(), index);
                ExpectReadable(page.title, kReviewMaxTitleLength, where + " title");
                ExpectReadable(page.pager, kReviewMaxPagerLength, where + " pager");
                ExpectReadable(page.verdict, kReviewMaxVerdictLength, where + " verdict");
                ASSERT_FALSE(page.card.footer.empty()) << where;
                ExpectReadable(page.card.footer.back(), kReviewMaxTallyLength, where + " tally");
                EXPECT_FALSE(page.card.title.empty()) << where;
                EXPECT_FALSE(page.hand.empty()) << where;
            }
        });
    }

}  // namespace BECore::Mahjong::Tests
