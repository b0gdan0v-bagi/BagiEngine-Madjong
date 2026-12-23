#include <BECore/Text/Utf8.h>
#include <Mahjong/Table/ActionButtons.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/HandTestSupport.h>
#include <tests/ScoreTableTestSupport.h>
#include <tests/StringsTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        Vector<HandAction> Claims(std::initializer_list<ClaimOption> options, bool pass = true) {
            Vector<HandAction> list;
            for (const ClaimOption& option : options) {
                list.push_back(HandAction::MakeClaim(option.kind, option.chowFirst));
            }
            if (pass) {
                list.push_back(HandAction::MakePass());
            }
            return list;
        }

        Vector<String> Pictured(const ActionButtons& buttons, ButtonKind kind) {
            Vector<String> tiles;
            const ButtonState& button = buttons[kind];
            for (int i = 0; i < button.tileCount; ++i) {
                tiles.emplace_back(ToString(button.tiles[static_cast<size_t>(i)]));
            }
            return tiles;
        }

        Vector<ButtonKind> Shown(const ActionButtons& buttons) {
            Vector<ButtonKind> shown;
            for (int i = 0; i < kButtonCount; ++i) {
                if (buttons.buttons[static_cast<size_t>(i)].shown) {
                    shown.push_back(static_cast<ButtonKind>(i));
                }
            }
            return shown;
        }

    }  // namespace

    TEST(ActionButtonsTest, EveryButtonHasItsOwnActionAndValueAndIsFoundByThem) {
        Set<Pair<String, String>> seen;
        Set<String> elements;
        for (int i = 0; i < kButtonCount; ++i) {
            const ButtonKind kind = static_cast<ButtonKind>(i);
            const ButtonSpec& spec = SpecOf(kind);
            EXPECT_TRUE(seen.insert({spec.action, spec.value}).second) << spec.element;
            EXPECT_TRUE(elements.insert(spec.element).second) << spec.element;
            const Optional<ButtonKind> found = ButtonOf(spec.action, spec.value);
            ASSERT_TRUE(found.has_value()) << spec.element;
            EXPECT_EQ(*found, kind) << spec.element;
        }
        EXPECT_FALSE(ButtonOf("MahjongClaimChow", "5").has_value());
        EXPECT_FALSE(ButtonOf("MahjongClaimPung", "0").has_value());
        EXPECT_FALSE(ButtonOf("MahjongClaimChow", "").has_value());
        EXPECT_FALSE(ButtonOf("MahjongWin", "1").has_value());
        EXPECT_FALSE(ButtonOf("Match3Reset", "").has_value());
        EXPECT_FALSE(ButtonOf("", "").has_value());
    }

    TEST(ActionButtonsTest, EveryButtonHasAWordKeyAndAHintKeyAndBothLanguagesHaveThem) {
        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());
        Set<String> hintKeys;
        for (int i = 0; i < kButtonCount; ++i) {
            const ButtonKind kind = static_cast<ButtonKind>(i);
            const ButtonSpec& spec = SpecOf(kind);
            ASSERT_NE(spec.wordKey, nullptr) << spec.element;
            ASSERT_NE(spec.hintKey, nullptr) << spec.element;
            EXPECT_EQ(String(spec.wordKey), Format("button.{}", EnumUtils<ButtonKind>::ToString(kind).data())) << "the key of the word is derived from the kind";
            EXPECT_EQ(HintKey(kind, RuleSet{}), StringView(spec.hintKey));
            EXPECT_GE(spec.maxTiles, 0) << spec.element;
            EXPECT_LE(spec.maxTiles, kMaxButtonTiles) << spec.element;
            hintKeys.insert(spec.hintKey);
            ForEachLanguage(strings, [&](PoolString language) {
                const String where = Format("{} in {}", spec.element, language.ToStringView().data());
                const String word = WordOf(strings, kind);
                const String hint = HintOf(strings, kind, RuleSet{});
                EXPECT_FALSE(word.empty()) << where;
                EXPECT_NE(word, String(spec.wordKey)) << where << ": the word is translated";
                EXPECT_FALSE(hint.empty()) << where;
                EXPECT_NE(hint, String(spec.hintKey)) << where << ": the hint is translated";
                EXPECT_LE(Utf8::CountCodePoints(hint), kMaxHintLength) << where;
                EXPECT_EQ(hint.find('{'), String::npos) << where << ": a hint has no placeholder";
            });
        }
        // The buttons of one sort explain themselves alike; every other sentence is its own
        EXPECT_EQ(hintKeys.size(), static_cast<size_t>(kButtonCount - (kPungButtons - 1) - (kChowButtons - 1) - (kConcealedKongButtons - 1) - (kUpgradeKongButtons - 1)));
        EXPECT_EQ(HintKey(ButtonKind::ClaimChow0, RuleSet{}), HintKey(ButtonKind::ClaimChow2, RuleSet{}));
        EXPECT_EQ(HintKey(ButtonKind::ConcealedKong0, RuleSet{}), HintKey(ButtonKind::ConcealedKong2, RuleSet{}));
        EXPECT_NE(HintKey(ButtonKind::Win, RuleSet{}), HintKey(ButtonKind::ClaimMahjong, RuleSet{}));
        EXPECT_NE(HintKey(ButtonKind::ClaimPung, RuleSet{}), HintKey(ButtonKind::ClaimKong, RuleSet{}));
        EXPECT_NE(HintKey(ButtonKind::ConcealedKong0, RuleSet{}), HintKey(ButtonKind::UpgradeKong, RuleSet{}));
    }

    TEST(ActionButtonsTest, TheDeclareSentenceHasAnotherFormWhereAWinNeedsNoDeclaration) {
        RuleSet optional;
        optional.play.callingRequired = false;
        const ActionButtons buttons = MakeActionButtons({HandAction::MakeDiscard(T("1p"), true)}, std::nullopt, optional);
        EXPECT_EQ(buttons[ButtonKind::Declare].hintKey, HintKey(ButtonKind::Declare, optional));
        for (int i = 0; i < kButtonCount; ++i) {
            const ButtonKind kind = static_cast<ButtonKind>(i);
            EXPECT_EQ(HintKey(kind, optional) != HintKey(kind, RuleSet{}), kind == ButtonKind::Declare) << SpecOf(kind).element;
        }

        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());
        ForEachLanguage(strings, [&](PoolString language) {
            const String hint = HintOf(strings, ButtonKind::Declare, optional);
            EXPECT_NE(hint, HintOf(strings, ButtonKind::Declare, RuleSet{})) << language.ToStringView().data();
            EXPECT_NE(hint, "hint.Declare.optional") << language.ToStringView().data() << ": the hint is translated";
            EXPECT_LE(Utf8::CountCodePoints(hint), kMaxHintLength) << language.ToStringView().data();
        });
    }

    TEST(ActionButtonsTest, TheDeclareSentenceFollowsTheFormulaOfAPresetNotItsSwitch) {
        const RuleSet free = ClassicWithTable(R"(<win may="true" />)");
        const RuleSet selfDrawOnly = ClassicWithTable(R"x(<win may="call.callingDeclared || call.source == SelfDraw" />)x");

        EXPECT_EQ(HintKey(ButtonKind::Declare, free), "hint.Declare.optional");
        EXPECT_EQ(HintKey(ButtonKind::Declare, selfDrawOnly), "hint.Declare") << "some win still needs the declaration";
        const ActionButtons buttons = MakeActionButtons({HandAction::MakeDiscard(T("1p"), true)}, std::nullopt, free);
        EXPECT_EQ(buttons[ButtonKind::Declare].hintKey, "hint.Declare.optional");
    }

    TEST(ActionButtonsTest, TheHintsAreDistinctInEveryLanguage) {
        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());
        ForEachLanguage(strings, [&](PoolString language) {
            Set<String> hints;
            Set<String> keys;
            for (int i = 0; i < kButtonCount; ++i) {
                const ButtonKind kind = static_cast<ButtonKind>(i);
                const String hint = HintOf(strings, kind, RuleSet{});
                hints.insert(String(hint.data(), hint.size()));
                keys.insert(SpecOf(kind).hintKey);
            }
            EXPECT_EQ(hints.size(), keys.size()) << language.ToStringView().data();
        });
    }

    TEST(ActionButtonsTest, TheWordsAndTheMostTilesOfEachKind) {
        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());
        ASSERT_TRUE(strings.SetLanguage("en"_intern));
        const Pair<ButtonKind, const char*> words[] = {{ButtonKind::Win, "Mahjong!"},      {ButtonKind::ClaimMahjong, "Mahjong!"}, {ButtonKind::ClaimPung, "Pung"},
                                                       {ButtonKind::ClaimKong, "Kong"},    {ButtonKind::ClaimChow0, "Chow"},       {ButtonKind::ClaimChow2, "Chow"},
                                                       {ButtonKind::Pass, "Pass"},         {ButtonKind::ConcealedKong1, "Kong"},   {ButtonKind::UpgradeKong, "Add to pung"},
                                                       {ButtonKind::Declare, "Ready hand"}};
        for (const auto& [kind, word] : words) {
            EXPECT_EQ(WordOf(strings, kind), String(word)) << SpecOf(kind).element;
        }
        ASSERT_TRUE(strings.SetLanguage("ru"_intern));
        EXPECT_EQ(WordOf(strings, ButtonKind::ClaimPung), String("Пун"));
        EXPECT_EQ(WordOf(strings, ButtonKind::ClaimChow1), String("Чи"));
        EXPECT_EQ(WordOf(strings, ButtonKind::Pass), String("Пас"));
        EXPECT_EQ(HintOf(strings, ButtonKind::Pass, RuleSet{}), String("Пропустить сброшенную кость."));
        for (const ButtonKind kind : {ButtonKind::ClaimChow0, ButtonKind::ClaimChow1, ButtonKind::ClaimChow2}) {
            EXPECT_EQ(SpecOf(kind).maxTiles, 3) << SpecOf(kind).element;
        }
        for (const ButtonKind kind :
             {ButtonKind::ClaimMahjong, ButtonKind::ClaimPung, ButtonKind::ClaimKong, ButtonKind::ConcealedKong0, ButtonKind::ConcealedKong1, ButtonKind::ConcealedKong2, ButtonKind::UpgradeKong}) {
            EXPECT_EQ(SpecOf(kind).maxTiles, 1) << SpecOf(kind).element;
        }
        for (const ButtonKind kind : {ButtonKind::Win, ButtonKind::Pass, ButtonKind::Declare}) {
            EXPECT_EQ(SpecOf(kind).maxTiles, 0) << SpecOf(kind).element;
        }
    }

    TEST(ActionButtonsTest, TheStateOfTheButtonsHoldsNoLanguage) {
        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());
        const Vector<HandAction> list = Claims({{ClaimKind::Pung, Tile{}}, {ClaimKind::Chow, T("4p")}});
        ASSERT_TRUE(strings.SetLanguage("en"_intern));
        const ActionButtons english = MakeActionButtons(list, T("5p"), RuleSet{});
        ASSERT_TRUE(strings.SetLanguage("ru"_intern));
        const ActionButtons russian = MakeActionButtons(list, T("5p"), RuleSet{});

        EXPECT_EQ(english, russian) << "MakeActionButtons is pure: the same list gives the same buttons in any language";
    }

    TEST(ActionButtonsTest, AChowPicturesItsThreeTilesInOrder) {
        const ActionButtons buttons = MakeActionButtons(Claims({{ClaimKind::Chow, T("4p")}, {ClaimKind::Chow, T("7s")}}), T("5p"), RuleSet{});

        EXPECT_EQ(Pictured(buttons, ButtonKind::ClaimChow0), (Vector<String>{"4p", "5p", "6p"}));
        EXPECT_EQ(Pictured(buttons, ButtonKind::ClaimChow1), (Vector<String>{"7s", "8s", "9s"})) << "the chow at the end of a suit";
        EXPECT_EQ(buttons[ButtonKind::ClaimChow0].hintKey, HintKey(ButtonKind::ClaimChow0, RuleSet{}));
    }

    TEST(ActionButtonsTest, TheClaimsOfThePendingTilePictureIt) {
        const Vector<HandAction> list = Claims({{ClaimKind::Mahjong, Tile{}}, {ClaimKind::Kong, Tile{}}, {ClaimKind::Pung, Tile{}}});

        const ActionButtons buttons = MakeActionButtons(list, T("Rd"), RuleSet{});

        for (const ButtonKind kind : {ButtonKind::ClaimMahjong, ButtonKind::ClaimPung, ButtonKind::ClaimKong}) {
            EXPECT_EQ(Pictured(buttons, kind), Vector<String>{"Rd"}) << SpecOf(kind).element;
            EXPECT_EQ(buttons[kind].hintKey, HintKey(kind, RuleSet{}));
        }
        EXPECT_TRUE(Pictured(buttons, ButtonKind::Pass).empty());

        const ActionButtons unknown = MakeActionButtons(list, std::nullopt, RuleSet{});
        for (const ButtonKind kind : {ButtonKind::ClaimMahjong, ButtonKind::ClaimPung, ButtonKind::ClaimKong}) {
            EXPECT_TRUE(Pictured(unknown, kind).empty()) << SpecOf(kind).element << ": no pending tile, no picture";
            EXPECT_TRUE(unknown[kind].shown);
        }
    }

    TEST(ActionButtonsTest, TheKongsOfATurnPictureTheirTileAndTheOthersNone) {
        const ActionButtons buttons = MakeActionButtons({HandAction::MakeDiscard(T("1p"), true), HandAction::MakeDeclareWin(), HandAction::MakeConcealedKong(T("5p")),
                                                         HandAction::MakeConcealedKong(T("9m")), HandAction::MakeUpgradeKong(T("Ew"))},
                                                        T("3s"), RuleSet{});

        EXPECT_EQ(Pictured(buttons, ButtonKind::ConcealedKong0), Vector<String>{"5p"});
        EXPECT_EQ(Pictured(buttons, ButtonKind::ConcealedKong1), Vector<String>{"9m"});
        EXPECT_EQ(Pictured(buttons, ButtonKind::UpgradeKong), Vector<String>{"Ew"});
        EXPECT_TRUE(Pictured(buttons, ButtonKind::Win).empty());
        EXPECT_TRUE(Pictured(buttons, ButtonKind::Declare).empty());
        EXPECT_TRUE(buttons[ButtonKind::Declare].shown);
        EXPECT_EQ(buttons[ButtonKind::Declare].hintKey, HintKey(ButtonKind::Declare, RuleSet{}));
        EXPECT_FALSE(buttons[ButtonKind::Declare].hintKey.empty());
    }

    TEST(ActionButtonsTest, EveryShownButtonOfATurnHasItsHint) {
        const ActionButtons buttons =
            MakeActionButtons({HandAction::MakeDiscard(T("1p"), true), HandAction::MakeDeclareWin(), HandAction::MakeConcealedKong(T("5p")), HandAction::MakeUpgradeKong(T("Ew"))}, T("3s"), RuleSet{});

        for (int i = 0; i < kButtonCount; ++i) {
            const ButtonKind kind = static_cast<ButtonKind>(i);
            EXPECT_EQ(buttons[kind].hintKey, buttons[kind].shown ? HintKey(kind, RuleSet{}) : StringView{}) << SpecOf(kind).element;
        }
    }

    TEST(ActionButtonsTest, AButtonThatIsNotShownHasNoTilesAndNoHint) {
        const ActionButtons buttons = MakeActionButtons(Claims({{ClaimKind::Pung, Tile{}}}), T("5p"), RuleSet{});

        for (int i = 0; i < kButtonCount; ++i) {
            const ButtonState& button = buttons.buttons[static_cast<size_t>(i)];
            if (!button.shown) {
                EXPECT_EQ(button.tileCount, 0) << SpecOf(static_cast<ButtonKind>(i)).element;
                EXPECT_TRUE(button.hintKey.empty()) << SpecOf(static_cast<ButtonKind>(i)).element;
            } else {
                EXPECT_FALSE(button.hintKey.empty());
                EXPECT_LE(button.tileCount, SpecOf(static_cast<ButtonKind>(i)).maxTiles);
            }
        }
    }

    TEST(ActionButtonsTest, NoActionsShowNoButtons) {
        const ActionButtons buttons = MakeActionButtons({}, std::nullopt, RuleSet{});

        EXPECT_TRUE(Shown(buttons).empty());
        EXPECT_EQ(buttons, ActionButtons{});
    }

    TEST(ActionButtonsTest, DiscardsAreNoButtonsAndDeclareNeedsADeclaringDiscard) {
        Vector<HandAction> plain{HandAction::MakeDiscard(T("1p")), HandAction::MakeDiscard(T("2p"))};
        EXPECT_TRUE(Shown(MakeActionButtons(plain, std::nullopt, RuleSet{})).empty());

        plain.push_back(HandAction::MakeDiscard(T("2p"), true));
        plain.push_back(HandAction::MakeDiscard(T("3p"), true));
        EXPECT_EQ(Shown(MakeActionButtons(plain, std::nullopt, RuleSet{})), Vector<ButtonKind>{ButtonKind::Declare});
    }

    TEST(ActionButtonsTest, TheWinAndTheKongsOfAnOwnTurn) {
        const Vector<HandAction> list{HandAction::MakeDiscard(T("1p")), HandAction::MakeDeclareWin(), HandAction::MakeConcealedKong(T("5p")), HandAction::MakeConcealedKong(T("9m")),
                                      HandAction::MakeUpgradeKong(T("Ew"))};

        const ActionButtons buttons = MakeActionButtons(list, std::nullopt, RuleSet{});

        EXPECT_EQ(Shown(buttons), (Vector<ButtonKind>{ButtonKind::Win, ButtonKind::ConcealedKong0, ButtonKind::ConcealedKong1, ButtonKind::UpgradeKong}));
        EXPECT_EQ(buttons[ButtonKind::Win].action, HandAction::MakeDeclareWin());
        EXPECT_EQ(buttons[ButtonKind::ConcealedKong0].action, HandAction::MakeConcealedKong(T("5p")));
        EXPECT_EQ(buttons[ButtonKind::ConcealedKong1].action, HandAction::MakeConcealedKong(T("9m")));
        EXPECT_EQ(buttons[ButtonKind::UpgradeKong].action, HandAction::MakeUpgradeKong(T("Ew")));
        EXPECT_EQ(Pictured(buttons, ButtonKind::ConcealedKong0), Vector<String>{"5p"});
        EXPECT_EQ(Pictured(buttons, ButtonKind::ConcealedKong1), Vector<String>{"9m"});
        EXPECT_EQ(Pictured(buttons, ButtonKind::UpgradeKong), Vector<String>{"Ew"});
    }

    TEST(ActionButtonsTest, TheClaimsOfAWindowEachGetTheirButtonAndChowsArePicturedBySequence) {
        const Vector<HandAction> list =
            Claims({{ClaimKind::Mahjong, Tile{}}, {ClaimKind::Kong, Tile{}}, {ClaimKind::Pung, Tile{}}, {ClaimKind::Chow, T("4p")}, {ClaimKind::Chow, T("5p")}, {ClaimKind::Chow, T("7s")}});

        const ActionButtons buttons = MakeActionButtons(list, std::nullopt, RuleSet{});

        EXPECT_EQ(Shown(buttons), (Vector<ButtonKind>{ButtonKind::ClaimMahjong, ButtonKind::ClaimPung, ButtonKind::ClaimKong, ButtonKind::ClaimChow0, ButtonKind::ClaimChow1, ButtonKind::ClaimChow2,
                                                      ButtonKind::Pass}));
        EXPECT_EQ(buttons[ButtonKind::ClaimMahjong].action, HandAction::MakeClaim(ClaimKind::Mahjong));
        EXPECT_EQ(buttons[ButtonKind::ClaimPung].action, HandAction::MakeClaim(ClaimKind::Pung));
        EXPECT_EQ(buttons[ButtonKind::ClaimKong].action, HandAction::MakeClaim(ClaimKind::Kong));
        EXPECT_EQ(buttons[ButtonKind::ClaimChow0].action, HandAction::MakeClaim(ClaimKind::Chow, T("4p")));
        EXPECT_EQ(buttons[ButtonKind::ClaimChow2].action, HandAction::MakeClaim(ClaimKind::Chow, T("7s")));
        EXPECT_EQ(buttons[ButtonKind::Pass].action, HandAction::MakePass());
        EXPECT_EQ(Pictured(buttons, ButtonKind::ClaimChow0), (Vector<String>{"4p", "5p", "6p"}));
        EXPECT_EQ(Pictured(buttons, ButtonKind::ClaimChow1), (Vector<String>{"5p", "6p", "7p"}));
        EXPECT_EQ(Pictured(buttons, ButtonKind::ClaimChow2), (Vector<String>{"7s", "8s", "9s"}));
    }

    TEST(ActionButtonsTest, AChowOrAKongPastTheButtonsOfItsSortIsDropped) {
        // The rules never list more (`kChowButtons`, fourteen tiles hold three fours); a longer list must not write outside the table
        const ActionButtons chows = MakeActionButtons(
            Claims({{ClaimKind::Chow, T("1p")}, {ClaimKind::Chow, T("2p")}, {ClaimKind::Chow, T("3p")}, {ClaimKind::Chow, T("4p")}, {ClaimKind::Chow, T("5p")}, {ClaimKind::Chow, T("6p")}}),
            std::nullopt, RuleSet{});
        EXPECT_EQ(Pictured(chows, ButtonKind::ClaimChow4), (Vector<String>{"5p", "6p", "7p"}));
        EXPECT_EQ(Shown(chows), (Vector<ButtonKind>{ButtonKind::ClaimChow0, ButtonKind::ClaimChow1, ButtonKind::ClaimChow2, ButtonKind::ClaimChow3, ButtonKind::ClaimChow4, ButtonKind::Pass}));

        const ActionButtons kongs = MakeActionButtons(
            {HandAction::MakeConcealedKong(T("1p")), HandAction::MakeConcealedKong(T("2p")), HandAction::MakeConcealedKong(T("3p")), HandAction::MakeConcealedKong(T("4p"))}, std::nullopt, RuleSet{});
        EXPECT_EQ(Pictured(kongs, ButtonKind::ConcealedKong2), Vector<String>{"3p"});
        EXPECT_EQ(Shown(kongs), (Vector<ButtonKind>{ButtonKind::ConcealedKong0, ButtonKind::ConcealedKong1, ButtonKind::ConcealedKong2}));
    }

    TEST(ActionButtonsTest, TwoAndThreeAddedKongsAreAsManyButtonsEachPerformingItsOwn) {
        const Vector<HandAction> list{HandAction::MakeUpgradeKong(T("Ew")), HandAction::MakeUpgradeKong(Tile::RedFive(TileSuit::Dots)), HandAction::MakeUpgradeKong(T("9m")),
                                      HandAction::MakeUpgradeKong(T("1s"))};

        const ActionButtons buttons = MakeActionButtons(list, std::nullopt, RuleSet{});

        EXPECT_EQ(Shown(buttons), (Vector<ButtonKind>{ButtonKind::UpgradeKong, ButtonKind::UpgradeKong1, ButtonKind::UpgradeKong2}));
        EXPECT_EQ(buttons[ButtonKind::UpgradeKong].action, list[0]);
        EXPECT_EQ(buttons[ButtonKind::UpgradeKong1].action, list[1]);
        EXPECT_EQ(buttons[ButtonKind::UpgradeKong2].action, list[2]);
        EXPECT_EQ(Pictured(buttons, ButtonKind::UpgradeKong1), Vector<String>{"0p"});
    }

    TEST(ActionButtonsTest, AClaimThatTakesTheRedFivePicturesItAndSoDoesARedDiscard) {
        const Vector<HandAction> takes{HandAction::MakeClaim(ClaimKind::Kong, Tile{}, true),  HandAction::MakeClaim(ClaimKind::Pung, Tile{}, true), HandAction::MakeClaim(ClaimKind::Pung),
                                       HandAction::MakeClaim(ClaimKind::Chow, T("4p"), true), HandAction::MakeClaim(ClaimKind::Chow, T("4p")),      HandAction::MakePass()};

        const ActionButtons buttons = MakeActionButtons(takes, T("6p"), RuleSet{});

        EXPECT_EQ(Pictured(buttons, ButtonKind::ClaimChow0), (Vector<String>{"4p", "0p", "6p"}));
        EXPECT_EQ(Pictured(buttons, ButtonKind::ClaimChow1), (Vector<String>{"4p", "5p", "6p"}));
        const ChowTakes red = ChowTilesTaken(buttons, T("6p"), ButtonKind::ClaimChow0);
        ASSERT_EQ(red.count, 2);
        EXPECT_EQ(red.tiles[1], Tile::RedFive(TileSuit::Dots));

        const ActionButtons pung = MakeActionButtons(takes, T("5p"), RuleSet{});
        EXPECT_EQ(Pictured(pung, ButtonKind::ClaimPung), Vector<String>{"0p"});
        EXPECT_EQ(Pictured(pung, ButtonKind::ClaimPung1), Vector<String>{"5p"});
        EXPECT_EQ(Pictured(pung, ButtonKind::ClaimKong), Vector<String>{"0p"});

        // A red discard shows in the sequence it completes
        const ActionButtons discard = MakeActionButtons(Claims({{ClaimKind::Chow, T("4p")}}), Tile::RedFive(TileSuit::Dots), RuleSet{});
        EXPECT_EQ(Pictured(discard, ButtonKind::ClaimChow0), (Vector<String>{"4p", "0p", "6p"}));
    }

    TEST(ActionButtonsTest, DeclareIsRiichiWhereItCostsABet) {
        RuleSet riichi;
        riichi.callingStake = 1000;
        EXPECT_EQ(WordKey(ButtonKind::Declare, RuleSet{}), StringView(SpecOf(ButtonKind::Declare).wordKey));
        for (int i = 0; i < kButtonCount; ++i) {
            const ButtonKind kind = static_cast<ButtonKind>(i);
            EXPECT_EQ(WordKey(kind, riichi) != WordKey(kind, RuleSet{}), kind == ButtonKind::Declare) << SpecOf(kind).element;
            EXPECT_EQ(HintKey(kind, riichi) != HintKey(kind, RuleSet{}), kind == ButtonKind::Declare) << SpecOf(kind).element;
        }

        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());
        ForEachLanguage(strings, [&](PoolString language) {
            const String hint = HintOf(strings, ButtonKind::Declare, riichi);
            EXPECT_NE(hint.find("1000"), String::npos) << language.ToStringView().data() << ": the sentence says the bet";
            EXPECT_EQ(hint.find('{'), String::npos) << language.ToStringView().data();
            EXPECT_LE(Utf8::CountCodePoints(hint), kMaxHintLength) << language.ToStringView().data();
            EXPECT_NE(WordOf(strings, ButtonKind::Declare, riichi), WordOf(strings, ButtonKind::Declare)) << language.ToStringView().data();
        });
        ASSERT_TRUE(strings.SetLanguage("en"_intern));
        EXPECT_EQ(WordOf(strings, ButtonKind::Declare, riichi), String("Riichi"));
        ASSERT_TRUE(strings.SetLanguage("ru"_intern));
        EXPECT_EQ(WordOf(strings, ButtonKind::Declare, riichi), String("Риичи"));
    }

    TEST(ActionButtonsTest, TheButtonsOfARealClaimWindowAreItsLegalClaimsAndPass) {
        // Seat 1 holds 4p 5p 5p 6p 7p; East draws and discards a 5p: the pung and two chows (4-6p, 5-7p) are on offer
        FixedWallSpec spec = SpecOf("1p 4p 7p 1s 4s 7s 1m 4m 7m Sw Ew Gd Rd", "5p");
        spec.hands[kSeat1] = "4p 5p 5p 6p 7p 2s 5s 8s 2m 5m 8m Ww Nw";
        HandModel model = MakeModel(spec);
        ASSERT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Claim);

        const ActionButtons buttons = MakeActionButtons(model.LegalActions(kSeat1), model.Discards().back().tile, RuleSet{});

        EXPECT_EQ(Pictured(buttons, ButtonKind::ClaimPung), Vector<String>{"5p"});
        EXPECT_EQ(Pictured(buttons, ButtonKind::ClaimChow0), (Vector<String>{"4p", "5p", "6p"}));
        EXPECT_EQ(Pictured(buttons, ButtonKind::ClaimChow1), (Vector<String>{"5p", "6p", "7p"}));
        EXPECT_EQ(Shown(buttons), (Vector<ButtonKind>{ButtonKind::ClaimPung, ButtonKind::ClaimChow0, ButtonKind::ClaimChow1, ButtonKind::Pass}));
        for (int i = 0; i < kButtonCount; ++i) {
            const ButtonState& button = buttons.buttons[static_cast<size_t>(i)];
            if (button.shown && static_cast<ButtonKind>(i) != ButtonKind::Declare) {
                HandModel copy = model;
                EXPECT_TRUE(copy.Apply(kSeat1, button.action).has_value()) << SpecOf(static_cast<ButtonKind>(i)).element;
            }
        }
        EXPECT_TRUE(Shown(MakeActionButtons(model.LegalActions(kSeat2), std::nullopt, RuleSet{})).empty()) << "a seat out of the window has no button";
    }

}  // namespace BECore::Mahjong::Tests
