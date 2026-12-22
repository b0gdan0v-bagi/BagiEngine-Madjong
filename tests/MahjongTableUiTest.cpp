#include <BECore/Renderer/RendererManager.h>
#include <Events/RenderEvents.h>
#include <Mahjong/Table/TableLook.h>
#include <Mahjong/Table/UiPalette.h>
#include <Mahjong/Table/WindMarks.h>
#include <tests/ComputerTestSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/ShippedTableLayout.h>
#include <tests/UiStyleTestSupport.h>

/** The table as drawn (`Components/MahjongTableComponent.h`): the draw calls are read back through the fixture of `MahjongTableTestSupport.h`. Needs the engine services. */
namespace BECore::Mahjong::Tests {

    namespace {

        /// Seeds tried while looking for a table with a meld and for one where seat 0 deals.
        constexpr uint32_t kSeedsToTry = 40;
        /// Steps after which the live wall has certainly shrunk by a few stacks.
        constexpr int kStepsForTheWall = 40;
        /// Four winds, a dragon and plain tiles: 13 tiles.
        constexpr const char* kAllWindsHand = "Ew Sw Ww Nw Gd 1p 2p 3p 4s 5s 6s 7m 8m";
        /// The turn of the tiles of a seat at screen position `position`, worked out here and not taken from the layout.
        constexpr float TurnAt(int position) {
            return position == 1 ? 270.0f : (position == 3 ? 90.0f : 0.0f);
        }

    }  // namespace

    class MahjongTableUiTest : public MahjongTableTestBase {
    protected:
        /// A hand of four computers played until it has an open set, a bonus tile and discards (a copy of the model: any viewer can lay it).
        HandModel TableWithMeldBonusAndDiscards() {
            for (uint32_t seed = 1; seed <= kSeedsToTry; ++seed) {
                Start(kAllComputers, seed, true);
                if (::testing::Test::HasFatalFailure()) {
                    return Hand();
                }
                const bool found = StepUntil([&] {
                    int melds = 0;
                    int bonus = 0;
                    for (Seat seat = 0; seat < kSeatCount; ++seat) {
                        melds += static_cast<int>(Hand().GetHand(seat).melds.size());
                        bonus += static_cast<int>(Hand().GetHand(seat).bonus.size());
                    }
                    return melds > 0 && bonus > 0 && Hand().Discards().size() > 2;
                });
                if (found) {
                    return Hand();
                }
            }
            ADD_FAILURE() << "a table with an open set and a bonus tile";
            return Hand();
        }

        /// Seat `claimer` pungs the 5p that East (seat 0) discards; the person at seat 0 is the viewer.
        HandModel ClaimedPung(Seat claimer) {
            FixedWallSpec spec = SpecOf(kPlainHand, "5p");
            spec.hands[claimer] = kPairOfFivesHand;
            HandModel model = MakeModel(spec);
            EXPECT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
            EXPECT_TRUE(model.Claim(claimer, ClaimKind::Pung).has_value());
            return model;
        }

        /// The viewer (seat 0) holds all four winds, a dragon and plain tiles (13, and `9s` drawn by the dealer); the others hold quiet hands.
        HandModel TableWithAllWinds(Seat east, Wind roundWind) {
            FixedWallSpec spec = SpecOf(kAllWindsHand, "9s");
            return MakeModel(spec, east, roundWind);
        }

        /// What the bars of `kSeatWindMark` and `kRoundWindMark` along the top edge of `slot` say in the last draw: one bar over the whole width
        /// is `Seat` or `Round`, the seat bar over the left half and the round bar over the right half is `Both`.
        WindMark MarkDrawnOn(const TileSlot& slot) const {
            const float bar = kWindMarkBarHeight * LayoutScale(kViewWidth, kViewHeight);
            const auto covers = [&](const Color& color, float x0, float x1) {
                for (const Rect& rect : RectsOf(color)) {
                    if (rect.y == slot.rect.y && rect.h == bar && rect.x == x0 && rect.x + rect.w == x1) {
                        return true;
                    }
                }
                return false;
            };
            const float left = slot.rect.x;
            const float right = slot.rect.x + slot.rect.w;
            const float middle = slot.rect.x + slot.rect.w * 0.5f;
            if (covers(kSeatWindMark, left, middle) && covers(kRoundWindMark, middle, right)) {
                return WindMark::Both;
            }
            if (covers(kSeatWindMark, left, right)) {
                return WindMark::Seat;
            }
            return covers(kRoundWindMark, left, right) ? WindMark::Round : WindMark::None;
        }

        static int NotWallStacks(const TableLayout& layout) {
            int tiles = 0;
            for (const TileSlot& slot : layout.slots) {
                tiles += slot.role == SlotRole::WallStack ? 0 : 1;
            }
            return tiles;
        }
    };

    TEST_F(MahjongTableUiTest, TheSceneViewIsTheDesignSizeOfTheLayout) {
        const Scene* scene = TableScene();
        ASSERT_NE(scene, nullptr);
        EXPECT_FLOAT_EQ(scene->GetViewWidth(), kViewWidth);
        EXPECT_FLOAT_EQ(scene->GetViewHeight(), kViewHeight);
    }

    /// A renderer that gives no texture of its own (a backend that fails): the felt is the flat colour then.
    class RefusingRenderer : public TurnRecordingRenderer {
    public:
        IntrusivePtr<ITexture> CreateTexture(const uint8_t*, uint32_t, uint32_t, TextureMips) override {
            return {};
        }
    };

