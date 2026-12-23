#include <BECore/UI/UIImageComponent.h>
#include <BECore/UI/UIVars.h>
#include <Events/InputEvents.h>
#include <tests/ComputerTestSupport.h>
#include <tests/MahjongButtonSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/RiichiTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        /// Seat 1 declared with its first discard and waits on 5p; East discards a 5p: seat 1 may win, take the chow 4-6p or pass.
        HandModel MahjongWindowModel() {
            FixedWallSpec spec = SpecOf(kPlainHand, "9p Wd Gd Sw 5p");
            spec.hands[kSeat1] = kSeat2Waits;
            HandModel model = MakeModel(spec);
            EXPECT_TRUE(Lap(model, "9p Wd Gd Sw", {kSeat1}));
            EXPECT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
            EXPECT_EQ(model.GetPhase(), Phase::Claim);
            return model;
        }

        /// East waits on Rd and declared with its first discard; a lap later it draws the Rd.
        HandModel SelfDrawModel() {
            HandModel model = MakeModel(SpecOf("1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd", "9p Wd Gd Sw Rd"));
            EXPECT_TRUE(model.Discard(kSeat0, T("9p"), true).has_value());
            EXPECT_TRUE(Lap(model, "Wd Gd Sw"));
            EXPECT_EQ(model.CurrentSeat(), kSeat0);
            return model;
        }

        /// A hand under riichi with its red fives on the wall of `spec`, East to draw.
        HandModel RiichiModel(const FixedWallSpec& spec) {
            const MahjongSettings settings = RiichiSettings();
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, kSeat0, WallShapeOf(settings.rules), true), MakeSeatWinds(kSeat0), Wind::East).has_value());
            return model;
        }

        /// East has discarded `tile`, which seat 1 holding `south` may claim.
        HandModel RiichiClaimModel(const char* tile, const char* south) {
            FixedWallSpec spec;
            spec.hands[kSeat0] = Format("{} 1p 2p 9p 9m 9s Rd 3m 3m 6m 3s 6s 8s", tile);
            spec.hands[kSeat1] = south;
            spec.hands[kSeat2] = "2m 5m 8m 2p 8p 2s 5s Sw Ww Nw Gd Wd Rd";
            spec.hands[kSeat3] = "1m 4m 7m 1s 4s 7s 8m Ew Sw Ww Nw Gd Wd";
            spec.live = "2s";
            HandModel model = RiichiModel(spec);
            EXPECT_TRUE(model.Discard(kSeat0, T(tile)).has_value());
            EXPECT_EQ(model.GetPhase(), Phase::Claim);
            return model;
        }

        /// A claim of a 4p as a pung or as one of five chows, where 3p or 6p go with a plain or a red five.
        constexpr const char* kFiveChows = "2p 3p 4p 4p 5p 0p 6p 1s 4s 7s 1m 4m 7m";
        /// The same and a third 4p, so that a kong is offered too.
        constexpr const char* kFiveChowsAndAKong = "2p 3p 4p 4p 4p 5p 0p 6p 1s 4s 7s 1m 4m";

    }  // namespace

    class MahjongTableActionsTest : public MahjongTableTestBase {
    protected:
        static constexpr SeatSetup kPersonAtSeat2{SeatKind::Computer, SeatKind::Computer, SeatKind::Person, SeatKind::Computer};

        /// The buttons on screen, by kind: shown in the last publication and a rect in the last draw (the two agree).
        Vector<ButtonKind> OnScreenButtons() const {
            Vector<ButtonKind> shown;
            for (int i = 0; i < kButtonCount; ++i) {
                const ButtonKind kind = static_cast<ButtonKind>(i);
                const char* element = SpecOf(kind).element;
                EXPECT_EQ(_table->GetButtons()[kind].shown, OnScreen("Actions", element)) << element;
                if (OnScreen("Actions", element)) {
                    shown.push_back(kind);
                }
            }
            return shown;
        }

        /// The sprites of the tile pictures on screen on a button, in order; the picture of a hidden button or without a tile is not on screen.
        Vector<String> PicturesOf(ButtonKind kind) const {
            Vector<String> sprites;
            for (int t = 0; t < kMaxButtonTiles; ++t) {
                const String name = TileImageName(kind, t).c_str();
                if (!OnScreen("Actions", name.c_str())) {
                    continue;
                }
                const auto* image = Require(Element("Actions", name.c_str())).GetComponent<UIImageComponent>();
                EXPECT_NE(image, nullptr) << name;
                if (image != nullptr) {
                    sprites.emplace_back(image->sprite.ToStringView().data(), image->sprite.ToStringView().size());
                }
            }
            return sprites;
        }

        /// No button that is off screen has a picture on screen.
        void ExpectPicturesOnlyOnShownButtons() const {
            for (int i = 0; i < kButtonCount; ++i) {
                const ButtonKind kind = static_cast<ButtonKind>(i);
                if (!OnScreen("Actions", SpecOf(kind).element)) {
                    EXPECT_TRUE(PicturesOf(kind).empty()) << SpecOf(kind).element;
                }
            }
        }

        /// The tiles of the viewer's hand framed for the offered chow in the last draw, as a sorted list.
        Vector<Tile> FramedForChow() const {
            const ChowTakes& takes = _table->GetChowTakes();
            Vector<Tile> framed(takes.tiles.begin(), takes.tiles.begin() + takes.count);
            std::sort(framed.begin(), framed.end(), [](Tile a, Tile b) { return a.Id() < b.Id(); });
            return framed;
        }

        /// The pointer moves to the middle of an element of the canvas `Actions` as the last draw put it (the canvas sets its hover).
        void HoverOver(const char* element) {
            const UIElement* found = Element("Actions", element);
            ASSERT_NE(found, nullptr) << element;
            HoverAt(found->rect.x + found->rect.w * 0.5f, found->rect.y + found->rect.h * 0.5f);
        }

        /// The hint as the player sees it: the text of the label `Hint` when it is on screen, else empty. The variable has to agree.
        String HintOnScreen() const {
            const bool shown = OnScreen("Actions", "Hint");
            const String variable = Var("actionHint");
            EXPECT_EQ(shown, !variable.empty()) << "the label is shown exactly while there is a sentence";
            const auto* label = Element("Actions", "Hint") != nullptr ? Element("Actions", "Hint")->GetComponent<UITextComponent>() : nullptr;
            EXPECT_NE(label, nullptr);
            if (!shown || label == nullptr) {
                return {};
            }
            EXPECT_EQ(String(label->GetDisplayText().data(), label->GetDisplayText().size()), variable);
            return variable;
        }

        /// The buttons on screen in the canvas `ActionsCompact`, by kind: the canvas is shown and the button has a rect.
        Vector<ButtonKind> OnCompactScreen() const {
            Vector<ButtonKind> shown;
            for (int i = 0; i < kButtonCount; ++i) {
                const ButtonKind kind = static_cast<ButtonKind>(i);
                if (CanvasShown("ActionsCompact") && OnScreen("ActionsCompact", SpecOf(kind).element)) {
                    shown.push_back(kind);
                }
            }
            return shown;
        }

        /// The sprites of the tile pictures on screen on a button of `ActionsCompact`, in order.
        Vector<String> CompactPicturesOf(ButtonKind kind) const {
            Vector<String> sprites;
            for (int t = 0; t < kMaxButtonTiles; ++t) {
                const String name = TileImageName(kind, t).c_str();
                if (!CanvasShown("ActionsCompact") || !OnScreen("ActionsCompact", name.c_str())) {
                    continue;
                }
                const auto* image = Require(Element("ActionsCompact", name.c_str())).GetComponent<UIImageComponent>();
                EXPECT_NE(image, nullptr) << name;
                if (image != nullptr) {
                    sprites.emplace_back(image->sprite.ToStringView().data(), image->sprite.ToStringView().size());
                }
            }
            return sprites;
        }

        /// A click on the middle of a button of `ActionsCompact` in output pixels, as the last draw put it; true when a canvas took it.
        bool ClickCompact(const char* element) {
            const auto canvas = Canvas("ActionsCompact");
            const UIElement* found = Element("ActionsCompact", element);
            EXPECT_TRUE(canvas && found) << element;
            if (!canvas || !found) {
                return false;
            }
            const auto [x, y] = OutputCenterOf(*canvas, *found);
            return Click(x, y);
        }

        /// Starts in a window of this size (the fixture's renderer stands for it from the first draw on).
        void StartInWindow(float width, float height, const SeatSetup& seats, const HandModel& model) {
            SetOutputSize(*_renderer, width, height);
            ASSERT_NO_FATAL_FAILURE(StartWith(seats, model));
        }

        /// The sentence of a button in the current language of the table.
        static String Sentence(ButtonKind kind) {
            const String sentence = HintOf(CoreManager::GetUIStrings(), kind, RuleSet{});
            return String(sentence.data(), sentence.size());
        }

        String LabelOf(const char* element) const {
            const UIElement* button = Element("Actions", element);
            EXPECT_TRUE(IsButton(button)) << element;
            return DisplayText(button, "");
        }
    };

    TEST_F(MahjongTableActionsTest, NoButtonIsOnScreenWhenNobodyCanAct) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        Draw();
        EXPECT_TRUE(OnScreenButtons().empty());

        _game->GetSession().RunComputers();
        Draw();
        EXPECT_TRUE(OnScreenButtons().empty()) << "the hand is over";
    }

    // ----- claims -----

    TEST_F(MahjongTableActionsTest, AClaimWindowShowsExactlyTheLegalClaimsAndPass) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));
        ASSERT_EQ(_game->GetSession().Actor(), kSeat1);

        EXPECT_EQ(OnScreenButtons(), (Vector<ButtonKind>{ButtonKind::ClaimPung, ButtonKind::ClaimChow0, ButtonKind::ClaimChow1, ButtonKind::Pass}));
        EXPECT_EQ(LabelOf("Chow0"), "Chow");
        EXPECT_EQ(LabelOf("Chow1"), "Chow");
        EXPECT_EQ(LabelOf("Pung"), "Pung");
        EXPECT_EQ(LabelOf("Pass"), "Pass");
        // The tiles of the chow in order, the claimed discard on the pung; Pass has none
        EXPECT_EQ(PicturesOf(ButtonKind::ClaimChow0), (Vector<String>{"Tile_4p", "Tile_5p", "Tile_6p"}));
        EXPECT_EQ(PicturesOf(ButtonKind::ClaimChow1), (Vector<String>{"Tile_5p", "Tile_6p", "Tile_7p"}));
        EXPECT_EQ(PicturesOf(ButtonKind::ClaimPung), (Vector<String>{"Tile_5p"}));
        EXPECT_TRUE(PicturesOf(ButtonKind::Pass).empty());
        ExpectPicturesOnlyOnShownButtons();
    }

    TEST_F(MahjongTableActionsTest, ThePicturesGoWithTheButtonsAndTheLabelVariablesAreGone) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));
        ASSERT_FALSE(PicturesOf(ButtonKind::ClaimChow0).empty());

        EmitAction("MahjongPass");
        Draw();

        EXPECT_TRUE(OnScreenButtons().empty());
        for (int i = 0; i < kButtonCount; ++i) {
            EXPECT_TRUE(PicturesOf(static_cast<ButtonKind>(i)).empty()) << SpecOf(static_cast<ButtonKind>(i)).element;
        }
        for (const char* name : {"chow0", "chow1", "chow2", "kong0", "kong1", "kong2", "upgrade"}) {
            EXPECT_FALSE(CoreManager::GetUIVars().Has(PoolString::Intern(name))) << name;
        }
    }

    TEST_F(MahjongTableActionsTest, AClickOnThePictureOfAChowButtonClaimsThatChow) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));
        const UIElement* picture = Element("Actions", "Chow1Tile1");
        ASSERT_NE(picture, nullptr);
        ASSERT_TRUE(OnScreen("Actions", "Chow1Tile1"));

        EXPECT_TRUE(Click(picture->rect.x + picture->rect.w * 0.5f, picture->rect.y + picture->rect.h * 0.5f));

        const PlayerHand& held = Hand().GetHand(kSeat1);
        ASSERT_EQ(held.melds.size(), 1u);
        EXPECT_EQ(held.melds[0].kind, MeldKind::Chow);
        EXPECT_EQ(held.melds[0].first, T("5p"));
    }

    TEST_F(MahjongTableActionsTest, PungLaysAPungAndTheSeatDiscardsNext) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));

        EmitAction("MahjongClaimPung");
        Draw();

        const PlayerHand& held = Hand().GetHand(kSeat1);
        ASSERT_EQ(held.melds.size(), 1u);
        EXPECT_EQ(held.melds[0].kind, MeldKind::Pung);
        EXPECT_EQ(held.melds[0].first, T("5p"));
        EXPECT_EQ(Hand().GetPhase(), Phase::Discard);
        EXPECT_EQ(Hand().CurrentSeat(), kSeat1);
        EXPECT_TRUE(OnScreenButtons().empty());
    }

    TEST_F(MahjongTableActionsTest, EachChowButtonClaimsItsOwnSequence) {
        for (const auto& [value, first] : {Pair<const char*, const char*>{"0", "4p"}, Pair<const char*, const char*>{"1", "5p"}}) {
            ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));

            EmitAction("MahjongClaimChow", value);

            const PlayerHand& held = Hand().GetHand(kSeat1);
            ASSERT_EQ(held.melds.size(), 1u) << value;
            EXPECT_EQ(held.melds[0].kind, MeldKind::Chow) << value;
            EXPECT_EQ(held.melds[0].first, T(first)) << value;
            EXPECT_EQ(Hand().CurrentSeat(), kSeat1) << value;
        }
    }

    TEST_F(MahjongTableActionsTest, PassLeavesTheDiscardAndTheSeatAfterTheDiscarderDraws) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));

        EmitAction("MahjongPass");
        Draw();

        EXPECT_TRUE(Hand().GetHand(kSeat1).melds.empty());
        ASSERT_FALSE(Hand().Discards().empty());
        EXPECT_EQ(Hand().Discards().back().tile, T("5p"));
        EXPECT_EQ(Hand().GetPhase(), Phase::Discard);
        EXPECT_EQ(Hand().CurrentSeat(), kSeat1) << "all pass: the seat after the discarder draws, here the one who passed";
        EXPECT_EQ(Hand().GetHand(kSeat1).concealed.size(), static_cast<size_t>(kDealtTiles + 1));
        EXPECT_FALSE(_table->GetButtons()[ButtonKind::Pass].shown);
    }

    TEST_F(MahjongTableActionsTest, AButtonThatIsNotOnScreenDoesNothing) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));
        const String before = Snapshot(Hand());
        const uint64_t version = _game->GetSession().Version();

        EmitAction("MahjongClaimKong");
        EmitAction("MahjongClaimMahjong");
        EmitAction("MahjongClaimChow", "2");
        EmitAction("MahjongWin");
        EmitAction("MahjongConcealedKong", "0");
        EmitAction("MahjongUpgradeKong");
        EmitAction("MahjongClaimChow", "7");
        EmitAction("SomeoneElsesAction");

        EXPECT_EQ(Snapshot(Hand()), before);
        EXPECT_EQ(_game->GetSession().Version(), version);
    }

    TEST_F(MahjongTableActionsTest, ClickingAButtonOnScreenPerformsItsAction) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));

        EXPECT_TRUE(ClickElement("Actions", "Pung")) << "the canvas takes the click";

        ASSERT_EQ(Hand().GetHand(kSeat1).melds.size(), 1u);
        EXPECT_EQ(Hand().GetHand(kSeat1).melds[0].kind, MeldKind::Pung);
    }

    TEST_F(MahjongTableActionsTest, MahjongIsOfferedToTheDeclaredSeatAndWinsTheHand) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, MahjongWindowModel()));
        ASSERT_EQ(_game->GetSession().Actor(), kSeat1);

        EXPECT_EQ(OnScreenButtons(), (Vector<ButtonKind>{ButtonKind::ClaimMahjong, ButtonKind::ClaimChow0, ButtonKind::Pass}));
        EXPECT_EQ(LabelOf("Mahjong"), "Mahjong!");
        EXPECT_EQ(PicturesOf(ButtonKind::ClaimMahjong), (Vector<String>{"Tile_5p"})) << "the discard that completes the hand";

        EmitAction("MahjongClaimMahjong");
        Draw();

        ASSERT_TRUE(Hand().Result().has_value());
        EXPECT_EQ(Hand().Result()->kind, ResultKind::Win);
        EXPECT_EQ(Hand().Result()->winner, kSeat1);
        EXPECT_EQ(Hand().Result()->source, WinSource::Discard);
        EXPECT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);
        EXPECT_TRUE(OnScreenButtons().empty());
    }

    // ----- the turn: win, kongs -----

    TEST_F(MahjongTableActionsTest, WinIsOfferedOnADeclaredWinningHandAndEndsTheHand) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, SelfDrawModel()));

        const Vector<ButtonKind> shown = OnScreenButtons();
        EXPECT_NE(std::find(shown.begin(), shown.end(), ButtonKind::Win), shown.end());
        EXPECT_EQ(LabelOf("Win"), "Mahjong!");
        EXPECT_TRUE(PicturesOf(ButtonKind::Win).empty());

        EmitAction("MahjongWin");

        ASSERT_TRUE(Hand().Result().has_value());
        EXPECT_EQ(Hand().Result()->winner, kSeat0);
        EXPECT_EQ(Hand().Result()->source, WinSource::SelfDraw);
        EXPECT_EQ(Hand().Result()->winningTile, T("Rd"));
    }

    TEST_F(MahjongTableActionsTest, AConcealedKongButtonLaysTheKongAndItsTilesStayFaceUpForTheViewer) {
        FixedWallSpec spec = SpecOf("1p 1p 1p 1p 4s 5s 6s 7m 8m 9m Ew Ew Ew", "9p");
        spec.loose = "1m";
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(spec)));
        const Vector<ButtonKind> shown = OnScreenButtons();
        EXPECT_NE(std::find(shown.begin(), shown.end(), ButtonKind::ConcealedKong0), shown.end());
        EXPECT_EQ(LabelOf("ConcealedKong0"), "Kong");
        EXPECT_EQ(PicturesOf(ButtonKind::ConcealedKong0), (Vector<String>{"Tile_1p"}));

        EmitAction("MahjongConcealedKong", "0");
        Draw();

        const PlayerHand& held = Hand().GetHand(kSeat0);
        ASSERT_EQ(held.melds.size(), 1u);
        EXPECT_TRUE(held.melds[0].concealed);
        EXPECT_EQ(held.melds[0].kind, MeldKind::Kong);
        EXPECT_EQ(held.concealed.size(), static_cast<size_t>(kDealtTiles + 1 - 4 + 1)) << "four tiles laid, a loose tile drawn";
        // The viewer sees its own concealed kong: four faces of 1p among the draw calls
        ASSERT_NO_FATAL_FAILURE(ExpectTableDrawn(false, kSeat0));
        int faces = 0;
        const Vector<DrawCall> calls = TileCalls();
        for (size_t i = 0; i < calls.size(); ++i) {
            const TileSlot& slot = _table->GetLayout().slots[i];
            faces += slot.role == SlotRole::MeldTile && slot.seat == kSeat0 && calls[i].source->x == SourceRect(T("1p")).x && calls[i].source->y == SourceRect(T("1p")).y ? 1 : 0;
        }
        EXPECT_EQ(faces, 4);
    }

    TEST_F(MahjongTableActionsTest, AnotherSeatsConcealedKongIsDrawnFaceDown) {
        FixedWallSpec spec = SpecOf(kPlainHand, "9p");
        spec.hands[kSeat1] = "5p 5p 5p 5p 2s 5s 8s 2m 5m 8m Ww Nw Gd";
        spec.loose = "1m";
        HandModel model = MakeModel(spec);
        ASSERT_TRUE(model.Discard(kSeat0, T("9p")).has_value());
        ASSERT_EQ(model.CurrentSeat(), kSeat1);
        ASSERT_TRUE(model.DeclareConcealedKong(kSeat1, T("5p")).has_value());
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, model));

        ASSERT_NO_FATAL_FAILURE(ExpectTableDrawn(false, kSeat0));
        int backs = 0;
        const Vector<DrawCall> calls = TileCalls();
        for (size_t i = 0; i < calls.size(); ++i) {
            const TileSlot& slot = _table->GetLayout().slots[i];
            backs += slot.role == SlotRole::MeldTile && slot.seat == kSeat1 && calls[i].source->x == BackRect().x && calls[i].source->y == BackRect().y ? 1 : 0;
        }
        EXPECT_EQ(backs, 4);
    }

    TEST_F(MahjongTableActionsTest, TheUpgradeButtonAddsTheFourthTileToThePung) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, UpgradeModel()));
        ASSERT_EQ(_game->GetSession().Actor(), kSeat1);
        const Vector<ButtonKind> shown = OnScreenButtons();
        ASSERT_NE(std::find(shown.begin(), shown.end(), ButtonKind::UpgradeKong), shown.end());
        EXPECT_EQ(LabelOf("UpgradeKong"), "Add to pung");
        EXPECT_EQ(PicturesOf(ButtonKind::UpgradeKong), (Vector<String>{"Tile_5p"}));

        EmitAction("MahjongUpgradeKong");

        ASSERT_EQ(Hand().GetHand(kSeat1).melds.size(), 1u);
        EXPECT_EQ(Hand().GetHand(kSeat1).melds[0].kind, MeldKind::Kong);
        EXPECT_EQ(Hand().GetPhase(), Phase::Discard);
    }

    TEST_F(MahjongTableActionsTest, ARobbingWindowOffersMahjongAndPassToTheDeclaredSeat) {
        HandModel model = UpgradeModel({kSeat2});
        ASSERT_TRUE(model.UpgradeKong(kSeat1, T("5p")).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::RobKong);
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat2, model));
        ASSERT_EQ(_game->GetSession().Actor(), kSeat2);

        EXPECT_EQ(OnScreenButtons(), (Vector<ButtonKind>{ButtonKind::ClaimMahjong, ButtonKind::Pass}));
        EXPECT_EQ(PicturesOf(ButtonKind::ClaimMahjong), (Vector<String>{"Tile_5p"})) << "the tile of the kong that is robbed";

        EmitAction("MahjongClaimMahjong");

        ASSERT_TRUE(Hand().Result().has_value());
        EXPECT_EQ(Hand().Result()->source, WinSource::RobbedKong);
        EXPECT_EQ(Hand().Result()->winner, kSeat2);
    }

    // ----- the hint on hover -----

    TEST_F(MahjongTableActionsTest, TheHintIsHiddenUntilThePointerRestsOnAButton) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));
        EXPECT_EQ(HintOnScreen(), "");

        ASSERT_NO_FATAL_FAILURE(HoverOver("Chow0"));
        Draw();
        EXPECT_EQ(HintOnScreen(), Sentence(ButtonKind::ClaimChow0));

        ASSERT_NO_FATAL_FAILURE(HoverOver("Pass"));
        Draw();
        EXPECT_EQ(HintOnScreen(), Sentence(ButtonKind::Pass)) << "the hint follows the pointer from button to button";

        HoverAt(100.0f, 650.0f);  // the felt
        Draw();
        EXPECT_EQ(HintOnScreen(), "");
    }

    TEST_F(MahjongTableActionsTest, ThePictureOfAButtonIsPartOfTheButtonForTheHint) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));

        ASSERT_NO_FATAL_FAILURE(HoverOver("Chow1Tile1"));
        Draw();

        EXPECT_EQ(HintOnScreen(), Sentence(ButtonKind::ClaimChow1));
    }

    TEST_F(MahjongTableActionsTest, TheHintGoesWhenTheButtonUnderThePointerGoes) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));
        ASSERT_NO_FATAL_FAILURE(HoverOver("Pass"));
        Draw();
        ASSERT_EQ(HintOnScreen(), Sentence(ButtonKind::Pass));

        EmitAction("MahjongPass");  // the pointer has not moved, but the button is gone
        Draw();

        EXPECT_TRUE(OnScreenButtons().empty());
        EXPECT_EQ(HintOnScreen(), "");
    }

    TEST_F(MahjongTableActionsTest, TheHintFollowsTheButtonThatIsUnderThePointerAfterANewWindow) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));
        const UIElement* first = Element("Actions", "Pung");
        ASSERT_NE(first, nullptr);
        const float x = first->rect.x + first->rect.w * 0.5f;
        const float y = first->rect.y + first->rect.h * 0.5f;
        HoverAt(x, y);
        Draw();
        ASSERT_EQ(HintOnScreen(), Sentence(ButtonKind::ClaimPung));

        Lay(MahjongWindowModel());  // a new window: the first button of the row is now Mahjong
        Draw();
        HoverAt(x, y);
        Draw();

        ASSERT_TRUE(_table->GetButtons()[ButtonKind::ClaimMahjong].shown);
        EXPECT_EQ(HintOnScreen(), Sentence(ButtonKind::ClaimMahjong));
    }

    TEST_F(MahjongTableActionsTest, TheDeclareToggleHasItsSentence) {
        FixedWallSpec spec = SpecOf("1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd", "9p");
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(spec)));
        ASSERT_TRUE(_table->GetButtons()[ButtonKind::Declare].shown);

        ASSERT_NO_FATAL_FAILURE(HoverOver("Declare"));
        Draw();

        EXPECT_EQ(HintOnScreen(), Sentence(ButtonKind::Declare));
    }

    TEST_F(MahjongTableActionsTest, TheDeclareSentenceFollowsTheRulesOfTheTable) {
        MahjongSettings settings;
        settings.rules.play.callingRequired = false;
        HandModel model;
        const FixedWallSpec spec = SpecOf("1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd", "9p");
        ASSERT_TRUE(model.Begin(settings, MakeFixedWall(spec, false), MakeSeatWinds(kSeat0), Wind::East).has_value());
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, model));
        ASSERT_TRUE(_table->GetButtons()[ButtonKind::Declare].shown);

        ASSERT_NO_FATAL_FAILURE(HoverOver("Declare"));
        Draw();

        EXPECT_EQ(HintOnScreen(), String(HintOf(CoreManager::GetUIStrings(), ButtonKind::Declare, settings.rules)));
        EXPECT_NE(HintOnScreen(), Sentence(ButtonKind::Declare));
    }

    TEST_F(MahjongTableActionsTest, AClickOnAButtonStillPerformsItWhileItsHintIsUp) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));
        ASSERT_NO_FATAL_FAILURE(HoverOver("Pung"));
        Draw();
        ASSERT_EQ(HintOnScreen(), Sentence(ButtonKind::ClaimPung));

        EXPECT_TRUE(ClickElement("Actions", "Pung"));

        ASSERT_EQ(Hand().GetHand(kSeat1).melds.size(), 1u);
        EXPECT_EQ(Hand().GetHand(kSeat1).melds[0].kind, MeldKind::Pung);
    }

    TEST_F(MahjongTableActionsTest, TheHintTakesNoClickAndNoPointerHover) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));
        ASSERT_NO_FATAL_FAILURE(HoverOver("Pass"));
        Draw();
        ASSERT_EQ(HintOnScreen(), Sentence(ButtonKind::Pass));
        const UIElement* hint = Element("Actions", "Hint");
        ASSERT_NE(hint, nullptr);
        const String before = Snapshot(Hand());

        EXPECT_FALSE(Click(hint->rect.x + hint->rect.w * 0.5f, hint->rect.y + hint->rect.h * 0.5f)) << "the canvas does not take a click on the hint";

        EXPECT_EQ(Snapshot(Hand()), before);
        HoverAt(hint->rect.x + hint->rect.w * 0.5f, hint->rect.y + hint->rect.h * 0.5f);
        Draw();
        EXPECT_EQ(HintOnScreen(), "") << "the pointer on the hint is not on a button";
    }

    TEST_F(MahjongTableActionsTest, AFrameWhereTheHoveredButtonDidNotChangeSetsNothing) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));
        ASSERT_NO_FATAL_FAILURE(HoverOver("Chow0"));
        Draw();
        ASSERT_EQ(HintOnScreen(), Sentence(ButtonKind::ClaimChow0));
        const uint64_t version = CoreManager::GetUIVars().GetVersion();

        Draw();
        Draw();

        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version);
    }

    TEST_F(MahjongTableActionsTest, TheHintAndTheLabelsOfTheButtonsFollowALanguageSwitch) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));
        ASSERT_NO_FATAL_FAILURE(HoverOver("Chow0"));
        Draw();
        ASSERT_EQ(HintOnScreen(), Sentence(ButtonKind::ClaimChow0));
        ASSERT_EQ(LabelOf("Chow0"), "Chow");
        const String english = HintOnScreen();

        ASSERT_TRUE(CoreManager::GetUIStrings().SetLanguage("ru"_intern));
        Draw();

        EXPECT_NE(HintOnScreen(), english) << "the pointer did not move, the sentence did";
        EXPECT_EQ(HintOnScreen(), Sentence(ButtonKind::ClaimChow0));
        EXPECT_EQ(LabelOf("Chow0"), "Чи");
        EXPECT_EQ(LabelOf("Pung"), "Пун");
        EXPECT_EQ(LabelOf("Pass"), "Пас");

        ASSERT_NO_FATAL_FAILURE(HoverOver("Pass"));
        Draw();
        EXPECT_EQ(HintOnScreen(), Sentence(ButtonKind::Pass)) << "a new hint is looked up in the new language";

        ASSERT_TRUE(CoreManager::GetUIStrings().SetLanguage("en"_intern));
        Draw();
        EXPECT_EQ(HintOnScreen(), Sentence(ButtonKind::Pass));
        EXPECT_EQ(LabelOf("Pass"), "Pass");
    }

    TEST_F(MahjongTableActionsTest, AnUnchangedHintIsNotSetAgainInEitherLanguage) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));
        for (const char* language : {"en", "ru"}) {
            ASSERT_TRUE(CoreManager::GetUIStrings().SetLanguage(PoolString::Intern(language)));
            ASSERT_NO_FATAL_FAILURE(HoverOver("Pung"));
            Draw();
            ASSERT_EQ(HintOnScreen(), Sentence(ButtonKind::ClaimPung)) << language;
            const uint64_t version = CoreManager::GetUIVars().GetVersion();

            Draw();
            Draw();

            EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version) << language;
        }
    }

    TEST_F(MahjongTableActionsTest, NoHintAtAnEmptyTable) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        Draw();
        HoverAt(800.0f, 500.0f);
        Draw();

        EXPECT_EQ(HintOnScreen(), "");
    }

    // ----- the compact canvas: windows where the buttons of `Actions` would be under the touch minimum -----

    TEST_F(MahjongTableActionsTest, InAWindowBelowTheRuleTheClaimWindowIsInTheCompactCanvasWithItsPictures) {
        ASSERT_NO_FATAL_FAILURE(StartInWindow(kCompactWindowWidth, kCompactWindowHeight, kPersonAtSeat1, ClaimWindowModel()));
        ASSERT_EQ(_game->GetSession().Actor(), kSeat1);

        EXPECT_FALSE(CanvasShown("Actions"));
        EXPECT_TRUE(CanvasShown("ActionsCompact"));
        EXPECT_EQ(OnCompactScreen(), (Vector<ButtonKind>{ButtonKind::ClaimPung, ButtonKind::ClaimChow0, ButtonKind::ClaimChow1, ButtonKind::Pass}));
        EXPECT_EQ(CompactPicturesOf(ButtonKind::ClaimChow0), (Vector<String>{"Tile_4p", "Tile_5p", "Tile_6p"}));
        EXPECT_EQ(CompactPicturesOf(ButtonKind::ClaimChow1), (Vector<String>{"Tile_5p", "Tile_6p", "Tile_7p"}));
        EXPECT_EQ(CompactPicturesOf(ButtonKind::ClaimPung), (Vector<String>{"Tile_5p"}));
        EXPECT_TRUE(CompactPicturesOf(ButtonKind::Pass).empty());
        // The same state in the other canvas, so a window that grows shows the same buttons at once
        const auto* image = Element("Actions", "Chow0Tile0") != nullptr ? Element("Actions", "Chow0Tile0")->GetComponent<UIImageComponent>() : nullptr;
        ASSERT_NE(image, nullptr);
        EXPECT_EQ(image->sprite, "Tile_4p"_intern);
        const Vector<ButtonKind> onCompact = OnCompactScreen();
        for (int i = 0; i < kButtonCount; ++i) {
            const ButtonKind kind = static_cast<ButtonKind>(i);
            EXPECT_EQ(_table->GetButtons()[kind].shown, std::find(onCompact.begin(), onCompact.end(), kind) != onCompact.end()) << SpecOf(kind).element;
        }
    }

    TEST_F(MahjongTableActionsTest, AClickOnAButtonOfTheCompactCanvasPerformsItsAction) {
        ASSERT_NO_FATAL_FAILURE(StartInWindow(kCompactWindowWidth, kCompactWindowHeight, kPersonAtSeat1, ClaimWindowModel()));
        EXPECT_TRUE(ClickCompact("Pung")) << "the canvas takes the click";
        ASSERT_EQ(Hand().GetHand(kSeat1).melds.size(), 1u);
        EXPECT_EQ(Hand().GetHand(kSeat1).melds[0].kind, MeldKind::Pung);
    }

    TEST_F(MahjongTableActionsTest, AClickOnAChowOfTheCompactCanvasClaimsThatChow) {
        ASSERT_NO_FATAL_FAILURE(StartInWindow(kCompactWindowWidth, kCompactWindowHeight, kPersonAtSeat1, ClaimWindowModel()));
        // On the picture of the chow, as a finger lands on the tiles
        const auto canvas = Canvas("ActionsCompact");
        const UIElement* picture = Element("ActionsCompact", "Chow1Tile1");
        ASSERT_TRUE(canvas && picture);
        const auto [x, y] = OutputCenterOf(*canvas, *picture);
        EXPECT_TRUE(Click(x, y));
        const PlayerHand& held = Hand().GetHand(kSeat1);
        ASSERT_EQ(held.melds.size(), 1u);
        EXPECT_EQ(held.melds[0].kind, MeldKind::Chow);
        EXPECT_EQ(held.melds[0].first, T("5p"));
    }

    TEST_F(MahjongTableActionsTest, PassInTheCompactCanvasLeavesTheDiscard) {
        ASSERT_NO_FATAL_FAILURE(StartInWindow(600.0f, 580.0f, kPersonAtSeat1, ClaimWindowModel()));
        ASSERT_TRUE(CanvasShown("ActionsCompact")) << "a window nearly square: the bar under the table holds the row of two lines";
        EXPECT_TRUE(ClickCompact("Pass"));
        EXPECT_TRUE(Hand().GetHand(kSeat1).melds.empty());
        EXPECT_NE(Hand().GetPhase(), Phase::Claim);
    }

    TEST_F(MahjongTableActionsTest, WinInTheCompactCanvasEndsTheHand) {
        ASSERT_NO_FATAL_FAILURE(StartInWindow(kCompactWindowWidth, kCompactWindowHeight, kDefaultSeatSetup, SelfDrawModel()));
        const Vector<ButtonKind> shown = OnCompactScreen();
        ASSERT_NE(std::find(shown.begin(), shown.end(), ButtonKind::Win), shown.end());

        EXPECT_TRUE(ClickCompact("Win"));

        ASSERT_TRUE(Hand().Result().has_value());
        EXPECT_EQ(Hand().Result()->winner, kSeat0);
        EXPECT_EQ(Hand().Result()->source, WinSource::SelfDraw);
    }

    TEST_F(MahjongTableActionsTest, TheCanvasesSwapWhenTheWindowCrossesTheRule) {
        ASSERT_NO_FATAL_FAILURE(StartInWindow(1280.0f, 720.0f, kPersonAtSeat1, ClaimWindowModel()));
        // The design size: `Actions`, and nothing of the compact canvas
        EXPECT_TRUE(CanvasShown("Actions"));
        EXPECT_FALSE(CanvasShown("ActionsCompact"));
        EXPECT_EQ(OnScreenButtons().size(), 4u);
        EXPECT_TRUE(OnCompactScreen().empty());

        SetOutputSize(*_renderer, kCompactWindowWidth, kCompactWindowHeight);
        Draw();
        EXPECT_FALSE(CanvasShown("Actions"));
        EXPECT_TRUE(CanvasShown("ActionsCompact"));
        EXPECT_EQ(OnCompactScreen().size(), 4u);

        SetOutputSize(*_renderer, 1280.0f, 720.0f);
        Draw();
        EXPECT_TRUE(CanvasShown("Actions"));
        EXPECT_FALSE(CanvasShown("ActionsCompact"));
        EXPECT_EQ(OnScreenButtons().size(), 4u);
        EXPECT_TRUE(OnCompactScreen().empty());

        // The boundary of the size in the narrow view, where the table fills the width and the buttons shrink with it: 618 x 600 keeps `Actions`,
        // one pixel narrower does not and has a bar for the row
        SetOutputSize(*_renderer, 618.0f, 600.0f);
        Draw();
        EXPECT_TRUE(CanvasShown("Actions"));
        EXPECT_FALSE(CanvasShown("ActionsCompact"));
        SetOutputSize(*_renderer, 617.0f, 600.0f);
        Draw();
        EXPECT_FALSE(CanvasShown("Actions"));
        EXPECT_TRUE(CanvasShown("ActionsCompact"));
        // The smallest window of the landscape view that keeps `Actions`
        SetOutputSize(*_renderer, 732.0f, 412.0f);
        Draw();
        EXPECT_TRUE(CanvasShown("Actions"));
    }

    TEST_F(MahjongTableActionsTest, AWindowAsHighAsTheTableKeepsActionsWhateverSizeTheButtonsHave) {
        ASSERT_NO_FATAL_FAILURE(StartInWindow(kCompactWindowWidth, kCompactWindowHeight, kPersonAtSeat1, ClaimWindowModel()));
        ASSERT_TRUE(CanvasShown("ActionsCompact"));

        // The buttons of `Actions` are under the touch minimum in these windows, but the table fills them and the compact row would lie on the
        // viewer's hand
        for (const auto& [width, height] : {Pair<float, float>{731.0f, 411.0f}, Pair<float, float>{1000.0f, 400.0f}, Pair<float, float>{720.0f, 405.0f}}) {
            SetOutputSize(*_renderer, width, height);
            Draw();
            EXPECT_TRUE(CanvasShown("Actions")) << width << " x " << height;
            EXPECT_FALSE(CanvasShown("ActionsCompact")) << width << " x " << height;
            EXPECT_EQ(OnScreenButtons().size(), 4u) << width << " x " << height;
            EXPECT_TRUE(OnCompactScreen().empty()) << width << " x " << height;
        }
    }

    TEST_F(MahjongTableActionsTest, AWindowWhoseBarHoldsALineButNotTheRowKeepsActions) {
        ASSERT_NO_FATAL_FAILURE(StartInWindow(kCompactWindowWidth, kCompactWindowHeight, kPersonAtSeat1, ClaimWindowModel()));
        ASSERT_TRUE(CanvasShown("ActionsCompact"));

        // The row is as high as the width of its canvas makes it (the stack starts its lines at its top). The buttons of `Actions` are small in
        // these windows, so what keeps `Actions` is a bar under the table that is lower than the row (480 x 360, 500 x 400, 600 x 570), or no
        // bar at all (600 x 420, the table fills the height)
        for (const auto& [width, height] : {Pair<float, float>{600.0f, 420.0f}, Pair<float, float>{480.0f, 360.0f}, Pair<float, float>{500.0f, 400.0f}, Pair<float, float>{600.0f, 570.0f}}) {
            SetOutputSize(*_renderer, width, height);
            Draw();
            EXPECT_TRUE(CanvasShown("Actions")) << width << " x " << height;
            EXPECT_FALSE(CanvasShown("ActionsCompact")) << width << " x " << height;
            EXPECT_EQ(OnScreenButtons().size(), 4u) << width << " x " << height;
            EXPECT_TRUE(OnCompactScreen().empty()) << width << " x " << height;
        }
        // A little higher than the last of them, and the bar holds the row
        SetOutputSize(*_renderer, 600.0f, 580.0f);
        Draw();
        EXPECT_FALSE(CanvasShown("Actions"));
        EXPECT_TRUE(CanvasShown("ActionsCompact"));
    }

    TEST_F(MahjongTableActionsTest, NoHintIsShownForTheCompactCanvas) {
        ASSERT_NO_FATAL_FAILURE(StartInWindow(kCompactWindowWidth, kCompactWindowHeight, kPersonAtSeat1, ClaimWindowModel()));
        const auto canvas = Canvas("ActionsCompact");
        const UIElement* chow = Element("ActionsCompact", "Chow0");
        ASSERT_TRUE(canvas && chow);
        const auto [x, y] = OutputCenterOf(*canvas, *chow);
        HoverAt(x, y);
        ASSERT_TRUE(chow->hovered) << "the canvas follows the pointer";

        Draw();

        EXPECT_EQ(Var("actionHint"), "");
        EXPECT_FALSE(CanvasShown("Actions")) << "the label Hint is in Actions, which is hidden";
    }

    // ----- the tiles a chow takes -----

    TEST_F(MahjongTableActionsTest, TheChowUnderThePointerFramesTheTwoTilesOfTheHandItTakes) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));
        ASSERT_TRUE(_table->GetButtons()[ButtonKind::ClaimChow0].shown);
        ASSERT_TRUE(_table->GetButtons()[ButtonKind::ClaimChow1].shown);
        EXPECT_TRUE(FramedForChow().empty()) << "two chows and the pointer on none";

        ASSERT_NO_FATAL_FAILURE(HoverOver("Chow0"));
        Draw();
        EXPECT_EQ(FramedForChow(), (Vector<Tile>{T("4p"), T("6p")}));

        ASSERT_NO_FATAL_FAILURE(HoverOver("Chow1Tile2"));
        Draw();
        EXPECT_EQ(FramedForChow(), (Vector<Tile>{T("6p"), T("7p")}));

        ASSERT_NO_FATAL_FAILURE(HoverOver("Pass"));
        Draw();
        EXPECT_TRUE(FramedForChow().empty());

        ASSERT_NO_FATAL_FAILURE(HoverOver("Chow0"));
        Draw();
        HoverAt(100.0f, 650.0f);  // the felt
        Draw();
        EXPECT_TRUE(FramedForChow().empty());
    }

    TEST_F(MahjongTableActionsTest, ASingleChowFramesItsTilesWithoutAHover) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, MahjongWindowModel()));
        ASSERT_TRUE(_table->GetButtons()[ButtonKind::ClaimChow0].shown);
        ASSERT_FALSE(_table->GetButtons()[ButtonKind::ClaimChow1].shown);

        EXPECT_EQ(FramedForChow(), (Vector<Tile>{T("4p"), T("6p")}));

        ASSERT_NO_FATAL_FAILURE(HoverOver("Pass"));
        Draw();
        EXPECT_EQ(FramedForChow(), (Vector<Tile>{T("4p"), T("6p")})) << "the one chow on offer, whatever else is hovered";
    }

    TEST_F(MahjongTableActionsTest, NoTileIsFramedWithoutAChowOnOffer) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, SelfDrawModel()));
        EXPECT_TRUE(FramedForChow().empty());

        FixedWallSpec spec = SpecOf(kPlainHand, "5p");
        spec.hands[kSeat1] = "5p 5p 9p 2s 5s 8s 2m 5m 8m Ww Nw Gd Gd";  // a pung is on offer, no chow
        HandModel model = MakeModel(spec);
        ASSERT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, model));
        ASSERT_FALSE(_table->GetButtons()[ButtonKind::ClaimChow0].shown);
        EXPECT_TRUE(FramedForChow().empty());
    }

    TEST_F(MahjongTableActionsTest, NoTileIsFramedForAChowUnderTheHotSeatCover) {
        constexpr SeatSetup kPeopleAtSeats1And2{SeatKind::Computer, SeatKind::Person, SeatKind::Person, SeatKind::Computer};
        ASSERT_NO_FATAL_FAILURE(StartWith(kPeopleAtSeats1And2, ClaimWindowModel()));
        TableSession& session = _game->GetSession();
        ASSERT_TRUE(session.HandoffPending());
        EXPECT_TRUE(FramedForChow().empty());

        ASSERT_TRUE(ClickElement("Handoff", "Reveal"));
        Draw();
        ASSERT_FALSE(session.HandoffPending());
        ASSERT_TRUE(_table->GetButtons()[ButtonKind::ClaimChow0].shown);
        ASSERT_NO_FATAL_FAILURE(HoverOver("Chow0"));
        Draw();
        EXPECT_EQ(FramedForChow(), (Vector<Tile>{T("4p"), T("6p")}));
    }

    TEST_F(MahjongTableActionsTest, AClaimOfferedWithAndWithoutTheRedFiveIsTwoNarrowedButtonsToldApartByTheirPicturesAndFrames) {
        _game->SetSettings(RiichiSettings());
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, RiichiClaimModel("4p", kFiveChows)));

        EXPECT_EQ(OnScreenButtons(), (Vector<ButtonKind>{ButtonKind::ClaimPung, ButtonKind::ClaimChow0, ButtonKind::ClaimChow1, ButtonKind::ClaimChow2, ButtonKind::ClaimChow3, ButtonKind::ClaimChow4,
                                                         ButtonKind::Pass}));
        EXPECT_EQ(PicturesOf(ButtonKind::ClaimChow1), (Vector<String>{"Tile_3p", "Tile_4p", "Tile_0p"}));
        EXPECT_EQ(PicturesOf(ButtonKind::ClaimChow2), (Vector<String>{"Tile_3p", "Tile_4p", "Tile_5p"}));
        EXPECT_EQ(PicturesOf(ButtonKind::ClaimChow3), (Vector<String>{"Tile_4p", "Tile_0p", "Tile_6p"}));
        EXPECT_EQ(PicturesOf(ButtonKind::ClaimChow4), (Vector<String>{"Tile_4p", "Tile_5p", "Tile_6p"}));
        // Seven buttons are the most shown at full width
        const float fullWidth = Require(Element("Actions", "Pung")).rect.w;
        EXPECT_GT(fullWidth, kNarrowedButtonWidth);

        ASSERT_NO_FATAL_FAILURE(HoverOver("Chow3"));
        Draw();
        EXPECT_EQ(FramedForChow(), (Vector<Tile>{Tile::RedFive(TileSuit::Dots), T("6p")}));
        ASSERT_NO_FATAL_FAILURE(HoverOver("Chow4"));
        Draw();
        EXPECT_EQ(FramedForChow(), (Vector<Tile>{T("5p"), T("6p")}));

        EXPECT_TRUE(ClickElement("Actions", "Chow3"));
        ASSERT_EQ(Hand().GetHand(kSeat1).melds.size(), 1u);
        EXPECT_EQ(Hand().GetHand(kSeat1).CountConcealed(Tile::RedFive(TileSuit::Dots)), 0) << "the chow took the red five its button showed";
        EXPECT_EQ(Hand().GetHand(kSeat1).CountConcealed(T("5p")), 1);
    }

    TEST_F(MahjongTableActionsTest, AFiveIsTakenWithTheRedOneOrWithoutItByTwoPungsToldApartByTheirPictures) {
        _game->SetSettings(RiichiSettings());
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, RiichiClaimModel("5p", "5p 5p 0p 3p 4p 6p 7p 1s 4s 7s 1m 4m 7m")));
        EXPECT_EQ(PicturesOf(ButtonKind::ClaimPung), (Vector<String>{"Tile_0p"}));
        EXPECT_EQ(PicturesOf(ButtonKind::ClaimPung1), (Vector<String>{"Tile_5p"}));

        EXPECT_TRUE(ClickElement("Actions", "Pung1"));

        ASSERT_EQ(Hand().GetHand(kSeat1).melds.size(), 1u);
        EXPECT_EQ(Hand().GetHand(kSeat1).CountConcealed(Tile::RedFive(TileSuit::Dots)), 1) << "the pung without the red five keeps it";
    }

    TEST_F(MahjongTableActionsTest, AWindowOfMoreThanSevenButtonsNarrowsThemAndTheNextOneHasThemBack) {
        _game->SetSettings(RiichiSettings());
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, RiichiClaimModel("4p", kFiveChowsAndAKong)));

        ASSERT_EQ(OnScreenButtons().size(), static_cast<size_t>(kFullWidthButtons + 1));
        const UIElement& row = Require(Element("Actions", "ActionRow"));
        for (const ButtonKind kind : OnScreenButtons()) {
            const Rect& button = Require(Element("Actions", SpecOf(kind).element)).rect;
            EXPECT_FLOAT_EQ(button.w, kNarrowedButtonWidth) << SpecOf(kind).element;
            EXPECT_LE(button.y + button.h, row.rect.y + row.rect.h) << SpecOf(kind).element << " lies inside the lines of the row";
        }
        const Rect& chow = Require(Element("Actions", "Chow0")).rect;
        EXPECT_GE(Require(Element("Actions", "Chow0Tile0")).rect.x, chow.x);
        const Rect& last = Require(Element("Actions", "Chow0Tile2")).rect;
        EXPECT_LE(last.x + last.w, chow.x + chow.w);

        Lay(ClaimWindowModel());
        Draw();
        EXPECT_GT(Require(Element("Actions", "Pass")).rect.w, kNarrowedButtonWidth);
    }

    TEST_F(MahjongTableActionsTest, DeclareSaysRiichiAndItsSentenceTheBetWhereTheRulesAskOne) {
        const FixedWallSpec spec = SpecOf("1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd", "9p");
        const MahjongSettings riichi = RiichiSettings();
        _game->SetSettings(riichi);
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, RiichiModel(spec)));
        ASSERT_TRUE(_table->GetButtons()[ButtonKind::Declare].shown);
        EXPECT_EQ(Var("declareWord"), "Riichi");

        ASSERT_NO_FATAL_FAILURE(HoverOver("Declare"));
        Draw();
        EXPECT_EQ(HintOnScreen(), "Declare riichi: a bet of 1000, then click the tile to discard.");

        Lay(MakeModel(spec));
        Draw();
        EXPECT_EQ(Var("declareWord"), "Ready hand");
    }

    TEST_F(MahjongTableActionsTest, TheAbortButtonCallsTheDrawOfNineTerminals) {
        const FixedWallSpec spec = [] {
            FixedWallSpec made;
            made.hands[kSeat0] = "1p 9p 1s 9s 1m 9m Ew Sw Ww 2p 3p 4p 5s";
            made.hands[kSeat1] = "1m 4m 7m 1s 4s 7s 8m Ew Sw Ww Nw Gd Wd";
            made.hands[kSeat2] = "2m 5m 8m 2p 8p 2s 5s Sw Ww Nw Gd Wd Rd";
            made.hands[kSeat3] = "3m 3m 6m 6m 3s 3s 6s 6s 8s 8s 7p 7p 8m";
            made.live = "Nw";
            return made;
        }();
        _game->SetSettings(RiichiSettings());
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, RiichiModel(spec)));
        ASSERT_TRUE(_table->GetButtons()[ButtonKind::AbortDraw].shown);

        EXPECT_TRUE(ClickElement("Actions", "AbortDraw"));

        ASSERT_TRUE(Hand().Result().has_value());
        EXPECT_EQ(Hand().Result()->draw, DrawnKind::NineTerminals);
    }

}  // namespace BECore::Mahjong::Tests
