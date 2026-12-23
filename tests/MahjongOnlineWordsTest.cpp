#include <BECore/File/TextReader.h>
#include <Common/Printers.h>
#include <Common/TestFiles.h>
#include <Mahjong/Online/OnlineWords.h>
#include <Mahjong/Table/Words.h>
#include <gtest/gtest.h>
#include <tests/StringsTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        /// The text of every key of one language of the shipped file.
        Map<String, String> TextsOf(const String& language) {
            Map<String, String> texts;
            for (const LanguageEntries& entries : ReadShippedEntries()) {
                if (entries.id == language) {
                    for (const StringEntry& entry : entries.entries) {
                        texts[entry.key] = entry.text;
                    }
                }
            }
            return texts;
        }

        Set<String> PlaceholdersAllowedFor(const String& key) {
            if (key == kOnlineUnknownKey.data()) {
                return {"code"};
            }
            if (key == kOnlineLobbyRulesKey.data() || key == kOnlineLobbyRulesUnratedKey.data()) {
                return {"rules", "text"};
            }
            if (key == kOnlineLobbyTurnLimitKey.data()) {
                return {"n", "text"};
            }
            if (key == kOnlineTimeLeftKey.data()) {
                return {"n"};
            }
            if (key == kOnlineReadyAndKey.data()) {
                return {"ready", "text"};
            }
            if (key == kOnlineMatchRatingKey.data()) {
                return {"rating", "change"};
            }
            if (key == kOnlineMatchRatingAndKey.data()) {
                return {"rating", "tally"};
            }
            if (key == kOnlineHostLevelRatingKey.data()) {
                return {"n", "rating"};
            }
            return {};
        }

        /// Every key of `OnlineWords.h`, the codes' and the fixed ones.
        Set<String> AllOnlineKeys() {
            Set<String> keys;
            for (const OnlineCodeWord& word : kKnownOnlineCodes) {
                keys.insert(String(word.key));
            }
            for (const StringView key : kFixedOnlineKeys) {
                keys.insert(String(key));
            }
            return keys;
        }

        /// The text of every `StringView k...Key = "online.…"` line of `OnlineWords.h`, read from the source tree like the shipped strings.
        Set<String> FixedKeyLiteralsOfTheHeader() {
            const Path header = Path(__FILE__).Parent().Parent() / "src" / "Mahjong" / "Online" / "OnlineWords.h";
            const String source = BECore::Tests::ReadFile(header);
            TextReader reader(source);
            const String declaration = "inline constexpr StringView k";
            const String keyPrefix = "Key = \"online.";
            Set<String> literals;
            while (const Optional<StringView> next = reader.ReadLine()) {
                const String line(next->data(), next->size());
                const size_t start = line.find(declaration);
                const size_t equals = start == String::npos ? String::npos : line.find(keyPrefix, start);
                if (equals == String::npos) {
                    continue;
                }
                const size_t open = line.find('"', equals);
                const size_t close = line.find('"', open + 1);
                if (close != String::npos) {
                    literals.insert(line.substr(open + 1, close - open - 1));
                }
            }
            return literals;
        }

    }  // namespace

    TEST(MahjongOnlineWords, EveryKnownCodeHasAKeyInBothLanguagesWithOnlyTheDocumentedPlaceholders) {
        const Map<String, String> en = TextsOf("en");
        const Map<String, String> ru = TextsOf("ru");
        ASSERT_FALSE(en.empty());
        ASSERT_FALSE(ru.empty());

        for (const String& key : AllOnlineKeys()) {
            ASSERT_TRUE(en.contains(key)) << key << " is missing in en";
            ASSERT_TRUE(ru.contains(key)) << key << " is missing in ru";
            EXPECT_EQ(PlaceholderNames(en.at(key)), PlaceholdersAllowedFor(key)) << key;
            EXPECT_EQ(PlaceholderNames(ru.at(key)), PlaceholdersAllowedFor(key)) << key;
        }
    }

    TEST(MahjongOnlineWords, EveryFixedKeyOfTheHeaderIsHeldByTheArray) {
        const Set<String> literals = FixedKeyLiteralsOfTheHeader();
        // A scan that finds none has the wrong path or the wrong pattern
        ASSERT_GE(literals.size(), size_t{1}) << "OnlineWords.h was not read";

        Set<String> held;
        for (const StringView key : kFixedOnlineKeys) {
            EXPECT_TRUE(held.insert(String(key)).second) << String(key) << " is in kFixedOnlineKeys twice";
            EXPECT_TRUE(literals.contains(String(key))) << String(key) << " is in kFixedOnlineKeys but is no fixed key of the header";
        }
        Set<String> ofTheCodes;
        for (const OnlineCodeWord& word : kKnownOnlineCodes) {
            ofTheCodes.insert(String(word.key));
        }
        for (const String& literal : literals) {
            EXPECT_TRUE(held.contains(literal) || ofTheCodes.contains(literal)) << literal << " is a fixed key of OnlineWords.h that kFixedOnlineKeys does not hold";
        }
    }

    TEST(MahjongOnlineWords, EveryCodeOfTheRoomLayersIsInTheTable) {
        const StringView codes[] = {
            RoomErrors::kBadMessage,
            RoomErrors::kUnsupportedVersion,
            RoomErrors::kMessageTooLarge,
            RoomErrors::kRateLimited,
            RoomErrors::kUnknownGame,
            RoomErrors::kUnknownRoom,
            RoomErrors::kRoomFull,
            RoomErrors::kNotInRoom,
            RoomErrors::kAlreadyInRoom,
            RoomErrors::kNotHost,
            RoomErrors::kGameStarted,
            RoomErrors::kNotStarted,
            RoomErrors::kSeatTaken,
            RoomErrors::kInvalidSeat,
            RoomErrors::kStaleAction,
            RoomErrors::kIllegalAction,
            RoomErrors::kNotYourTurn,
            RoomErrors::kBadName,
            RoomErrors::kBadToken,
            RoomErrors::kTooManyRooms,
            RoomErrors::kTurnLimitRefused,
            RoomErrors::kInternalError,
            RoomErrors::kBadTicket,
            RoomErrors::kTicketExpired,
            RoomErrors::kTicketUsed,
            RoomErrors::kAccountInRoom,
            RoomErrors::kNoRecords,
            RoomErrors::kNoAccount,
            RoomErrors::kStorageUnavailable,
            ControlErrors::kInvalidParams,
            RoomClientErrors::kWrongState,
            RoomClientErrors::kTransportUnavailable,
            RoomClientErrors::kConnectFailed,
            RoomClientErrors::kBadServerMessage,
            RoomClientErrors::kInvalidSession,
            RoomClientCloseReasons::kRoomGone,
            RoomClientCloseReasons::kReplaced,
            RoomClientCloseReasons::kGaveUp,
            RoomClientCloseReasons::kConnectTimeout,
            OnlineCodes::kTooManyFailedJoins,
            OnlineCodes::kServerFull,
            OnlineCodes::kIdle,
            OnlineCodes::kRoomClosed,
            OnlineCodes::kRoomFinished,
        };
        for (const StringView code : codes) {
            EXPECT_NE(OnlineErrorKey(code), kOnlineUnknownKey) << String(code);
        }
        EXPECT_EQ(OnlineErrorKey(RoomClientCloseReasons::kRateLimited), OnlineErrorKey(RoomErrors::kRateLimited));
        // A code is listed once
        Set<String> seen;
        for (const OnlineCodeWord& word : kKnownOnlineCodes) {
            EXPECT_TRUE(seen.insert(String(word.code)).second) << String(word.code) << " is listed twice";
        }
    }

    TEST(MahjongOnlineWords, AnUnknownCodeGoesToTheUnknownKeyAndNamesTheCode) {
        EXPECT_EQ(OnlineErrorKey("from_a_newer_server"), kOnlineUnknownKey);
        EXPECT_EQ(OnlineErrorKey(""), kOnlineUnknownKey);

        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());
        ForEachLanguage(strings, [&](PoolString) {
            const String text = OnlineNoticeText(strings, OnlineErrorKey("from_a_newer_server"), "from_a_newer_server");
            EXPECT_NE(String(text).find("from_a_newer_server"), String::npos) << String(text);
            EXPECT_EQ(String(text).find('{'), String::npos) << String(text);
        });
    }

    TEST(MahjongOnlineWords, OnlyStaleActionIsSilent) {
        EXPECT_TRUE(IsSilentOnlineCode(RoomErrors::kStaleAction));
        for (const OnlineCodeWord& word : kKnownOnlineCodes) {
            if (word.code != RoomErrors::kStaleAction) {
                EXPECT_FALSE(IsSilentOnlineCode(word.code)) << String(word.code);
            }
        }
        EXPECT_FALSE(IsSilentOnlineCode("unheard_of"));
    }

    TEST(MahjongOnlineWords, EveryKeyIsShownAsAWordInBothLanguages) {
        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());
        ForEachLanguage(strings, [&](PoolString language) {
            for (const String& key : AllOnlineKeys()) {
                const String text = OnlineNoticeText(strings, key, "x");
                EXPECT_NE(String(text), key) << language.ToStringView().data() << ": " << key << " has no text";
                EXPECT_FALSE(text.empty()) << key;
            }
        });
    }

    TEST(MahjongOnlineWords, ALineOfTheLobbyNamesTheRulesAndTheTurnTimeOnlyWhenTheRoomHasThem) {
        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());
        ForEachLanguage(strings, [&](PoolString language) {
            const bool russian = language == "ru"_intern;
            EXPECT_EQ(OnlineLobbyLine(strings, "", 0, "{rules} {n}"), "{rules} {n}");
            EXPECT_EQ(OnlineLobbyLine(strings, "hong-kong", 0, "abc"), (russian ? "Правила: Гонконг. abc" : "Rules: Hong Kong. abc"));
            EXPECT_EQ(OnlineLobbyLine(strings, "", 30, "abc"), (russian ? "Ход: 30 с. abc" : "Turn: 30 s. abc"));
            EXPECT_EQ(OnlineLobbyLine(strings, "hong-kong", 45, "abc"), (russian ? "Правила: Гонконг. Ход: 45 с. abc" : "Rules: Hong Kong. Turn: 45 s. abc"));
            EXPECT_EQ(OnlineLobbyLine(strings, "riichi", 45, "abc"), (russian ? "Правила: Риичи, без рейтинга. Ход: 45 с. abc" : "Rules: Riichi, unrated. Turn: 45 s. abc"));
        });
    }

    TEST(MahjongOnlineWords, TheCaptionOfALevelNamesWhatAComputerOfItIsRatedInBothLanguages) {
        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());
        ForEachLanguage(strings, [&](PoolString language) {
            const bool russian = language == "ru"_intern;
            EXPECT_EQ(OnlineLevelRatingText(strings, 1), russian ? "Уровень 1 играет как рейтинг 1300" : "Level 1 plays like a rating of 1300");
            EXPECT_EQ(OnlineLevelRatingText(strings, 3), russian ? "Уровень 3 играет как рейтинг 1500" : "Level 3 plays like a rating of 1500");
            EXPECT_EQ(OnlineLevelRatingText(strings, 8), russian ? "Уровень 8 играет как рейтинг 2000" : "Level 8 plays like a rating of 2000");
            for (int level = kMinLevel; level <= kMaxLevel; ++level) {
                const String caption = OnlineLevelRatingText(strings, level);
                EXPECT_FALSE(caption.empty()) << level;
                EXPECT_EQ(caption.find('{'), String::npos) << caption.c_str() << ": a placeholder is left";
            }
            EXPECT_EQ(OnlineLevelRatingText(strings, 3, "hong-kong"), OnlineLevelRatingText(strings, 3));
            EXPECT_EQ(OnlineLevelRatingText(strings, 3, "riichi"), russian ? "Матчи по этим правилам идут без рейтинга" : "Matches under these rules are unrated");
            EXPECT_TRUE(OnlineLevelRatingText(strings, kMinLevel - 1, "riichi").empty());
            EXPECT_TRUE(OnlineLevelRatingText(strings, kMinLevel - 1).empty());
            EXPECT_TRUE(OnlineLevelRatingText(strings, kMaxLevel + 1).empty());
        });
    }

    TEST(MahjongOnlineWords, SeatTextForEachKindInBothLanguages) {
        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());
        const StringView name = "Анна 🀄";

        ForEachLanguage(strings, [&](PoolString language) {
            const bool russian = language == "ru"_intern;
            const auto seat = [&](BECore::SeatKind kind, bool mine, bool connected, Optional<int> rating = {}, bool unrated = false) {
                return OnlineSeatText(strings, kind, kind == BECore::SeatKind::Human ? name : StringView(), mine, connected, rating, unrated);
            };
            EXPECT_EQ(seat(BECore::SeatKind::Empty, false, false), russian ? "Свободно" : "Empty");
            EXPECT_EQ(seat(BECore::SeatKind::Computer, false, false), russian ? "Компьютер" : "Computer");
            EXPECT_EQ(seat(BECore::SeatKind::Human, false, true), name);
            EXPECT_EQ(seat(BECore::SeatKind::Human, true, true), (russian ? "Анна 🀄 (вы)" : "Анна 🀄 (you)"));
            EXPECT_EQ(seat(BECore::SeatKind::Human, false, false), (russian ? "Анна 🀄 (не в сети)" : "Анна 🀄 (away)"));
            // Mine wins over away
            EXPECT_EQ(seat(BECore::SeatKind::Human, true, false), seat(BECore::SeatKind::Human, true, true));
            // A rating follows any text of a person, and a seat that is no person's has none
            EXPECT_EQ(seat(BECore::SeatKind::Human, false, true, 1512), "Анна 🀄, 1512");
            EXPECT_EQ(seat(BECore::SeatKind::Human, true, true, 1512), (russian ? "Анна 🀄 (вы), 1512" : "Анна 🀄 (you), 1512"));
            EXPECT_EQ(seat(BECore::SeatKind::Human, false, false, 1512), (russian ? "Анна 🀄 (не в сети), 1512" : "Анна 🀄 (away), 1512"));
            EXPECT_EQ(seat(BECore::SeatKind::Computer, false, true, 1512), russian ? "Компьютер" : "Computer");
            EXPECT_EQ(seat(BECore::SeatKind::Human, true, true, {}, true), (russian ? "Анна 🀄 (вы, без рейтинга)" : "Анна 🀄 (you, unrated)"));
        });
    }

    TEST(MahjongOnlineWords, TheRowOfTheStandingsJoinsTheOwnRatingWithTheCoachsTally) {
        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());
        const RatingRecord up{1524, 3, 24, {}};
        const RatingRecord down{1492, 3, -8, {}};
        const RatingRecord same{1500, 3, 0, {}};

        ForEachLanguage(strings, [&](PoolString language) {
            const bool russian = language == "ru"_intern;
            EXPECT_EQ(OnlineMatchOverLine(strings, std::nullopt, ""), "");
            EXPECT_EQ(OnlineMatchOverLine(strings, std::nullopt, "abc"), "abc");
            EXPECT_EQ(OnlineMatchOverLine(strings, up, ""), (russian ? "Рейтинг 1524 (+24)" : "Rating 1524 (+24)"));
            EXPECT_EQ(OnlineMatchOverLine(strings, down, ""), (russian ? "Рейтинг 1492 (-8)" : "Rating 1492 (-8)"));
            EXPECT_EQ(OnlineMatchOverLine(strings, same, ""), (russian ? "Рейтинг 1500 (+0)" : "Rating 1500 (+0)"));
            EXPECT_EQ(OnlineMatchOverLine(strings, up, "abc"), (russian ? "Рейтинг 1524 (+24). abc" : "Rating 1524 (+24). abc"));
        });
    }

}  // namespace BECore::Mahjong::Tests