    TEST_F(MahjongTableUiTest, WithoutAnActiveGameOnlyTheFeltIsDrawn) {
        AppManager::GetInstance().Shutdown();
        ASSERT_EQ(MahjongGame::GetActive(), nullptr);
        _manager->SetActiveScene("MahjongScene"_intern);

        Draw();

        // The table draws the felt and nothing else (the canvases of the scene draw their own, with no match behind them)
        ASSERT_FALSE(_renderer->calls.empty());
        EXPECT_EQ(_renderer->calls[0].kind, DrawKind::Texture);
        EXPECT_TRUE(TileCalls().empty());
        EXPECT_TRUE(_table->GetLayout().slots.empty());
        EXPECT_EQ(RectsOf(Palette().feltRim).size(), 4u);
        EXPECT_EQ(RectsOf(Palette().feltLip).size(), 4u);
        EXPECT_TRUE(RectsOf(kTileShadow).empty());
    }

    TEST_F(MahjongTableUiTest, TheTableReadsItsColoursAgainWhenTheThemeChanges) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        const Color before = Palette().feltRim;
        EXPECT_EQ(RectsOf(before).size(), 4u);

        const Color other{before.r, static_cast<uint8_t>(before.g + 20), before.b, before.a};
        ASSERT_TRUE(CoreManager::GetUIThemes().Set(CoreManager::GetUIThemes().GetTheme(), "feltRim", other));
        Draw();

