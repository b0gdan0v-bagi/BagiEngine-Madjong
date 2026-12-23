#include <Mahjong/Table/MoveText.h>
#include <Mahjong/Table/SeatName.h>
#include <tests/HandTestSupport.h>
#include <tests/StringsTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        /// Rules under which a concealed kong lies open.
        RuleSet OpenKongRules() {
            RuleSet rules;
            rules.shownConcealedKong = true;
            return rules;
        }

        String En(const HandMove& move, Wind wind, const RuleSet& rules = {}) {
            return MoveText(ShippedWords(), move, wind, rules);
        }

        String Ru(const HandMove& move, Wind wind, const RuleSet& rules = {}) {
            return MoveText(ShippedWords("ru"_intern), move, wind, rules);
        }

        HandMove Discard(Seat seat, const char* tile, bool declaring = false) {
            return HandMove{.kind = MoveKind::Discard, .seat = seat, .tile = T(tile), .declaredCalling = declaring};
        }

        HandMove Claim(MoveKind kind, Seat seat, const char* tile, Seat from) {
            return HandMove{.kind = kind, .seat = seat, .tile = T(tile), .from = from, .meld = 0};
        }

        HandMove ConcealedKong(Seat seat) {
            return HandMove{.kind = MoveKind::ConcealedKong, .seat = seat, .meld = 1};
        }

        HandMove UpgradeKong(Seat seat, const char* tile) {
            return HandMove{.kind = MoveKind::UpgradeKong, .seat = seat, .tile = T(tile), .meld = 0};
        }

        Vector<HandMove> EveryMove() {
            return {Discard(1, "5p"), Discard(2, "Ew", true), Claim(MoveKind::ClaimChow, 2, "4s", 1), Claim(MoveKind::ClaimPung, 3, "Rd", 1), Claim(MoveKind::ClaimKong, 0, "9m", 2),
                    ConcealedKong(3), UpgradeKong(1, "F1")};
        }

    }  // namespace

    TEST(MoveTextTest, EnglishSentences) {
        EXPECT_EQ(En(Discard(1, "5p"), Wind::South), "Seat 2 (South) discarded 5 Dots");
        EXPECT_EQ(En(Discard(2, "Ew", true), Wind::West), "Seat 3 (West) discarded East Wind and declared a ready hand");
        EXPECT_EQ(En(Claim(MoveKind::ClaimChow, 2, "4s", 1), Wind::West), "Seat 3 (West) claimed 4 Bamboo for a chow");
        EXPECT_EQ(En(Claim(MoveKind::ClaimPung, 3, "Rd", 1), Wind::North), "Seat 4 (North) claimed Red Dragon for a pung");
        EXPECT_EQ(En(Claim(MoveKind::ClaimKong, 0, "9m", 2), Wind::East), "Seat 1 (East) claimed 9 Characters for a kong");
        EXPECT_EQ(En(ConcealedKong(3), Wind::North), "Seat 4 (North) declared a concealed kong");
        EXPECT_EQ(En(UpgradeKong(1, "F1"), Wind::South), "Seat 2 (South) added Flower 1 to a pung to make a kong");
    }

    TEST(MoveTextTest, RussianSentences) {
        EXPECT_EQ(Ru(Discard(1, "5p"), Wind::South), "Место 2 (Юг) сбросило Круги 5");
        EXPECT_EQ(Ru(Discard(2, "Ew", true), Wind::West), "Место 3 (Запад) сбросило Ветер: Восток и объявило заявку");
        EXPECT_EQ(Ru(Claim(MoveKind::ClaimChow, 2, "4s", 1), Wind::West), "Место 3 (Запад) взяло Бамбук 4 в чи");
        EXPECT_EQ(Ru(Claim(MoveKind::ClaimPung, 3, "Rd", 1), Wind::North), "Место 4 (Север) взяло Красный дракон в пун");
        EXPECT_EQ(Ru(Claim(MoveKind::ClaimKong, 0, "9m", 2), Wind::East), "Место 1 (Восток) взяло Знаки 9 в конг");
        EXPECT_EQ(Ru(ConcealedKong(3), Wind::North), "Место 4 (Север) выложило скрытый конг");
        EXPECT_EQ(Ru(UpgradeKong(1, "F1"), Wind::South), "Место 2 (Юг) добавило Цветок 1 к пуну, получился конг");
    }

    TEST(MoveTextTest, EveryKindIsWordedInEveryLanguageWithNoPlaceholderLeftAndTheKindsAreDistinct) {
        const PoolString languages[] = {"en"_intern, "ru"_intern};
        for (const PoolString language : languages) {
            SCOPED_TRACE(language.ToStringView().data());
            const UIStrings& strings = ShippedWords(language);
            Set<String> sentences;
            for (const HandMove& move : EveryMove()) {
                const String text = MoveText(strings, move, Wind::South, {});
                EXPECT_FALSE(text.empty());
                EXPECT_EQ(text.find('{'), String::npos) << text;
                EXPECT_EQ(text.find('}'), String::npos) << text;
                EXPECT_EQ(text.find("move."), String::npos) << "the key is missing: " << text;
                EXPECT_NE(text.find(SeatName(strings, move.seat, Wind::South)), String::npos) << text << " names its seat";
                sentences.insert(text);
            }
            EXPECT_EQ(sentences.size(), EveryMove().size());
        }
    }

    TEST(MoveTextTest, TheSentencesOfAClaimNameTheTileAndTheConcealedKongNamesNone) {
        for (const UIStrings* strings : {&ShippedWords(), &ShippedWords("ru"_intern)}) {
            const HandMove concealed = ConcealedKong(2);
            const String kong = MoveText(*strings, concealed, Wind::West, {});
            for (const char* word : {"Dots", "Bamboo", "Characters", "Dragon", "Wind", "Круги", "Бамбук", "Знаки", "дракон", "Ветер"}) {
                EXPECT_EQ(kong.find(word), String::npos) << kong;
            }
            // A concealed kong carries a tile in no case: even a move that has one says none
            HandMove withTile = concealed;
            withTile.tile = T("5p");
            EXPECT_EQ(MoveText(*strings, withTile, Wind::West, {}), kong);
        }
    }

    TEST(MoveTextTest, AConcealedKongThatLiesOpenNamesItsTile) {
        HandMove move = ConcealedKong(2);
        move.tile = T("5p");
        EXPECT_EQ(En(move, Wind::West, OpenKongRules()), "Seat 3 (West) declared a concealed kong of 5 Dots");
        EXPECT_EQ(Ru(move, Wind::West, OpenKongRules()), "Место 3 (Запад) выложило скрытый конг: Круги 5");
    }

    TEST(MoveTextTest, TheRussianWordsKeepTheirOrderOfTheTranslation) {
        const String chow = Ru(Claim(MoveKind::ClaimChow, 1, "1s", 0), Wind::South);
        ASSERT_NE(chow.find("Бамбук 1"), String::npos) << chow;
        ASSERT_NE(chow.find("в чи"), String::npos) << chow;
        EXPECT_LT(chow.find("Бамбук 1"), chow.find("в чи")) << chow;
        const String upgrade = Ru(UpgradeKong(1, "5p"), Wind::South);
        ASSERT_NE(upgrade.find("Круги 5"), String::npos) << upgrade;
        ASSERT_NE(upgrade.find("к пуну"), String::npos) << upgrade;
        EXPECT_LT(upgrade.find("Круги 5"), upgrade.find("к пуну")) << upgrade;
    }

    TEST(MoveTextTest, AMoveOfNoSeatSaysNothing) {
        HandMove none;
        none.seat = kNoSeat;
        EXPECT_TRUE(MoveText(ShippedWords(), none, Wind::East, {}).empty());
        none.seat = kSeatCount;
        EXPECT_TRUE(MoveText(ShippedWords("ru"_intern), none, Wind::East, {}).empty());
    }

    TEST(MoveTextTest, ADiscardOfNoTileStillSaysWhoDidIt) {
        HandMove move = Discard(0, "5p");
        move.tile = Tile{};
        EXPECT_EQ(En(move, Wind::East), "Seat 1 (East) discarded No tile");
    }

}  // namespace BECore::Mahjong::Tests
