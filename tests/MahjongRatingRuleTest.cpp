#include <Mahjong/Online/ComputerRatings.h>
#include <Mahjong/Online/OnlineWire.h>
#include <Mahjong/Online/PointRating.h>
#include <Mahjong/Online/RatingRecord.h>
#include <Mahjong/Online/RatingRule.h>
#include <cmath>
#include <gtest/gtest.h>
#include <tests/MahjongOnlineTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint64_t kSeed = 7;
        /// A bound over the hands of a short match, replayed drawn hands included
        constexpr int kHandLimit = 64;
        constexpr int kLevel = 3;
        constexpr const char* kLevelThreeOptions = R"({"hands":8,"level":3})";
        constexpr const char* kNextHand = R"({"type":"next_hand"})";
        constexpr const char* kUnreadable = R"({"format":2,"rating":1900})";
        /// A record of the format before the rating by points, whole
        constexpr const char* kRetired = R"({"format":1,"last":{"change":-8,"scores":[3000,2200,1800,-1000]},"matches":30,"rating":1900})";
        constexpr const char* kMatchId = "0123456789abcdef0123456789abcdef";
        constexpr SeatScores kPlaces = {3000, 2200, 1800, 1000};
        constexpr Array<bool, kSeatCount> kNobody{};

        using Records = Array<SeatedRecord, kSeatCount>;

        String Account(char digit) {
            return String(32, digit);
        }

        SeatedMatchSeat Person(char digit, SeatedSeatEnd end = SeatedSeatEnd::Present) {
            return SeatedMatchSeat{true, Account(digit), end};
        }

        SeatedMatchSeat Guest(SeatedSeatEnd end = SeatedSeatEnd::Present) {
            return SeatedMatchSeat{true, String(), end};
        }

        SeatedMatchSeat Computer() {
            return SeatedMatchSeat{};
        }

        RatingMatchResult Decided(const SeatScores& scores = kPlaces) {
            return RatingMatchResult{String(kClassicRulesName), kShortMatchHands, kLevel, true, scores, {}};
        }

        String TextOf(const RatingMatchResult& result) {
            return WriteToText([&](JsonWriter& writer) { WriteRatingMatchResult(writer, result); });
        }

        SeatedMatch MatchOf(const RatingMatchResult& result, SeatedMatchSeat first, SeatedMatchSeat second, SeatedMatchSeat third, SeatedMatchSeat fourth) {
            SeatedMatch match;
            match.id = kMatchId;
            match.finished = result.decided;
            match.result = TextOf(result);
            match.seats = {std::move(first), std::move(second), std::move(third), std::move(fourth)};
            return match;
        }

        [[nodiscard]] bool Rate(const SeatedMatch& match, Records& records) {
            const SeatedRecordRule rule = MakeMahjongRecordRule();
            return rule(match, Span<SeatedRecord>(records.data(), records.size()));
        }

        /// The record the rule left; a failure and a default one when it does not read
        RatingRecord RecordOf(const SeatedRecord& seated) {
            const Optional<RatingRecord> record = ReadRatingRecord(seated.data);
            EXPECT_TRUE(record.has_value()) << "not a record: " << seated.data.c_str();
            if (!record) {
                return {};
            }
            EXPECT_EQ(seated.number, Optional<int64_t>(record->rating));
            return *record;
        }

        void ExpectUntouched(const SeatedRecord& seated, const SeatedRecord& before = {}) {
            EXPECT_EQ(seated.data, before.data);
            EXPECT_EQ(seated.number, before.number);
        }

        /// The match as the formula reads it, for the match of `Decided`
        const PointRatingMatch kRoomMatch{kShortMatchHands, *RatingUnitOf(*RulesCodeOf(kClassicRulesName))};

        RatingSeat AccountSeat(int points, bool deserted = false) {
            return RatingSeat{true, true, kStartRating, 0, {deserted, points}};
        }

        RatingSeat ComputerSeat(int points) {
            const Optional<int> rating = ComputerRatingOf(*LevelOf(kLevel));
            EXPECT_TRUE(rating.has_value());
            return RatingSeat{true, false, rating.value_or(kStartRating), 0, {false, points}};
        }

        RatingMatchResult ResultOf(const ISeatedGame& game) {
            String text;
            JsonWriter writer(text);
            EXPECT_TRUE(game.WriteMatchResult(writer));
            EXPECT_TRUE(writer.IsComplete());
            const Optional<RatingMatchResult> result = ReadRatingMatchResult(text);
            EXPECT_TRUE(result.has_value()) << text.c_str();
            return result.value_or(RatingMatchResult{});
        }

        /// The ready check of all four seats, sent as people send it: no computer is asked
        void SettleByPeople(MahjongSeatedGame& game) {
            for (int seat = 0; seat < kSeatCount; ++seat) {
                const auto done = PerformSeatText(game, seat, kNextHand);
                ASSERT_TRUE(done.has_value()) << done.error().message.c_str();
            }
        }

        /// Computers play the hands and people press next_hand, up to the score table after the last hand
        [[nodiscard]] ::testing::AssertionResult PlayToLastScoreTable(MahjongSeatedGame& game) {
            for (int hand = 0; hand < kHandLimit; ++hand) {
                if (const ::testing::AssertionResult played = PlayToHandOver(game); !played) {
                    return played;
                }
                if (IsLastScoreTable(game)) {
                    return ::testing::AssertionSuccess();
                }
                SettleByPeople(game);
            }
            return ::testing::AssertionFailure() << "the match did not come to its last hand";
        }

        /// Four quiet hands and an empty wall: a hand that is over before a tile is played
        void LayDrawnHand(MahjongSeatedGame& game) {
            FixedWallSpec spec = SpecOf("1p 4p 7p 1s 4s 7s 1m 4m 7m 2s 8s Sw Ww", "");
            spec.liveAfterDeal = 0;
            game.GetMatch().Hand() = MakeModel(spec);
            game.AnnounceChange();
        }

    }  // namespace

    // ----- the record -----

    TEST(MahjongRatingRecordTest, ARecordIsThisTextAndReadsBack) {
        const RatingRecord record{1524, 3, -8, {3000, 2200, 1800, -1000}, 5};

        const SeatedRecord seated = MakeSeatedRecord(record);

        EXPECT_EQ(seated.data, R"({"format":2,"last":{"change":-8,"scores":[3000,2200,1800,-1000]},"matchHalves":5,"matches":3,"rating":1524})");
        EXPECT_EQ(seated.number, Optional<int64_t>(1524));
        const Optional<RatingRecord> read = ReadRatingRecord(seated.data);
        ASSERT_TRUE(read.has_value());
        EXPECT_TRUE(*read == record);
    }

    TEST(MahjongRatingRecordTest, AnythingElseIsNoRecord) {
        constexpr const char* kRefused[] = {
            "",
            "{",
            "[]",
            "{}",
            R"({"format":3,"last":{"change":0,"scores":[0,0,0,0]},"matchHalves":2,"matches":1,"rating":1500})",
            R"({"last":{"change":0,"scores":[0,0,0,0]},"matchHalves":2,"matches":1,"rating":1500})",
            R"({"format":2,"last":{"change":0,"scores":[0,0,0,0]},"matches":1,"rating":1500})",
            R"({"format":2,"last":{"change":0,"scores":[0,0,0,0]},"matchHalves":-1,"matches":1,"rating":1500})",
            R"({"format":2,"last":{"change":0,"scores":[0,0,0,0]},"matchHalves":2000000001,"matches":1,"rating":1500})",
            R"({"format":2,"matchHalves":2,"matches":1,"rating":1500})",
            R"({"format":2,"last":{"change":0,"scores":[0,0,0]},"matchHalves":2,"matches":1,"rating":1500})",
            R"({"format":2,"last":{"change":0,"scores":[0,0,0,"0"]},"matchHalves":2,"matches":1,"rating":1500})",
            R"({"format":2,"last":{"change":0,"scores":[0,0,0,3000000000]},"matchHalves":2,"matches":1,"rating":1500})",
            R"({"format":2,"last":{"change":100000,"scores":[0,0,0,0]},"matchHalves":2,"matches":1,"rating":1500})",
            R"({"format":2,"last":{"change":0,"scores":[0,0,0,0]},"matchHalves":2,"matches":-1,"rating":1500})",
            R"({"format":2,"last":{"change":0,"scores":[0,0,0,0]},"matchHalves":2,"matches":1,"rating":99})",
            R"({"format":2,"last":{"change":0,"scores":[0,0,0,0]},"matchHalves":2,"matches":1,"rating":10000})",
            R"({"format":2,"last":{"change":0,"scores":[0,0,0,0]},"matchHalves":2,"matches":1,"rating":1500.5})",
            kRetired,
        };
        for (const char* text : kRefused) {
            EXPECT_FALSE(ReadRatingRecord(text).has_value()) << text;
        }
    }

    TEST(MahjongRatingRecordTest, OnlyAWholeRecordOfTheFormerFormatIsRetired) {
        EXPECT_TRUE(IsRetiredRatingRecord(kRetired));
        EXPECT_FALSE(IsRetiredRatingRecord(MakeSeatedRecord(RatingRecord{}).data));
        constexpr const char* kNotRetired[] = {
            "",
            "{",
            "{}",
            kUnreadable,
            R"({"format":1,"matches":1,"rating":1500})",
            R"({"format":1,"last":{"change":0,"scores":[0,0,0,0]},"matches":1,"rating":99})",
            R"({"format":3,"last":{"change":0,"scores":[0,0,0,0]},"matches":1,"rating":1500})",
        };
        for (const char* text : kNotRetired) {
            EXPECT_FALSE(IsRetiredRatingRecord(text)) << text;
        }
    }

    // ----- the result of a match -----

    TEST(MahjongRatingResultTest, AResultIsThisTextAndReadsBack) {
        RatingMatchResult result = Decided({3000, 2200, 1800, -1000});
        result.computerPlayed = {false, true, false, true};

        const String text = TextOf(result);

        EXPECT_EQ(text, R"({"computerPlayed":[false,true,false,true],"decided":true,"hands":8,"level":3,"rules":"classic","scores":[3000,2200,1800,-1000]})");
        const Optional<RatingMatchResult> read = ReadRatingMatchResult(text);
        ASSERT_TRUE(read.has_value());
        EXPECT_TRUE(*read == result);
    }

    // ----- what counts -----

    TEST(MahjongRatingRuleTest, ARiichiMatchRatesNobody) {
        for (const int hands : {4, 8}) {
            MahjongSeatedGame game = StartedGame(kSeed, Format(R"({{"hands":{},"level":{},"rules":"riichi"}})", hands, kLevel));
            ASSERT_TRUE(PlayToLastScoreTable(game)) << hands;
            const RatingMatchResult result = ResultOf(game);
            ASSERT_EQ(result.rules, "riichi") << hands;
            Records records;

            EXPECT_FALSE(Rate(MatchOf(result, Person('a'), Person('b'), Computer(), Computer()), records)) << hands;

            for (const SeatedRecord& record : records) {
                ExpectUntouched(record);
            }
        }
    }

    TEST(MahjongRatingRuleTest, AComputerIsAnOpponentAtTheRatingOfItsLevelAndKeepsNothing) {
        Records records;

        ASSERT_TRUE(Rate(MatchOf(Decided(), Person('a'), Computer(), Computer(), Computer()), records));

        const RatingChanges expected = RateMatchByPoints({AccountSeat(3000), ComputerSeat(2200), ComputerSeat(1800), ComputerSeat(1000)}, kRoomMatch);
        const RatingRecord record = RecordOf(records[0]);
        EXPECT_TRUE(record == (RatingRecord{expected[0].rating, 1, expected[0].change, kPlaces, MatchHalvesOf(kShortMatchHands)}));
        EXPECT_GT(record.lastChange, 0);
        for (int seat = 1; seat < kSeatCount; ++seat) {
            ExpectUntouched(records[static_cast<size_t>(seat)]);
        }
    }

    TEST(MahjongRatingRuleTest, AccountsAreRatedByTheirPointsAndAShortMatchCountsAHalf) {
        Records records;

        ASSERT_TRUE(Rate(MatchOf(Decided(), Person('a'), Person('b'), Person('c'), Person('d')), records));

        // Over 8 hands at 7.90 points a hand to a level: the pairs of the first show 950, 1424 and 2374 (the last held to 1500), k 0.10, half
        const Array<int, kSeatCount> changes = {65, 16, -16, -65};
        for (size_t seat = 0; seat < records.size(); ++seat) {
            EXPECT_TRUE(RecordOf(records[seat]) == (RatingRecord{1500 + changes[seat], 1, changes[seat], kPlaces, 1})) << "seat " << seat;
        }
    }

    TEST(MahjongRatingRuleTest, AFullMatchCountsTwoHalves) {
        Records records;
        RatingMatchResult result = Decided();
        result.hands = kFullMatchHands;

        ASSERT_TRUE(Rate(MatchOf(result, Person('a'), Person('b'), Computer(), Computer()), records));

        EXPECT_EQ(RecordOf(records[0]).matchHalves, 2);
        EXPECT_EQ(RecordOf(records[1]).matchHalves, 2);
    }

    TEST(MahjongRatingRuleTest, AGuestIsInNoPairAndGetsNoRecord) {
        Records records;

        ASSERT_TRUE(Rate(MatchOf(Decided(), Person('a'), Guest(), Person('b'), Guest(SeatedSeatEnd::Left)), records));

        EXPECT_EQ(RecordOf(records[0]).rating, 1524);
        EXPECT_EQ(RecordOf(records[2]).rating, 1476);
        ExpectUntouched(records[1]);
        ExpectUntouched(records[3]);
    }

    TEST(MahjongRatingRuleTest, ARecordIsCountedOnFromWhatItHolds) {
        Records records;
        records[0] = MakeSeatedRecord(RatingRecord{1600, 2 * kNewAccountMatches, 12, {}, 4 * kNewAccountMatches});

        ASSERT_TRUE(Rate(MatchOf(Decided(), Person('a'), Person('b'), Guest(), Guest()), records));

        RatingSeat settled = AccountSeat(3000);
        settled.rating = 1600;
        settled.matchHalves = 4 * kNewAccountMatches;
        RatingSeat guest;
        const RatingChanges expected = RateMatchByPoints({settled, AccountSeat(2200), guest, guest}, kRoomMatch);
        EXPECT_TRUE(RecordOf(records[0]) == (RatingRecord{expected[0].rating, 2 * kNewAccountMatches + 1, expected[0].change, kPlaces, 4 * kNewAccountMatches + 1}));
        EXPECT_TRUE(RecordOf(records[1]) == (RatingRecord{expected[1].rating, 1, expected[1].change, kPlaces, 1}));
        // k 0.02 for the settled one: 0.02 * 0.5 * (937.5 - 100) / 3
        EXPECT_EQ(expected[0].change, 3);
    }

    TEST(MahjongRatingRuleTest, ARetiredRecordIsNeverPlayedAndIsWrittenOver) {
        Records records;
        records[0] = SeatedRecord{kRetired, 1900};
        Records fresh;

        ASSERT_TRUE(Rate(MatchOf(Decided(), Person('a'), Person('b'), Person('c'), Person('d')), records));
        ASSERT_TRUE(Rate(MatchOf(Decided(), Person('a'), Person('b'), Person('c'), Person('d')), fresh));

        EXPECT_EQ(records[0].data, fresh[0].data);
        EXPECT_EQ(records[0].number, fresh[0].number);
        EXPECT_EQ(RecordOf(records[0]).matches, 1);
    }

    TEST(MahjongRatingRuleTest, ARetiredRecordOfASeatWithNoCountedPairStaysAsItCame) {
        Records records;
        records[0] = SeatedRecord{kRetired, 1900};

        ASSERT_TRUE(Rate(MatchOf(Decided(), Person('a'), Guest(), Guest(), Guest()), records));

        ExpectUntouched(records[0], SeatedRecord{kRetired, 1900});
    }

    TEST(MahjongRatingRuleTest, ARecordThatCannotBeReadIsLeftByteForByteAndIsNotCounted) {
        Records records;
        records[0].data = kUnreadable;
        records[0].number = 1900;

        ASSERT_TRUE(Rate(MatchOf(Decided(), Person('a'), Person('b'), Person('c'), Guest()), records));

        const SeatedRecord kept{kUnreadable, 1900};
        ExpectUntouched(records[0], kept);
        EXPECT_EQ(RecordOf(records[1]).rating, 1508);
        EXPECT_EQ(RecordOf(records[2]).rating, 1492);
    }

    TEST(MahjongRatingRuleTest, ASeatWithNoCountedPairKeepsItsRecordAsItCame) {
        Records records;
        records[0] = MakeSeatedRecord(RatingRecord{1600, 4, 12, {1, 2, 3, 4}, 8});
        const SeatedRecord before = records[0];

        ASSERT_TRUE(Rate(MatchOf(Decided(), Person('a'), Guest(), Guest(), Guest()), records));
        ExpectUntouched(records[0], before);

        Records empty;
        ASSERT_TRUE(Rate(MatchOf(Decided(), Person('a'), Guest(), Guest(), Guest()), empty));
        ExpectUntouched(empty[0]);
    }

    TEST(MahjongRatingRuleTest, WhoLeftOrIsAwayOverAFixedResultKeepsItsPlace) {
        for (const SeatedSeatEnd end : {SeatedSeatEnd::Away, SeatedSeatEnd::Left}) {
            Records records;

            ASSERT_TRUE(Rate(MatchOf(Decided(), Person('a', end), Person('b'), Person('c'), Person('d')), records));

            EXPECT_EQ(RecordOf(records[0]).lastChange, 65);
            EXPECT_EQ(RecordOf(records[1]).lastChange, 16);
            EXPECT_EQ(RecordOf(records[3]).lastChange, -65);
        }
    }

    TEST(MahjongRatingRuleTest, WhoLeftAfterAComputerPlayedItsLastHandDeserted) {
        for (const SeatedSeatEnd end : {SeatedSeatEnd::Away, SeatedSeatEnd::Left}) {
            RatingMatchResult result = Decided();
            result.computerPlayed[0] = true;
            Records records;

            ASSERT_TRUE(Rate(MatchOf(result, Person('a', end), Person('b'), Computer(), Computer()), records));

            const RatingChanges expected = RateMatchByPoints({AccountSeat(3000, true), AccountSeat(2200), ComputerSeat(1800), ComputerSeat(1000)}, kRoomMatch);
            EXPECT_EQ(RecordOf(records[0]).lastChange, expected[0].change);
            EXPECT_EQ(RecordOf(records[1]).lastChange, expected[1].change);
            // Three pairs of the loss, k 0.10, half a match
            EXPECT_EQ(RecordOf(records[0]).lastChange, -50);
        }
    }

    TEST(MahjongRatingRuleTest, WhoStayedIsRatedByPlaceWhateverAComputerPlayedForIt) {
        RatingMatchResult result = Decided();
        result.computerPlayed = {true, true, true, true};
        Records records;

        ASSERT_TRUE(Rate(MatchOf(result, Person('a'), Person('b'), Person('c'), Person('d')), records));

        EXPECT_EQ(RecordOf(records[0]).lastChange, 65);
        EXPECT_EQ(RecordOf(records[3]).lastChange, -65);
    }

    TEST(MahjongRatingRuleTest, WhoLeftAMatchThatWasNotDecidedIsBelowTheComputersToo) {
        for (const SeatedSeatEnd end : {SeatedSeatEnd::Away, SeatedSeatEnd::Left}) {
            RatingMatchResult result = Decided();
            result.decided = false;
            Records records;

            ASSERT_TRUE(Rate(MatchOf(result, Person('a', end), Person('b', SeatedSeatEnd::Left), Computer(), Computer()), records));

            const RatingChanges expected = RateMatchByPoints({AccountSeat(3000, true), AccountSeat(2200, true), ComputerSeat(1800), ComputerSeat(1000)}, kRoomMatch);
            EXPECT_EQ(RecordOf(records[0]).lastChange, expected[0].change);
            EXPECT_EQ(RecordOf(records[1]).lastChange, expected[1].change);
            EXPECT_EQ(expected[0].change, -50);
            EXPECT_EQ(expected[1].change, -50);
        }
    }

    TEST(MahjongRatingRuleTest, TwoDesertersAtOneTableLoseTheFullLossAgainstEachOther) {
        RatingMatchResult result = Decided({1500, 1400, 1000, 900});
        result.decided = false;
        Records records;

        ASSERT_TRUE(Rate(MatchOf(result, Person('a', SeatedSeatEnd::Left), Person('b', SeatedSeatEnd::Left), Guest(), Guest()), records));

        // One counted pair of three: 0.10 * 0.5 * -1000 / 3
        EXPECT_EQ(RecordOf(records[0]).lastChange, -17);
        EXPECT_EQ(RecordOf(records[1]).lastChange, -17);
    }

    TEST(MahjongRatingRuleTest, WhoIsAtTheTableOfAMatchThatWasNotDecidedIsNotCounted) {
        RatingMatchResult result = Decided();
        result.decided = false;
        Records records;

        ASSERT_TRUE(Rate(MatchOf(result, Person('a'), Person('b', SeatedSeatEnd::Left), Computer(), Guest()), records));

        ExpectUntouched(records[0]);
        RatingSeat absent;
        const RatingChanges expected = RateMatchByPoints({absent, AccountSeat(2200, true), ComputerSeat(1800), absent}, kRoomMatch);
        EXPECT_EQ(RecordOf(records[1]).lastChange, expected[1].change);
    }

    TEST(MahjongRatingRuleTest, OneAccountOnTwoSeatsStoresNothing) {
        Records records;

        EXPECT_FALSE(Rate(MatchOf(Decided(), Person('a'), Computer(), Person('a'), Computer()), records));
    }

    TEST(MahjongRatingRuleTest, AResultThatDoesNotReadOrHasNoComputerRatingsStoresNothing) {
        const SeatedMatch good = MatchOf(Decided(), Person('a'), Person('b'), Person('c'), Person('d'));
        Vector<String> results = {String(), String("[]"), String("{}")};
        RatingMatchResult unknownRules = Decided();
        unknownRules.rules = "house-of-nobody";
        results.push_back(TextOf(unknownRules));
        for (const int level : {0, kMaxLevel + 1}) {
            RatingMatchResult wrong = Decided();
            wrong.level = level;
            results.push_back(TextOf(wrong));
        }
        for (const int hands : {4, 12, 20}) {
            RatingMatchResult otherLength = Decided();
            otherLength.hands = hands;
            results.push_back(TextOf(otherLength));
        }
        results.push_back(R"({"computerPlayed":[false,false,false],"decided":true,"hands":8,"level":3,"rules":"classic","scores":[1,2,3,4]})");
        results.push_back(R"({"computerPlayed":[0,0,0,0],"decided":true,"hands":8,"level":3,"rules":"classic","scores":[1,2,3,4]})");
        results.push_back(R"({"computerPlayed":[false,false,false,false],"hands":8,"level":3,"rules":"classic","scores":[1,2,3,4]})");

        for (const String& text : results) {
            SeatedMatch match = good;
            match.result = text;
            Records records;
            EXPECT_FALSE(Rate(match, records)) << text.c_str();
            ExpectUntouched(records[0]);
        }

        SeatedMatch threeSeats = good;
        threeSeats.seats.pop_back();
        Records records;
        EXPECT_FALSE(Rate(threeSeats, records));
    }

    // ----- what the room game tells -----

    TEST(MahjongRatingGameTest, ThereIsNoResultBeforeTheStart) {
        const MahjongSeatedGame game;
        String text;
        JsonWriter writer(text);

        EXPECT_FALSE(game.WriteMatchResult(writer));
    }

    TEST(MahjongRatingGameTest, AMatchInProgressTellsItsSettingsAndIsNotDecided) {
        const MahjongSeatedGame game = StartedGame(kSeed, kLevelThreeOptions);

        const RatingMatchResult result = ResultOf(game);

        EXPECT_TRUE(result == (RatingMatchResult{String(kClassicRulesName), kShortMatchHands, kLevel, false, game.GetMatch().Scores(), kNobody}));
    }

    TEST(MahjongRatingGameTest, TheLastScoreTableIsDecidedAndTheFinishedMatchKeepsTheFlagsOfItsLastHand) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        ASSERT_TRUE(PlayToLastScoreTable(game));
        const uint64_t version = game.GetStateVersion();
        const SeatScores before = game.GetMatch().Scores();
        const int played = game.GetMatch().HandsPlayed();
        Match settled = game.GetMatch();
        ASSERT_TRUE(settled.EndHand().has_value());

        const RatingMatchResult table = ResultOf(game);

        EXPECT_TRUE(table.decided);
        EXPECT_TRUE(table.scores == settled.Scores());
        EXPECT_EQ(PhaseOfMatch(game.GetMatch()), SessionPhase::HandOver);
        EXPECT_EQ(game.GetStateVersion(), version);
        EXPECT_TRUE(game.GetMatch().Scores() == before);
        EXPECT_EQ(game.GetMatch().HandsPlayed(), played);
        EXPECT_FALSE(table.computerPlayed == kNobody);

        SettleByPeople(game);

        ASSERT_TRUE(game.IsFinished());
        EXPECT_TRUE(ResultOf(game) == table);
    }

    TEST(MahjongRatingGameTest, AComputersHandMoveMarksItsSeatUntilTheNextDeal) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        LayDrawnHand(game);
        // A computer's ready check is no move of the hand
        for (int seat = 0; seat < kSeatCount; ++seat) {
            ASSERT_TRUE(ComputerActionText(game, seat).has_value());
        }
        EXPECT_TRUE(ResultOf(game).computerPlayed == kNobody);
        SettleByPeople(game);

        const Seat mover = game.GetMatch().Hand().CurrentSeat();
        const Optional<String> action = ComputerActionText(game, mover);
        ASSERT_TRUE(action.has_value());
        ASSERT_TRUE(PerformSeatText(game, mover, *action).has_value());

        Array<bool, kSeatCount> expected{};
        expected[static_cast<size_t>(mover)] = true;
        EXPECT_TRUE(ResultOf(game).computerPlayed == expected);

        LayDrawnHand(game);
        EXPECT_TRUE(ResultOf(game).computerPlayed == expected) << "the flags are the hand's until it is settled";
        SettleByPeople(game);
        EXPECT_TRUE(ResultOf(game).computerPlayed == kNobody);
    }

    TEST(MahjongRatingGameTest, ANewStartClearsTheFlagsAndARefusedOneKeepsThem) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        ASSERT_TRUE(StepOnce(game));
        const RatingMatchResult played = ResultOf(game);
        ASSERT_FALSE(played.computerPlayed == kNobody);

        const BECore::Tests::JsonDoc wrong(R"({"hands":5})");
        EXPECT_FALSE(game.Start(kSeed, wrong).has_value());
        EXPECT_TRUE(ResultOf(game) == played);

        const BECore::Tests::JsonDoc options(kShortMatchOptions);
        ASSERT_TRUE(game.Start(kSeed, options).has_value());
        EXPECT_TRUE(ResultOf(game).computerPlayed == kNobody);
    }

}  // namespace BECore::Mahjong::Tests