        EXPECT_TRUE(RectsOf(before).empty());
        EXPECT_EQ(RectsOf(other).size(), 4u);
    }

    TEST_F(MahjongTableUiTest, TheFeltIsOneTextureOverTheViewMadeOnceAndNotTheAtlas) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();

        const DrawCall& felt = _renderer->calls[0];
        ASSERT_EQ(felt.kind, DrawKind::Texture);
        EXPECT_NE(felt.texture, _atlasTexture);
        EXPECT_FALSE(felt.source.has_value()) << "the whole texture";
        EXPECT_FLOAT_EQ(felt.rect.x, 0.0f);
        EXPECT_FLOAT_EQ(felt.rect.y, 0.0f);
        EXPECT_FLOAT_EQ(felt.rect.w, kViewWidth);
        EXPECT_FLOAT_EQ(felt.rect.h, kViewHeight);
        EXPECT_TRUE(RectsOf(Palette().felt).empty());
        EXPECT_FLOAT_EQ(felt.texture->GetWidth(), static_cast<float>(kFeltTextureWidth));
        EXPECT_FLOAT_EQ(felt.texture->GetHeight(), static_cast<float>(kFeltTextureHeight));

        const ITexture* first = felt.texture;
        Draw();
        ASSERT_EQ(_renderer->calls[0].kind, DrawKind::Texture);
        EXPECT_EQ(_renderer->calls[0].texture, first) << "made once, not per frame";
    }

    TEST_F(MahjongTableUiTest, WithoutATextureTheFeltIsTheFlatColourFirstAndIsNotAskedForAgain) {
        auto refusing = New<RefusingRenderer>();
        refusing->width = kViewWidth;
        refusing->height = kViewHeight;
        _renderer = refusing;
        CoreManager::GetRendererManager().SetRenderer(_renderer);
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));

        Draw();
        Draw();

        ASSERT_FALSE(_renderer->calls.empty());
        EXPECT_EQ(_renderer->calls[0].kind, DrawKind::Rect);
        EXPECT_TRUE(SameColor(_renderer->calls[0].color, Palette().felt));
        EXPECT_FLOAT_EQ(_renderer->calls[0].rect.w, kViewWidth);
        EXPECT_FLOAT_EQ(_renderer->calls[0].rect.h, kViewHeight);
        for (const DrawCall& call : _renderer->calls) {
            EXPECT_FALSE(call.kind == DrawKind::Texture && call.rect.w == kViewWidth && call.rect.h == kViewHeight) << "no picture of the felt";
        }
    }

    TEST_F(MahjongTableUiTest, AnotherRendererGetsAFeltOfItsOwn) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        ASSERT_EQ(_renderer->calls[0].kind, DrawKind::Texture);

        auto second = New<TurnRecordingRenderer>();
        second->width = kViewWidth;
        second->height = kViewHeight;
        _renderer = second;
        CoreManager::GetRendererManager().SetRenderer(_renderer);
        Draw();

        ASSERT_EQ(_renderer->calls[0].kind, DrawKind::Texture) << "a felt made by this renderer";
        EXPECT_NE(_renderer->calls[0].texture, _atlasTexture);
        EXPECT_FLOAT_EQ(_renderer->calls[0].texture->GetWidth(), static_cast<float>(kFeltTextureWidth));
    }

    TEST_F(MahjongTableUiTest, ALostGpuDeviceMakesTheFeltAgainOnce) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        ASSERT_EQ(_renderer->calls[0].kind, DrawKind::Texture);
        // Held, so that the new felt cannot take the address of the old one
        const IntrusivePtr<const ITexture> lost(_renderer->calls[0].texture);
        const uint32_t made = _renderer->texturesCreated;

        RenderEvents::DeviceResetEvent::Emit(false);

        EXPECT_EQ(lost->GetRefCount(), 1) << "dropped before the event returns, not at the next draw";
        EXPECT_EQ(_renderer->texturesCreated, made);

        Draw();

        EXPECT_EQ(_renderer->texturesCreated, made + 1);
        ASSERT_EQ(_renderer->calls[0].kind, DrawKind::Texture);
        const ITexture* felt = _renderer->calls[0].texture;
        EXPECT_NE(felt, lost.Get());
        EXPECT_FLOAT_EQ(felt->GetWidth(), static_cast<float>(kFeltTextureWidth));
        EXPECT_FLOAT_EQ(felt->GetHeight(), static_cast<float>(kFeltTextureHeight));

        Draw();
        Draw();

        EXPECT_EQ(_renderer->texturesCreated, made + 1) << "made once after the loss";
        EXPECT_EQ(_renderer->calls[0].texture, felt);
    }

    namespace {

        /// The renderer backend's side of a reset, subscribed after the table, so the channel (last subscribed first) calls it **before** the
        /// table's drop: the felt is still held when its first phase runs. Makes its textures only in the second phase, as the real backend
        /// does, and notes what the table held at each phase.
        class EarlyCalledBackend : public SubscriptionHolder {
        public:
            EarlyCalledBackend(TurnRecordingRenderer& renderer, const IntrusivePtr<const ITexture>& watched) : _renderer(renderer), _watched(watched) {
                Subscribe<RenderEvents::DeviceResetEvent, &EarlyCalledBackend::OnReset>(this);
                Subscribe<RenderEvents::DeviceRestoredEvent, &EarlyCalledBackend::OnRestored>(this);
            }

            int refsInFirstPhase = 0;
            int refsInSecondPhase = 0;
            uint32_t madeInFirstPhase = 0;
            IntrusivePtr<ITexture> remade;

        private:
            void OnReset(const RenderEvents::DeviceResetEvent&) {
                refsInFirstPhase = _watched->GetRefCount();
                madeInFirstPhase = _renderer.texturesCreated;
            }

            void OnRestored(const RenderEvents::DeviceRestoredEvent&) {
                refsInSecondPhase = _watched->GetRefCount();
                const uint8_t pixel[4] = {1, 2, 3, 255};
                remade = _renderer.CreateTexture(pixel, 1, 1);
            }

            TurnRecordingRenderer& _renderer;
            const IntrusivePtr<const ITexture>& _watched;
        };

    }  // namespace

    TEST_F(MahjongTableUiTest, ADeviceResetDropsTheFeltWhateverTheOrderOfTheListeners) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        ASSERT_EQ(_renderer->calls[0].kind, DrawKind::Texture);
        const IntrusivePtr<const ITexture> lost(_renderer->calls[0].texture);
        const uint32_t before = _renderer->texturesCreated;
        EarlyCalledBackend backend(*_renderer, lost);

        RenderEvents::DeviceResetEvent::Emit(false);

        EXPECT_EQ(backend.refsInFirstPhase, 2) << "the backend ran first, while the table still held the felt";
        EXPECT_EQ(backend.madeInFirstPhase, before) << "no texture is made in the first phase";

        RenderEvents::DeviceRestoredEvent::Emit(false);
        EXPECT_EQ(backend.refsInSecondPhase, 1) << "the felt is gone before the backend remakes its textures: no live texture is freed after that";
        EXPECT_EQ(_renderer->texturesCreated, before + 1) << "the table makes nothing in the second phase, the next draw does";
        ASSERT_TRUE(backend.remade);

        Draw();

        EXPECT_EQ(_renderer->texturesCreated, before + 2);
        ASSERT_EQ(_renderer->calls[0].kind, DrawKind::Texture);
        const ITexture* felt = _renderer->calls[0].texture;
        EXPECT_NE(felt, lost.Get());
        EXPECT_NE(felt, backend.remade.Get());
        EXPECT_FLOAT_EQ(felt->GetWidth(), static_cast<float>(kFeltTextureWidth));
        EXPECT_EQ(backend.remade->GetRefCount(), 1) << "the backend's texture is still its own";
    }

    TEST_F(MahjongTableUiTest, AResetOfTheRenderTargetsAloneKeepsTheFelt) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        ASSERT_EQ(_renderer->calls[0].kind, DrawKind::Texture);
        const IntrusivePtr<const ITexture> felt(_renderer->calls[0].texture);
        const uint32_t made = _renderer->texturesCreated;

        RenderEvents::DeviceResetEvent::Emit(true);
        Draw();

        EXPECT_EQ(_renderer->texturesCreated, made);
        EXPECT_EQ(_renderer->calls[0].texture, felt.Get());
    }

    TEST_F(MahjongTableUiTest, TheRimIsFourRectanglesAlongTheEdgeAfterTheFelt) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();

        ASSERT_FALSE(_renderer->calls.empty());
        EXPECT_EQ(_renderer->calls[0].kind, DrawKind::Texture) << "the felt is first";
        const Vector<Rect> rim = RectsOf(Palette().feltRim);
        ASSERT_EQ(rim.size(), 4u);
        EXPECT_GT(CallsOf(Palette().feltRim).front(), 0u) << "the rim is drawn after the felt";
        float area = 0.0f;
        for (const Rect& side : rim) {
            area += side.w * side.h;
            EXPECT_TRUE(side.w == kRimWidth || side.h == kRimWidth) << "a rim side is as wide as the rim";
        }
        const float inner = (kViewWidth - 2.0f * kRimWidth) * (kViewHeight - 2.0f * kRimWidth);
        EXPECT_FLOAT_EQ(area, kViewWidth * kViewHeight - inner);
    }

    TEST_F(MahjongTableUiTest, TheLipIsFourBarsOnTheInnerSideOfTheRimAfterIt) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();

        const Vector<Rect> lip = RectsOf(Palette().feltLip);
        ASSERT_EQ(lip.size(), 4u);
        const Vector<size_t> rim = CallsOf(Palette().feltRim);
        ASSERT_EQ(rim.size(), 4u);
        EXPECT_GT(CallsOf(Palette().feltLip).front(), rim.back()) << "the lip is drawn after the rim";
        float area = 0.0f;
        for (size_t i = 0; i < lip.size(); ++i) {
            EXPECT_TRUE(lip[i].w == kFeltLipWidth || lip[i].h == kFeltLipWidth) << "a lip bar is as wide as the lip";
            EXPECT_GE(lip[i].x, kRimWidth) << "inside the rim";
            EXPECT_GE(lip[i].y, kRimWidth);
            EXPECT_LE(lip[i].x + lip[i].w, kViewWidth - kRimWidth);
            EXPECT_LE(lip[i].y + lip[i].h, kViewHeight - kRimWidth);
            area += lip[i].w * lip[i].h;
        }
        const float inner = (kViewWidth - 2.0f * kRimWidth) * (kViewHeight - 2.0f * kRimWidth);
        const float lipInset = kRimWidth + kFeltLipWidth;
        const float innerOfLip = (kViewWidth - 2.0f * lipInset) * (kViewHeight - 2.0f * lipInset);
        EXPECT_FLOAT_EQ(area, inner - innerOfLip) << "the bars meet at the corners and do not overlap";
    }

    TEST_F(MahjongTableUiTest, NoBoxIsPaintedUnderTheDiscardBlocksOrTheWall) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();

        // Right after the lip comes the ground of the centre panel (one geometry call), then only its marks up to the first seat plate
        const TableLayout& layout = _table->GetLayout();
        const Vector<size_t> lip = CallsOf(Palette().feltLip);
        ASSERT_EQ(lip.size(), 4u);
        const int ground = PanelCallAt(_renderer->calls, layout.zones.centerPanel, Palette());
        ASSERT_GE(ground, 0);
        EXPECT_EQ(static_cast<size_t>(ground), lip.back() + 1) << "the ground comes after the lip, with nothing between them";
        size_t next = static_cast<size_t>(ground) + 1;
        while (next < _renderer->calls.size() && (SameColor(_renderer->calls[next].color, kPanelTurnLight) || SameColor(_renderer->calls[next].color, kPanelDealerMark))) {
            ++next;
        }
        ASSERT_LT(next, _renderer->calls.size());
        EXPECT_EQ(static_cast<int>(next), PanelCallAt(_renderer->calls, layout.zones.seatPlates[0], Palette()));
    }

    TEST_F(MahjongTableUiTest, EachPanelIsOneGeometryCallThatStaysInsideItsZoneAndItsShadowMargin) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();

        const TableLayout& layout = _table->GetLayout();
        Vector<Rect> zones(layout.zones.seatPlates.begin(), layout.zones.seatPlates.end());
        zones.push_back(layout.zones.centerPanel);
        // The view is the output, so a unit is a pixel: the shadow reaches its offset and blur past the zone, the fill and the borders stay in it (a pixel of feather)
        const float shadowMargin = kShadowOffsetY + kShadowBlur;
        for (const Rect& zone : zones) {
            const int call = PanelCallAt(_renderer->calls, zone, Palette());
            ASSERT_GE(call, 0) << "the panel at " << zone.x << "," << zone.y;
            int sameBase = 0;
            for (const DrawCall& other : _renderer->calls) {
                const Optional<Rect> frame = BoxOfColor(other, Palette().seatPlateFrame);
                sameBase += (frame && SameBox(*frame, zone)) ? 1 : 0;
            }
            EXPECT_EQ(sameBase, 1) << "one base call per panel";
            for (const GeometryVertex& vertex : _renderer->calls[static_cast<size_t>(call)].vertices) {
                EXPECT_GE(vertex.x, zone.x - shadowMargin - kPanelBoxEpsilon);
                EXPECT_GE(vertex.y, zone.y - shadowMargin - kPanelBoxEpsilon);
                EXPECT_LE(vertex.x, zone.x + zone.w + shadowMargin + kPanelBoxEpsilon);
                EXPECT_LE(vertex.y, zone.y + zone.h + shadowMargin + kPanelBoxEpsilon);
                if (SameColor(vertex.color, Palette().seatPlate) || SameColor(vertex.color, Palette().seatPlateDeep)) {
                    EXPECT_GE(vertex.x, zone.x - kPanelBoxEpsilon) << "the fill is inside the zone";
                    EXPECT_LE(vertex.x, zone.x + zone.w + kPanelBoxEpsilon);
                    EXPECT_GE(vertex.y, zone.y - kPanelBoxEpsilon);
                    EXPECT_LE(vertex.y, zone.y + zone.h + kPanelBoxEpsilon);
                }
            }
        }
    }

    TEST_F(MahjongTableUiTest, TwoDrawsOfAnUnchangedTableLeaveTheScratchListsOfThePanelsAsTheyWere) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        Draw();
        const MahjongTableComponent::PanelScratch first = _table->PanelScratchCapacity();
        EXPECT_GT(first.vertices, 0u);
        EXPECT_GT(first.indices, 0u);
        Draw();
        EXPECT_EQ(_table->PanelScratchCapacity(), first);
        Draw();
        EXPECT_EQ(_table->PanelScratchCapacity(), first);
        // A table that moves on (the turn goes to another plate) does not outgrow the first capacity either
        ASSERT_TRUE(_game->GetSession().StepComputer().has_value());
        Draw();
        EXPECT_EQ(_table->PanelScratchCapacity(), first);
    }

    TEST_F(MahjongTableUiTest, EveryTileThatIsNotAWallStackHasAShadowOfTwoOffsetLayers) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();

        const TableLayout& layout = _table->GetLayout();
        const Vector<Rect> tight = RectsOf(kTileShadow);
        const Vector<Rect> soft = RectsOf(kTileShadowSoft);
        ASSERT_EQ(static_cast<int>(tight.size()), NotWallStacks(layout));
        ASSERT_EQ(soft.size(), tight.size()) << "one pair per tile";
        // The shadows lie under all faces: no tile drops one on its neighbour
        size_t firstFace = 0;
        while (firstFace < _renderer->calls.size() && !IsTileDraw(_renderer->calls[firstFace])) {
            ++firstFace;
        }
        EXPECT_LT(CallsOf(kTileShadowSoft).back(), CallsOf(kTileShadow).front()) << "the wider layer is under the tight one";
        EXPECT_LT(CallsOf(kTileShadow).back(), firstFace);
        const auto countOf = [](const Vector<Rect>& rects, const Rect& want) {
            return std::count_if(rects.begin(), rects.end(), [&](const Rect& rect) { return SameRect(rect, want, kSlotTolerance); });
        };
        for (const TileSlot& slot : layout.slots) {
            if (slot.role == SlotRole::WallStack) {
                continue;
            }
            const Vec2 scale = ItemScaleOf(slot);
            const Rect wider(slot.rect.x, slot.rect.y, slot.rect.w + 2.0f * kTileShadowSoftMargin * scale.x, slot.rect.h + 2.0f * kTileShadowSoftMargin * scale.y);
            EXPECT_EQ(countOf(tight, ItemShadowOf(slot)), 1) << "seat " << slot.seat << " role " << static_cast<int>(slot.role) << " index " << slot.index;
            EXPECT_EQ(countOf(soft, wider), 1) << "seat " << slot.seat << " role " << static_cast<int>(slot.role) << " index " << slot.index;
        }
        EXPECT_LT(kTileShadowSoft.a, kTileShadow.a) << "the wider layer is the fainter";
    }

    TEST_F(MahjongTableUiTest, TheWallIsDrawnFromTheStackCellAndHasNoShadow) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();

        const TableLayout& layout = _table->GetLayout();
        const Vector<DrawCall> calls = TileCalls();
        ASSERT_EQ(calls.size(), layout.slots.size());
        int stacks = 0;
        for (size_t i = 0; i < calls.size(); ++i) {
            if (layout.slots[i].role != SlotRole::WallStack) {
                continue;
            }
            ++stacks;
            ASSERT_TRUE(calls[i].source.has_value());
            EXPECT_TRUE(SameRect(*calls[i].source, StackRect())) << "stack " << stacks;
            EXPECT_TRUE(SameRect(calls[i].rect, layout.slots[i].rect));
        }
        EXPECT_GT(stacks, 0);
        EXPECT_EQ(static_cast<int>(RectsOf(kTileShadow).size()), NotWallStacks(layout)) << "no shadow under a stack";
    }

    TEST_F(MahjongTableUiTest, TheViewerSeesItsOwnHandFaceUpAndTheOthersFaceDown) {
        bool sawEastAtSeat0 = false;
        for (uint32_t seed = 1; seed <= kSeedsToTry; ++seed) {
            ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup, seed));
            Draw();

            const PlayerHand& own = Hand().GetHand(0);
            ASSERT_EQ(_table->GetLayout().viewer, 0);
            EXPECT_EQ(own.concealed.size(), Hand().East() == 0 ? kDealtTiles + 1u : static_cast<size_t>(kDealtTiles)) << "seed " << seed;
            sawEastAtSeat0 = sawEastAtSeat0 || Hand().East() == 0;
            ASSERT_NO_FATAL_FAILURE(ExpectTableDrawn(false, 0)) << "seed " << seed;
            EXPECT_EQ(FaceUpHandTiles(0), static_cast<int>(own.concealed.size())) << "seed " << seed;
            for (Seat seat = 1; seat < kSeatCount; ++seat) {
                EXPECT_EQ(FaceUpHandTiles(seat), 0) << "no face of seat " << seat << ", seed " << seed;
            }
        }
        EXPECT_TRUE(sawEastAtSeat0) << "one of the seeds deals 14 tiles to the viewer";
    }

    TEST_F(MahjongTableUiTest, TheViewerSeatSitsAtTheBottomWhicheverSeatItIs) {
        SeatSetup seats = kAllComputers;
        seats[2] = SeatKind::Person;
        ASSERT_NO_FATAL_FAILURE(Start(seats));

        Draw();

        EXPECT_EQ(_table->GetLayout().viewer, 2);
        ASSERT_NO_FATAL_FAILURE(ExpectTableDrawn(false, 2));
        EXPECT_EQ(FaceUpHandTiles(2), static_cast<int>(Hand().GetHand(2).concealed.size()));
    }

    TEST_F(MahjongTableUiTest, ASpectatorSeesEveryConcealedTileWhileThePlayIsOn) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        ASSERT_TRUE(StepUntil([&] { return !Hand().Discards().empty(); }));

        Draw();

        ASSERT_NO_FATAL_FAILURE(ExpectTableDrawn(true, kNoSeat));
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(FaceUpHandTiles(seat), static_cast<int>(Hand().GetHand(seat).concealed.size())) << "seat " << seat;
        }
    }

    TEST_F(MahjongTableUiTest, WhileTheScreenIsCoveredNoConcealedTileIsFaceUp) {
        ASSERT_NO_FATAL_FAILURE(Start(kTwoPeople));
        TableSession& session = _game->GetSession();
        session.RunComputers();
        ASSERT_TRUE(session.HandoffPending());

        Draw();

        ASSERT_NO_FATAL_FAILURE(ExpectTableDrawn(false, kNoSeat));
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(FaceUpHandTiles(seat), 0) << "seat " << seat;
        }

        const Seat actor = session.Actor();
        session.Reveal();
        Draw();

        ASSERT_FALSE(session.HandoffPending());
        EXPECT_EQ(_table->GetLayout().viewer, actor);
        ASSERT_NO_FATAL_FAILURE(ExpectTableDrawn(false, actor));
        EXPECT_EQ(FaceUpHandTiles(actor), static_cast<int>(Hand().GetHand(actor).concealed.size()));
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (seat != actor) {
                EXPECT_EQ(FaceUpHandTiles(seat), 0) << "seat " << seat;
            }
        }
    }

    TEST_F(MahjongTableUiTest, AllFourHandsAreFaceUpWhenTheHandIsOver) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        _game->GetSession().RunComputers();
        ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);

        Draw();

        ASSERT_NO_FATAL_FAILURE(ExpectTableDrawn(true, kNoSeat));
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(FaceUpHandTiles(seat), static_cast<int>(Hand().GetHand(seat).concealed.size())) << "seat " << seat;
        }
    }

    TEST_F(MahjongTableUiTest, ThePersonSeesEveryHandAfterTheHandIsOverToo) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        TableSession& session = _game->GetSession();
        // The person always discards its first tile; the computers play on until the hand ends
        for (int step = 0; step < kActionLimit && session.GetPhase() == SessionPhase::Playing; ++step) {
            session.RunComputers();
            if (session.GetPhase() != SessionPhase::Playing) {
                break;
            }
            const auto legal = Hand().LegalActions(session.Actor());
            ASSERT_FALSE(legal.empty());
            ASSERT_TRUE(session.PerformPerson(legal.back()).has_value());
        }
        ASSERT_EQ(session.GetPhase(), SessionPhase::HandOver);

        Draw();

        ASSERT_NO_FATAL_FAILURE(ExpectTableDrawn(true, kNoSeat));
    }

    TEST_F(MahjongTableUiTest, MeldsBonusTilesAndDiscardsAreDrawnWhereTheLayoutSaysAndTheWallFollowsTheDraws) {
        bool found = false;
        for (uint32_t seed = 1; seed <= kSeedsToTry && !found; ++seed) {
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers, seed, true));
            found = StepUntil([&] {
                int melds = 0;
                int bonus = 0;
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    melds += static_cast<int>(Hand().GetHand(seat).melds.size());
                    bonus += static_cast<int>(Hand().GetHand(seat).bonus.size());
                }
                return melds > 0 && bonus > 0 && Hand().Discards().size() > 2;
            });
        }
        ASSERT_TRUE(found) << "a table with an open set and a bonus tile";

        Draw();

        ASSERT_NO_FATAL_FAILURE(ExpectTableDrawn(true, kNoSeat));
        const TableLayout expected = MakeTableLayout(InputOf(Hand()));
        const TableLayout& drawn = _table->GetLayout();
        ASSERT_EQ(drawn.slots.size(), expected.slots.size());
        Array<int, 5> roles{};
        for (size_t i = 0; i < expected.slots.size(); ++i) {
            EXPECT_EQ(drawn.slots[i].role, expected.slots[i].role) << i;
            EXPECT_EQ(drawn.slots[i].rect.x, expected.slots[i].rect.x) << i;
            EXPECT_EQ(drawn.slots[i].rect.y, expected.slots[i].rect.y) << i;
            ++roles[static_cast<size_t>(drawn.slots[i].role)];
        }
        EXPECT_GT(roles[static_cast<size_t>(SlotRole::MeldTile)], 0);
        EXPECT_GT(roles[static_cast<size_t>(SlotRole::BonusTile)], 0);
        EXPECT_EQ(roles[static_cast<size_t>(SlotRole::DiscardTile)], static_cast<int>(Hand().Discards().size()));
        EXPECT_EQ(roles[static_cast<size_t>(SlotRole::WallStack)], WallStackCount(static_cast<int>(Hand().GetWall().Remaining())));

        // More draws, fewer stacks
        const int stacksBefore = roles[static_cast<size_t>(SlotRole::WallStack)];
        const int remainingBefore = static_cast<int>(Hand().GetWall().Remaining());
        for (int step = 0; step < kStepsForTheWall && _game->GetSession().GetPhase() == SessionPhase::Playing; ++step) {
            ASSERT_TRUE(_game->GetSession().StepComputer().has_value());
        }
        Draw();
        int stacksAfter = 0;
        for (const TileSlot& slot : _table->GetLayout().slots) {
            stacksAfter += slot.role == SlotRole::WallStack ? 1 : 0;
        }
        ASSERT_LT(static_cast<int>(Hand().GetWall().Remaining()), remainingBefore);
        EXPECT_EQ(stacksAfter, WallStackCount(static_cast<int>(Hand().GetWall().Remaining())));
        EXPECT_LE(stacksAfter, stacksBefore);
    }

    TEST_F(MahjongTableUiTest, TheTilesOfTheSideSeatsAreTurnedTowardsTheTableForEveryViewerAndNoOtherTileIs) {
        const HandModel table = TableWithMeldBonusAndDiscards();
        ASSERT_FALSE(HasFailure());
        for (const Seat viewer : {kSeat0, kSeat2}) {
            SeatSetup seats = kAllComputers;
            seats[viewer] = SeatKind::Person;
            ASSERT_NO_FATAL_FAILURE(Start(seats));
            Lay(table);
            Draw();

            const TableLayout& layout = _table->GetLayout();
            ASSERT_EQ(layout.viewer, viewer);
            size_t sideSlots = 0;
            for (const TileSlot& slot : layout.slots) {
                const int position = slot.role == SlotRole::WallStack ? 0 : SeatPosition(viewer, slot.seat);
                EXPECT_EQ(slot.rotation, TurnAt(position)) << "viewer " << viewer << " seat " << slot.seat << " role " << static_cast<int>(slot.role);
                sideSlots += slot.rotation != 0.0f ? 1 : 0;
                if (slot.rotation != 0.0f) {
                    EXPECT_GT(slot.rect.w, slot.rect.h) << "a turned tile lies on its side";
                }
            }
            ASSERT_GT(sideSlots, 0u);
            // A tile is turned exactly when its slot is
            ASSERT_NO_FATAL_FAILURE(ExpectTableDrawn(false, viewer));
            // The shadows and the marks of a turned tile turn with it, by quarter turns
            for (const TurnedDraw& draw : _renderer->turned) {
                EXPECT_FLOAT_EQ(std::abs(std::remainder(draw.transform.rotation, 180.0f)), 90.0f) << "viewer " << viewer;
            }
        }
    }

    TEST_F(MahjongTableUiTest, TheClaimedEdgeBarOfASideSeatSetLiesInsideTheScreenRectangleOnTheSideOfTheClaimEdge) {
        for (const Seat claimer : {kSeat1, kSeat3}) {
            ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
            Lay(ClaimedPung(claimer));
            Draw();

            const TileSlot* claimed = nullptr;
            for (const TileSlot& slot : _table->GetLayout().slots) {
                if (slot.claimEdge != Edge::None) {
                    ASSERT_EQ(claimed, nullptr) << "one claimed tile";
                    claimed = &slot;
                }
            }
            ASSERT_NE(claimed, nullptr) << "seat " << claimer;
            ASSERT_EQ(claimed->seat, claimer);
            ASSERT_NE(claimed->rotation, 0.0f);
            EXPECT_EQ(claimed->claimEdge, Edge::Bottom) << "seat 0, where the claim came from, is at the bottom of the screen";
            const Vector<Rect> bars = RectsOf(kClaimedEdge);
            ASSERT_EQ(bars.size(), 1u) << "seat " << claimer;
            EXPECT_TRUE(SameRect(bars[0], ItemClaimBarOf(*claimed), kSlotTolerance))
                << "flush with the bottom edge of the screen rectangle and as wide as the lying tile: " << bars[0].x << "," << bars[0].y << " " << bars[0].w << "x" << bars[0].h;
            EXPECT_LT(bars[0].h, claimed->rect.h);
        }
    }

    TEST_F(MahjongTableUiTest, TheOwnWindAndTheRoundWindOfTheViewerAreMarkedOnItsHandTilesAndNoOtherTile) {
        struct Case {
            const char* name;
            Seat east;
            Wind roundWind;
            WindMark onEastTile, onSouthTile, onWestTile, onNorthTile;
        };
        // Seat 0 is East when it deals and South when seat 3 does; the round is East or South
        const Case cases[] = {
            {"East in the East round", kSeat0, Wind::East, WindMark::Both, WindMark::None, WindMark::None, WindMark::None},
            {"East in the South round", kSeat0, Wind::South, WindMark::Seat, WindMark::Round, WindMark::None, WindMark::None},
            {"South in the East round", kSeat3, Wind::East, WindMark::Round, WindMark::Seat, WindMark::None, WindMark::None},
            {"South in the South round", kSeat3, Wind::South, WindMark::None, WindMark::Both, WindMark::None, WindMark::None},
            {"North in the West round", kSeat1, Wind::West, WindMark::None, WindMark::None, WindMark::Round, WindMark::Seat},
        };
        for (const Case& test : cases) {
            ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
            Lay(TableWithAllWinds(test.east, test.roundWind));
            Draw();

            const Seat viewer = _table->GetLayout().viewer;
            ASSERT_EQ(viewer, kSeat0) << test.name;
            ASSERT_EQ(Hand().SeatWind(viewer), MakeSeatWinds(test.east)[viewer]) << test.name;
            const PlayerHand& own = Hand().GetHand(viewer);
            int rects = 0;
            int hand = 0;
            for (const TileSlot& slot : _table->GetLayout().slots) {
                if (slot.role != SlotRole::HandTile || slot.seat != viewer) {
                    continue;
                }
                ++hand;
                const Tile tile = own.concealed[static_cast<size_t>(slot.index)];
                const WindMark want = tile == T("Ew") ? test.onEastTile : tile == T("Sw") ? test.onSouthTile : tile == T("Ww") ? test.onWestTile : tile == T("Nw") ? test.onNorthTile : WindMark::None;
                EXPECT_EQ(MarkDrawnOn(slot), want) << test.name << ", " << ToStd(ToString(tile));
                rects += want == WindMark::None ? 0 : (want == WindMark::Both ? 2 : 1);
            }
            EXPECT_EQ(hand, static_cast<int>(own.concealed.size())) << test.name;
            // A tile that is both has two rectangles, the others one each, and nothing else is drawn in these colours
            EXPECT_EQ(static_cast<int>(RectsOf(kSeatWindMark).size() + RectsOf(kRoundWindMark).size()), rects) << test.name;
        }
    }

    TEST_F(MahjongTableUiTest, NoWindIsMarkedForASpectatorOrUnderTheCover) {
        const HandModel model = TableWithAllWinds(kSeat0, Wind::South);
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        Lay(model);
        Draw();
        EXPECT_TRUE(RectsOf(kSeatWindMark).empty());
        EXPECT_TRUE(RectsOf(kRoundWindMark).empty());

        ASSERT_NO_FATAL_FAILURE(Start(kTwoPeople));
        Lay(model);
        _game->GetSession().RunComputers();
        ASSERT_TRUE(_game->GetSession().HandoffPending());
        Draw();
        EXPECT_TRUE(RectsOf(kSeatWindMark).empty());
        EXPECT_TRUE(RectsOf(kRoundWindMark).empty());

        _game->GetSession().Reveal();
        Draw();
        EXPECT_FALSE(RectsOf(kSeatWindMark).empty()) << "the person who pressed Show sees the marks of its hand";
    }

    TEST_F(MahjongTableUiTest, DrawingChangesNothing) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        ASSERT_TRUE(StepUntil([&] { return _game->GetSession().ActorIsPerson(); }));
        const String hand = Snapshot(Hand());
        const uint64_t version = _game->GetSession().Version();
        const Seat viewer = _game->GetSession().Viewer();

        Draw();
        Draw();

        EXPECT_EQ(Snapshot(Hand()), hand);
        EXPECT_EQ(_game->GetSession().Version(), version);
        EXPECT_EQ(_game->GetSession().Viewer(), viewer);
    }

    /// The cases about the table's own draw of tiles, the item board switched off.
    class MahjongTableUiOwnDrawTest : public MahjongTableUiTest {
    protected:
        bool OnBoard() const override {
            return false;
        }
    };

    TEST_F(MahjongTableUiOwnDrawTest, EveryShadowIsTheWhiteSquareOfTheAtlasDrawnUpright) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();

        for (const Color& color : {kTileShadowSoft, kTileShadow}) {
            const Vector<size_t> shadows = CallsOf(color);
            ASSERT_EQ(static_cast<int>(shadows.size()), NotWallStacks(_table->GetLayout()));
            for (const size_t i : shadows) {
                const DrawCall& call = _renderer->calls[i];
                EXPECT_EQ(call.kind, DrawKind::Texture) << "call " << i;
                EXPECT_EQ(call.texture, _atlasTexture) << "call " << i;
                EXPECT_TRUE(SameSource(call, WhiteRect())) << "call " << i;
                EXPECT_EQ(_renderer->TurnOf(i), nullptr) << "call " << i << ": a shadow lies on the screen rectangle, also under a turned tile";
            }
        }
    }

    TEST_F(MahjongTableUiOwnDrawTest, WithNoMarkOverATileNothingComesBetweenTheTilesAndTheirShadowsToEndTheBatch) {
        // A fresh deal watched by computers: no seat has a mark on its tiles
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        Draw();

        const auto fromAtlas = [this](const DrawCall& call) { return call.kind == DrawKind::Texture && call.texture == _atlasTexture; };
        const Vector<DrawCall>& calls = _renderer->calls;
        const auto first = std::find_if(calls.begin(), calls.end(), fromAtlas);
        ASSERT_NE(first, calls.end());
        const auto end = std::find_if(calls.rbegin(), calls.rend(), fromAtlas).base();
        EXPECT_TRUE(std::all_of(first, end, fromAtlas));
        const TableLayout& layout = _table->GetLayout();
        EXPECT_EQ(end - first, static_cast<ptrdiff_t>(layout.slots.size()) + 2 * NotWallStacks(layout));
    }

    TEST_F(MahjongTableUiOwnDrawTest, WithoutAnAtlasEveryShadowIsAPlainRectangle) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        RemoveAtlasTexture();
        Draw();

        for (const Color& color : {kTileShadowSoft, kTileShadow}) {
            const Vector<size_t> shadows = CallsOf(color);
            ASSERT_EQ(static_cast<int>(shadows.size()), NotWallStacks(_table->GetLayout()));
            for (const size_t i : shadows) {
                EXPECT_EQ(_renderer->calls[i].kind, DrawKind::Rect) << "call " << i;
            }
        }
    }

    TEST_F(MahjongTableUiOwnDrawTest, WithoutAnAtlasTheTilesAreRectanglesAndTheLayoutIsTheSame) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        const size_t slots = _table->GetLayout().slots.size();
        ASSERT_GT(slots, 0u);

        RemoveAtlasTexture();
        Draw();

        EXPECT_TRUE(TileCalls().empty());
        EXPECT_EQ(_table->GetLayout().slots.size(), slots);
        EXPECT_GE(_renderer->calls.size(), slots) << "a rectangle for every tile";
    }

    TEST_F(MahjongTableUiOwnDrawTest, WithoutAnAtlasTheSideSeatsFacesAreTurnedRectanglesOverTheSameScreenRectangle) {
        const HandModel table = TableWithMeldBonusAndDiscards();
        ASSERT_FALSE(HasFailure());
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        Lay(table);
        RemoveAtlasTexture();
        Draw();

        const TableLayout& layout = _table->GetLayout();
        EXPECT_TRUE(TileCalls().empty());
        size_t sideSlots = 0;
        for (const TileSlot& slot : layout.slots) {
            if (slot.rotation == 0.0f) {
                continue;
            }
            ++sideSlots;
            const Rect upright = UprightRect(slot.rect, slot.rotation);
            // The face: a turned rectangle with the unturned rectangle of the slot, about the centre of the slot, over the slot's screen rectangle
            bool found = false;
            for (const TurnedDraw& draw : _renderer->turned) {
                const DrawCall& call = _renderer->calls[draw.call];
                if (draw.upright.x == upright.x && draw.upright.y == upright.y && draw.upright.w == upright.w && draw.upright.h == upright.h && draw.transform.rotation == slot.rotation) {
                    EXPECT_EQ(call.kind, DrawKind::Rect);
                    EXPECT_EQ(draw.transform.pivotX, RectCentreX(slot.rect));
                    EXPECT_EQ(draw.transform.pivotY, RectCentreY(slot.rect));
                    EXPECT_EQ(call.rect.x, slot.rect.x);
                    EXPECT_EQ(call.rect.y, slot.rect.y);
                    EXPECT_EQ(call.rect.w, slot.rect.w);
                    EXPECT_EQ(call.rect.h, slot.rect.h);
                    found = true;
                    break;
                }
            }
            EXPECT_TRUE(found) << "seat " << slot.seat << " role " << static_cast<int>(slot.role) << " index " << slot.index;
        }
        ASSERT_GT(sideSlots, 0u);
        for (const TurnedDraw& draw : _renderer->turned) {
            EXPECT_TRUE(draw.transform.rotation == 90.0f || draw.transform.rotation == 270.0f);
            EXPECT_EQ(_renderer->calls[draw.call].kind, DrawKind::Rect);
        }
    }

}  // namespace BECore::Mahjong::Tests
