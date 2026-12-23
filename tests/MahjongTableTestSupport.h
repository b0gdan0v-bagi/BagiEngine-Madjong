#pragma once

#include <Apps/AppManager.h>
#include <BECore/Bindings/BindingsComponent.h>
#include <BECore/Board/ItemBoardComponent.h>
#include <BECore/Board/ItemGesturesComponent.h>
#include <BECore/GameManager/CoreManager.h>
#include <BECore/Memory/FrameArena.h>
#include <BECore/Reflection/XmlDeserializer.h>
#include <BECore/Renderer/RendererManager.h>
#include <BECore/Scene/Components/SpriteRendererComponent.h>
#include <BECore/Scene/Scene.h>
#include <BECore/Scene/SceneManager.h>
#include <BECore/Scene/SceneNode.h>
#include <BECore/Scene/SceneNodeFiles.h>
#include <BECore/Text/FontAtlasLibrary.h>
#include <BECore/Time/Time.h>
#include <BECore/UI/UICanvasComponent.h>
#include <BECore/UI/UIEnvironment.h>
#include <BECore/UI/UIVars.h>
#include <Common/EngineEnvironment.h>
#include <Common/EvictProbe.h>
#include <Common/RecordingRenderer.h>
#include <Common/Require.h>
#include <Common/UILayoutMatrix.h>
#include <Events/ApplicationEvents.h>
#include <Events/InputEvents.h>
#include <Mahjong/Components/MahjongHintsComponent.h>
#include <Mahjong/Components/MahjongHudComponent.h>
#include <Mahjong/Components/MahjongPaceComponent.h>
#include <Mahjong/Components/MahjongPointerWatchComponent.h>
#include <Mahjong/Components/MahjongTableComponent.h>
#include <Mahjong/Components/MahjongTableGroundComponent.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/Table/TablePalette.h>
#include <Mahjong/Table/TableRegions.h>
#include <Mahjong/Table/TapSelect.h>
#include <Mahjong/Table/TileAtlas.h>
#include <Mahjong/Table/TileFlights.h>
#include <Mahjong/Table/UiPalette.h>
#include <gtest/gtest.h>
#include <tests/AtlasTestSupport.h>
#include <tests/ComputerTestSupport.h>
#include <tests/GameFileEnvironments.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongButtonSupport.h>
#include <tests/SessionTestSupport.h>
#include <tests/ShippedBindings.h>
#include <tests/ShippedScene.h>
#include <tests/ShippedTableLayout.h>
#include <tests/StringsTestSupport.h>
#include <tests/UiStyleTestSupport.h>

/**
 * The fixture `MahjongTableTestBase` loads the shipped scene (`ShippedScene.h`: `config/SceneConfig.xml` with its node files expanded,
 * read from the source tree: a game's content is not mounted in the test environment), starts the game through
 * `AppManager` and draws the scene into a `RecordingRenderer` as big as the view of the scene, so the view transform is the identity:
 * a call's rect is a slot of the layout and a click at a point of the view is a click at that pixel. Header only; needs the engine services.
 */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    inline constexpr uint32_t kSeed = 7;
    inline constexpr SeatSetup kTwoPeople{SeatKind::Person, SeatKind::Person, SeatKind::Computer, SeatKind::Computer};
    /// A stand-in atlas: the draw calls carry the source rects, the pixels do not matter.
    inline constexpr uint32_t kTextureSide = 4;
    /// Actions of a hand played by computers; a loop fails fast.
    inline constexpr int kActionLimit = 600;
    inline constexpr SeatSetup kPersonAtSeat1{SeatKind::Computer, SeatKind::Person, SeatKind::Computer, SeatKind::Computer};
    /// Two steps of the clock through one blink period of a claim's marks, exact in floats: the first ends in the off half, the second ends
    /// the period.
    inline constexpr float kOffHalf = 0.375f;
    inline constexpr float kEndOfPeriod = 0.125f;
    static_assert(kOffHalf + kEndOfPeriod == kClaimBlinkSeconds);
    /// The computers' steps a case plays one after another by hand, each followed by its flight: the flights together stay short of the
    /// computers' pause on the clock of the table, so the component does not step on its own.
    inline constexpr int kFlightSteps = 3;
    static_assert(kFlightSteps * kTileFlightSeconds < kComputerStepSeconds);
    /// Half of a tile's flight, for a case that looks at the middle of it.
    inline constexpr float kHalfFlight = kTileFlightSeconds * 0.5f;
    /// East's 13 tiles of a hand that is far from waiting.
    inline constexpr const char* kPlainHand = "1p 4p 7p 1s 4s 7s 1m 4m 7m Sw Ew Gd Rd";
    /// A discarded 5p gives this hand a pung and the chows 4-6p and 5-7p.
    inline constexpr const char* kPairOfFivesHand = "4p 5p 5p 6p 7p 2s 5s 8s 2m 5m 8m Ww Nw";

    /// East (seat 0, holding `kPlainHand`) has discarded the 5p it drew, and the claim window is open for seat 1, which holds `seat1`.
    inline HandModel ClaimWindowModel(const char* seat1 = kPairOfFivesHand) {
        FixedWallSpec spec = SpecOf(kPlainHand, "5p");
        spec.hands[kSeat1] = seat1;
        HandModel model = MakeModel(spec);
        EXPECT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
        EXPECT_EQ(model.GetPhase(), Phase::Claim);
        return model;
    }

    /// A hand that wins on a 5p.
    inline constexpr const char* kWaitsOn5p = "4p 6p 1s 2s 3s 4m 5m 6m 7s 8s 9s Rd Rd";

    /// Seat 2 has discarded a 5p, and the claim window is open for seat 1 alone, which declared and wins on it.
    inline HandModel ModelToWinOnADiscard() {
        FixedWallSpec spec = SpecOf(kPlainHand, "9p Gd 5p");
        spec.hands[kSeat1] = kWaitsOn5p;
        HandModel model = MakeModel(spec);
        EXPECT_TRUE(Lap(model, "9p Gd", {kSeat1}));
        EXPECT_TRUE(model.Discard(kSeat2, T("5p")).has_value());
        return model;
    }

    /// The node `Bursts` under the root of `scene`; empty when there is none, or no scene.
    inline IntrusivePtr<SceneNode> BurstsNodeOf(Scene* scene) {
        if (scene != nullptr) {
            for (const auto& node : scene->GetRootNode().GetChildren()) {
                if (node->GetName() == "Bursts"_intern) {
                    return node;
                }
            }
        }
        return {};
    }

    /**
     * `seconds` of game time pass on the clock of the scene, and the active scene updates (the pace of the computers, the highlight, the flights
     * and the marks run on it). `Time::Advance` cuts a frame to `Time::kMaxFrameTime` and a hand-made `SceneUpdateEvent` no longer reaches the
     * components, so a long wait is a run of frames of at most that length (exact in binary) with an update after each: several updates, not one. A wait of more than one pause of the computers lets
     * them play on: an action each time the pause has run.
     */
    inline void Elapse(float seconds) {
        constexpr float kMaxFrame = static_cast<float>(Time::kMaxFrameTime);
        const SceneManager* scenes = CoreManager::FindSceneManager();
        for (float left = seconds; left > 0.0f;) {
            const float frame = eastl::min(left, kMaxFrame);
            CoreManager::GetTime().Advance(frame);
            if (scenes != nullptr && scenes->GetActiveScene() != nullptr) {
                scenes->UpdateAll();
            }
            left -= frame;  // exact: a quarter taken from a float of at least a quarter loses no bit, so the frames add up to `seconds`
        }
    }

    /// The view variants the shipped scene declares, in the order of the file (`MahjongSceneFilesTest` holds the file to it): the portrait
    /// view (`orientation:portrait`), the narrow one (`orientation:landscape;maxAspect:1.55`) and the wide one (`minAspect:2`, the landscape
    /// table with a wing on each side), each with the design size of its shape. The windows of the tests pick their view from it.
    inline const Vector<SceneViewVariant>& SceneViewVariants() {
        static const Vector<SceneViewVariant> variants = [] {
            SceneViewVariant portrait;
            portrait.name = "Portrait"_intern;
            portrait.when.orientation = UIOrientation::Portrait;
            portrait.width = kPortraitViewWidth;
            portrait.height = kPortraitViewHeight;
            SceneViewVariant narrow;
            narrow.name = "Narrow"_intern;
            narrow.when.orientation = UIOrientation::Landscape;
            narrow.when.maxAspect = kNarrowMaxAspect;
            narrow.width = kNarrowViewWidth;
            narrow.height = kNarrowViewHeight;
            SceneViewVariant wide;
            wide.name = "Wide"_intern;
            wide.when.minAspect = kWideMinAspect;
            wide.width = kWideViewWidth;
            wide.height = kViewHeight;
            return Vector<SceneViewVariant>{portrait, narrow, wide};
        }();
        return variants;
    }

    /// The view the scene draws with in an output of this size (`SceneViewSelector::Pick` over `SceneViewVariants`).
    inline ActiveSceneView ViewOfOutput(float outputWidth, float outputHeight) {
        const auto& variants = SceneViewVariants();
        return SceneViewSelector::Pick(kViewWidth, kViewHeight, Span<const SceneViewVariant>(variants.data(), variants.size()), outputWidth, outputHeight);
    }

    /// The input of the table with every zone at its capacity (14 concealed tiles, four kongs and 8 bonus tiles a seat, 100 discards, the
    /// 144-tile wall). `viewer` is the seat at the bottom (the zones are the same, the seats turn).
    inline TableInput WorstCaseTableInput(Seat viewer = 0) {
        constexpr int kMostDiscards = 100;  // longer than any hand leaves (136 tiles, 52 in the hands at the least)
        TableInput worst;
        worst.viewer = viewer;
        worst.concealedCount.fill(kMaxConcealedTiles);
        worst.bonusCount.fill(kMaxBonusTiles);
        Meld kong;
        kong.kind = MeldKind::Kong;
        kong.first = T("1p");
        for (auto& melds : worst.melds) {
            melds.assign(kMaxMelds, kong);
        }
        for (int i = 0; i < kMostDiscards; ++i) {
            worst.discardSeats.push_back(i % kSeatCount);
        }
        worst.wallRemaining = 2 * kWallRingCells;
        worst.indicatorRows = kIndicatorRows;
        return worst;
    }

    /// The table with every zone at its capacity in the desktop profile, so no tile of any desktop game lies where this does not.
    inline TableLayout MakeWorstCaseTableLayout(Seat viewer = 0) {
        return MakeTableLayout(WorstCaseTableInput(viewer));
    }

    /// Sets the regions of `layout` (`MakeTableRegions`) on `regions`, as the table publishes them to its canvases.
    inline void PublishRegionsOf(UIRegionSet& regions, const TableLayout& layout) {
        for (const TableRegion& region : MakeTableRegions(layout)) {
            regions.Set(PoolString::Intern(region.name), region.rect);
        }
    }

    /// The publisher `ValidateOnMatrix` takes for a canvas of the table: the regions of the worst-case layout of the view the case gets
    /// (`resolved.viewBounds`), so "inside its region" is checked on every size of the matrix.
    inline void PublishTableRegions(UIRegionSet& regions, const UICanvasResolved& resolved) {
        PublishRegionsOf(regions, MakeTableLayout(WorstCaseTableInput(0), resolved.viewBounds.w, resolved.viewBounds.h));
    }

    /// The tile at `part` of a meld as laid, worked out here and not taken from the component.
    inline Tile LaidTile(const Meld& meld, int part) {
        return meld.kind == MeldKind::Chow ? Tile(static_cast<uint8_t>(meld.first.Id() + part)) : meld.first;
    }

    /// A left button event at a point; `which` is the device, `SDL_TOUCH_MOUSEID` for a click SDL made from a touch (0 is a mouse).
    inline SDL_MouseButtonEvent MouseButton(float x, float y, bool down, SDL_MouseID which = 0) {
        SDL_MouseButtonEvent event{};
        event.which = which;
        event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        event.button = SDL_BUTTON_LEFT;
        event.down = down;
        event.x = x;
        event.y = y;
        return event;
    }

    /// An `ActionEvent` as a button of a canvas emits it.
    inline void EmitAction(const char* action, const char* value = "") {
        InputEvents::ActionEvent::Emit(PoolString::Intern(action), PoolString::Intern(value));
    }

    /// Counts the requests to quit the app made while it lives (a system Back that nobody takes makes one).
    struct QuitCounter : public SubscriptionHolder {
        int quits = 0;

        QuitCounter() {
            Subscribe<ApplicationEvents::QuitEvent, &QuitCounter::OnQuit>(this);
        }

        void OnQuit() {
            ++quits;
        }
    };

    /// The text of a `UIVars` variable.
    inline String Var(const char* name) {
        const StringView value = CoreManager::GetUIVars().Get(PoolString::Intern(name));
        return String(value.data(), value.size());
    }

    /// Where a flight starts: the screen rectangle of the old slot and its turn. It reads as the rectangle where only that is wanted.
    struct FlightOrigin {
        Rect rect;
        float rotation = 0.0f;

        operator const Rect&() const {
            return rect;
        }
    };

    /// The slot of `layout` with this role, seat, index and part; null when there is none.
    inline const TileSlot* FindSlot(const TableLayout& layout, SlotRole role, Seat seat, int index, int part = 0) {
        for (const TileSlot& slot : layout.slots) {
            if (slot.role == role && slot.seat == seat && slot.index == index && slot.part == part) {
                return &slot;
            }
        }
        return nullptr;
    }

    /// Where a flight from that slot of `layout` starts; a failure and an empty origin when there is none.
    inline FlightOrigin SlotOrigin(const TableLayout& layout, SlotRole role, Seat seat, int index, int part = 0) {
        const TileSlot* slot = FindSlot(layout, role, seat, index, part);
        EXPECT_NE(slot, nullptr) << "role " << static_cast<int>(role) << " seat " << seat << " index " << index << " part " << part;
        return slot != nullptr ? FlightOrigin{slot->rect, slot->rotation} : FlightOrigin{};
    }

    /// Where a tile is drawn: its unturned rectangle and its turn in degrees clockwise about the centre of that rectangle.
    struct TilePose {
        Rect upright;
        float rotation = 0.0f;
    };

    /// The pose of a tile that lies in `screenRect` turned by `rotation` (a slot as laid).
    inline TilePose PoseOf(const Rect& screenRect, float rotation) {
        return TilePose{UprightRect(screenRect, rotation), rotation};
    }

    /// Where a tile that flies from `from` into `to` is `eased` of the way, worked out here and not taken from the game: its centre and its
    /// unturned size run straight from one end to the other, and it turns the shorter way round.
    inline TilePose PoseBetween(const FlightOrigin& from, const TileSlot& to, float eased) {
        const TilePose end = PoseOf(to.rect, to.rotation);
        if (eased >= 1.0f) {
            return end;
        }
        const TilePose start = PoseOf(from.rect, from.rotation);
        const auto mix = [eased](float a, float b) { return a + (b - a) * eased; };
        const float width = mix(start.upright.w, end.upright.w);
        const float height = mix(start.upright.h, end.upright.h);
        const float x = mix(RectCentreX(from.rect), RectCentreX(to.rect));
        const float y = mix(RectCentreY(from.rect), RectCentreY(to.rect));
        return TilePose{Rect(x - width * 0.5f, y - height * 0.5f, width, height), start.rotation + std::remainder(end.rotation - start.rotation, 360.0f) * eased};
    }

    /// The box around `part`, a rectangle on the unturned tile of `tile`, turned with it; what the renderer records as the `rect` of its draw.
    inline Rect BoxOf(const Rect& part, const TilePose& tile) {
        const auto corners = MakeTransformedQuad(part, DrawTransform{tile.rotation, RectCentreX(tile.upright), RectCentreY(tile.upright)});
        float left = corners[0].x;
        float top = corners[0].y;
        float right = left;
        float bottom = top;
        for (const Vec2& corner : corners) {
            left = std::min(left, corner.x);
            top = std::min(top, corner.y);
            right = std::max(right, corner.x);
            bottom = std::max(bottom, corner.y);
        }
        return Rect(left, top, right - left, bottom - top);
    }

    /// The box around the whole tile of `tile`.
    inline Rect BoxOf(const TilePose& tile) {
        return BoxOf(tile.upright, tile);
    }

    /// A tile that flies to a slot: where it starts, the slot it lands in, and what it shows there (nullopt: a back).
    struct Arrival {
        FlightOrigin from;
        SlotRole role = SlotRole::HandTile;
        Seat seat = 0;
        int index = 0;
        int part = 0;
        Optional<Tile> face;
    };

    /// The slot of `layout` an arrival lands in; a failure and null when there is none.
    inline const TileSlot* LandingSlot(const TableLayout& layout, const Arrival& arrival) {
        const TileSlot* slot = FindSlot(layout, arrival.role, arrival.seat, arrival.index, arrival.part);
        if (slot == nullptr) {
            ADD_FAILURE() << "the layout has no slot role " << static_cast<int>(arrival.role) << " seat " << arrival.seat << " index " << arrival.index << " part " << arrival.part;
        }
        return slot;
    }

    /// The size the item prefabs are made at (`config/nodes/MahjongTile.xml`, `MahjongHandTile.xml`): the item board scales an item, its marks
    /// with it, to its slot.
    inline constexpr float kItemWidth = 48.0f;
    inline constexpr float kItemHeight = 64.0f;

    /// The view units a unit of the prefab of the item on `slot` takes along the screen's horizontal and vertical.
    inline Vec2 ItemScaleOf(const TileSlot& slot) {
        const Rect upright = UprightRect(slot.rect, slot.rotation);
        const Vec2 own{upright.w / kItemWidth, upright.h / kItemHeight};
        return slot.rotation != 0.0f ? Vec2{own.y, own.x} : own;
    }

    /// The bar of a claimed tile and the margin of a pending discard in the units of the item prefab (`MahjongTableBoardTest` holds the
    /// prefabs to them).
    inline constexpr float kItemClaimedEdgeWidth = 2.0f * kClaimedEdgeWidth;
    inline constexpr float kItemPendingMargin = 2.0f * kPendingMargin;

    /// The bar along `edge` of `rect` that marks a claimed tile, `width` across, worked out here and not taken from the component; empty for
    /// `Edge::None`.
    inline Rect BarOf(const Rect& rect, Edge edge, float width = kClaimedEdgeWidth) {
        switch (edge) {
            case Edge::Left:
                return Rect(rect.x, rect.y, width, rect.h);
            case Edge::Right:
                return Rect(rect.x + rect.w - width, rect.y, width, rect.h);
            case Edge::Top:
                return Rect(rect.x, rect.y, rect.w, width);
            case Edge::Bottom:
                return Rect(rect.x, rect.y + rect.h - width, rect.w, width);
            case Edge::None:
                break;
        }
        return Rect();
    }

    /// The bar of the claimed tile on `slot` as its item draws it.
    inline Rect ItemClaimBarOf(const TileSlot& slot) {
        const Vec2 scale = ItemScaleOf(slot);
        const bool sideways = slot.claimEdge == Edge::Left || slot.claimEdge == Edge::Right;
        return BarOf(slot.rect, slot.claimEdge, kItemClaimedEdgeWidth * (sideways ? scale.x : scale.y));
    }

    /// The fill behind the pending discard on `slot` as its item draws it.
    inline Rect ItemPendingFrameOf(const TileSlot& slot) {
        const Vec2 scale = ItemScaleOf(slot);
        const Vec2 margin{kItemPendingMargin * scale.x, kItemPendingMargin * scale.y};
        return Rect(slot.rect.x - margin.x, slot.rect.y - margin.y, slot.rect.w + 2.0f * margin.x, slot.rect.h + 2.0f * margin.y);
    }

    /// The hard shadow of the item on `slot`: it falls down and to the right on screen however the tile is turned.
    inline Rect ItemShadowOf(const TileSlot& slot) {
        const Vec2 scale = ItemScaleOf(slot);
        return Rect(slot.rect.x + kTileShadowOffset * scale.x, slot.rect.y + kTileShadowOffset * scale.y, slot.rect.w, slot.rect.h);
    }

    /// Whether the draw takes its pixels from `source` of its texture.
    inline bool SameSource(const DrawCall& call, const Rect& source) {
        return call.source.has_value() && SameRect(*call.source, source);
    }

    /// A turned draw as the renderer was asked for it: the index of its call in `calls`, the unturned rectangle and the transform as passed.
    struct TurnedDraw {
        size_t call = 0;
        Rect upright;
        DrawTransform transform;
    };

    /**
     * A `RecordingRenderer` that records a turned tile the way it records an upright one: a turned or mirrored quad (`DrawTransformedTexture` /
     * `DrawTransformedRect` with a transform that is not the identity) arrives as `DrawKind::Texture` / `DrawKind::Rect` (source, tint, texture,
     * color as for an upright quad) whose `rect` is the bounding box of the turned quad, that is the screen rectangle of the slot; the unturned
     * rectangle and the transform, in the units of the call, go to `turned`, under the index of the call. An upright quad goes to the base class.
     * The engine's helper stays as it is (it records a turned draw as geometry, which says nothing about a slot). The quads reach `DrawQuadNow`
     * only while batching is off, the default of `RecordingRenderer`.
     */
    class TurnRecordingRenderer : public RecordingRenderer {
    public:
        void ClearCalls() {
            RecordingRenderer::ClearCalls();
            turned.clear();
        }

        /// The turned draw of the call `index`, null when that call was not turned.
        const TurnedDraw* TurnOf(size_t index) const {
            for (const TurnedDraw& draw : turned) {
                if (draw.call == index) {
                    return &draw;
                }
            }
            return nullptr;
        }

        Vector<TurnedDraw> turned;

    protected:
        void DrawQuadNow(const RenderQuad& quad) override {
            if (!quad.IsTransformed()) {
                RecordingRenderer::DrawQuadNow(quad);
                return;
            }
            const DrawTransform transform{quad.rotation, quad.unitPivot.x, quad.unitPivot.y, quad.flipX, quad.flipY};
            DrawCall call;
            call.kind = quad.texture ? DrawKind::Texture : DrawKind::Rect;
            call.rect = BoundingBox(quad.unitRect, transform);
            call.color = quad.color;
            call.texture = quad.texture;
            if (quad.source) {
                call.source = *quad.source;
            }
            call.clip = GetClipRect();
            call.blend = GetBlendMode();
            Record(std::move(call), quad.unitRect, transform);
        }

    private:
        void Record(DrawCall&& call, const Rect& upright, const DrawTransform& transform) {
            turned.push_back(TurnedDraw{calls.size(), upright, transform});
            calls.push_back(std::move(call));
        }

        /// The box around the quad `upright` turned by `transform`, in output pixels. A quarter or three-quarter turn is worked out with exact
        /// sine and cosine so that the box is the screen rectangle to the last bit, not to a few ulps.
        Rect BoundingBox(const Rect& upright, const DrawTransform& transform) const {
            const float turn = std::fmod(std::fmod(transform.rotation, 360.0f) + 360.0f, 360.0f);
            float cosine = 0.0f;
            float sine = 0.0f;
            const bool exact = turn == 0.0f || turn == 90.0f || turn == 180.0f || turn == 270.0f;
            if (exact) {
                cosine = turn == 0.0f ? 1.0f : (turn == 180.0f ? -1.0f : 0.0f);
                sine = turn == 90.0f ? 1.0f : (turn == 270.0f ? -1.0f : 0.0f);
            }
            auto corners = MakeTransformedQuad(upright, transform);
            if (exact) {
                const float xs[2] = {upright.x, upright.x + upright.w};
                const float ys[2] = {upright.y, upright.y + upright.h};
                size_t at = 0;
                for (const float y : ys) {
                    for (const float x : xs) {
                        const float dx = x - transform.pivotX;
                        const float dy = y - transform.pivotY;
                        corners[at++] = Vec2{transform.pivotX + dx * cosine - dy * sine, transform.pivotY + dx * sine + dy * cosine};
                    }
                }
            }
            float left = corners[0].x;
            float top = corners[0].y;
            float right = corners[0].x;
            float bottom = corners[0].y;
            for (const Vec2& corner : corners) {
                left = std::min(left, corner.x);
                top = std::min(top, corner.y);
                right = std::max(right, corner.x);
                bottom = std::max(bottom, corner.y);
            }
            return GetViewTransform().ToOutput(left, top, right - left, bottom - top);
        }
    };

    // ----- the panels of the table: geometry, found by the colours of its vertices -----

    /// What a rect of a panel may differ from the zone it is drawn in: the opaque core of a `UIBoxMesh` shape is the rect inset by half a pixel of feather, a pixel of it at scale 1.
    inline constexpr float kPanelBoxEpsilon = 1.0f;

    inline bool SameBox(const Rect& a, const Rect& b, float epsilon = kPanelBoxEpsilon) {
        return std::abs(a.x - b.x) <= epsilon && std::abs(a.y - b.y) <= epsilon && std::abs(a.w - b.w) <= 2.0f * epsilon && std::abs(a.h - b.h) <= 2.0f * epsilon;
    }

    /// The box around the vertices of the geometry call `call` that carry exactly `color` (a fill is `color` all over its opaque core, a gradient only along its top row, a border or a highlight is
    /// flat; the feather ring has alpha 0): none when the call is no geometry or none of its vertices does.
    inline Optional<Rect> BoxOfColor(const DrawCall& call, const Color& color) {
        if (call.kind != DrawKind::Geometry) {
            return std::nullopt;
        }
        bool found = false;
        float left = 0.0f;
        float top = 0.0f;
        float right = 0.0f;
        float bottom = 0.0f;
        for (const GeometryVertex& vertex : call.vertices) {
            if (!SameColor(vertex.color, color)) {
                continue;
            }
            left = found ? std::min(left, vertex.x) : vertex.x;
            top = found ? std::min(top, vertex.y) : vertex.y;
            right = found ? std::max(right, vertex.x) : vertex.x;
            bottom = found ? std::max(bottom, vertex.y) : vertex.y;
            found = true;
        }
        return found ? Optional<Rect>(Rect(left, top, right - left, bottom - top)) : std::nullopt;
    }

    /// One draw of a mark in a colour: the index of its call and its rectangle (a plain rect's own, or the box of the vertices of that colour in a geometry call).
    struct MarkDraw {
        size_t call = 0;
        Rect rect;
    };

    /// Every draw of `color` in `calls`, in the order drawn: the rects of that colour, the draws of the atlas's white square tinted with it (a tile's shadow) and the geometry calls with a
    /// vertex of that colour. A panel of the table is one geometry call (its base, its tint and its frame), so the plate's marks are found among them by their colours.
    inline Vector<MarkDraw> MarksOf(const Vector<DrawCall>& calls, const Color& color) {
        Vector<MarkDraw> found;
        for (size_t i = 0; i < calls.size(); ++i) {
            const bool flat = calls[i].kind == DrawKind::Rect || (calls[i].kind == DrawKind::Texture && SameSource(calls[i], WhiteRect()));
            if (flat && SameColor(calls[i].color, color)) {
                found.push_back(MarkDraw{i, calls[i].rect});
            } else if (const Optional<Rect> box = BoxOfColor(calls[i], color)) {
                found.push_back(MarkDraw{i, *box});
            }
        }
        return found;
    }

    /// The index of the geometry call that is the base of a panel over `zone`: it carries the fill `seatPlate` and its border `seatPlateFrame` of the palette runs round the zone (the border is the
    /// one thing whose vertices reach every corner). The HUD's canvases mesh the same fill colour, so a panel is found by its place; -1 when none.
    inline int PanelCallAt(const Vector<DrawCall>& calls, const Rect& zone, const TablePalette& palette) {
        for (size_t i = 0; i < calls.size(); ++i) {
            const Optional<Rect> frame = BoxOfColor(calls[i], palette.seatPlateFrame);
            if (frame && SameBox(*frame, zone) && BoxOfColor(calls[i], palette.seatPlate)) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    /// How many geometry calls are a panel base over `zone` (`PanelCallAt` finds the first): a panel is drawn once.
    inline int PanelCountAt(const Vector<DrawCall>& calls, const Rect& zone, const TablePalette& palette) {
        int found = 0;
        for (const DrawCall& call : calls) {
            const Optional<Rect> frame = BoxOfColor(call, palette.seatPlateFrame);
            found += (frame && SameBox(*frame, zone) && BoxOfColor(call, palette.seatPlate)) ? 1 : 0;
        }
        return found;
    }

    /// What a draw of the item board may differ from its slot by: the board places an item by a transform, in floats
    inline constexpr float kSlotTolerance = 0.01f;

    class MahjongTableTestBase : public ::testing::Test {
    protected:
        static void SetUpTestSuite() {
            EngineEnvironment::EnsureCoreServices();
        }

        void SetUp() override {
            CoreManager::GetFontAtlasLibrary().Clear();
            CoreManager::GetUIVars().Clear();
            EXPECT_TRUE(LoadShippedStrings(CoreManager::GetUIStrings()).empty());
            ASSERT_TRUE(CoreManager::GetUIStrings().SetLanguage("en"_intern));  // the expectations of the tests are English
            // The scene's colours are tokens (`@role`): an element holds the theme's colour only once it was drawn (or `ResolveTheme` ran)
            const Vector<String> themeProblems = LoadShippedThemes(CoreManager::GetUIThemes());
            EXPECT_TRUE(themeProblems.empty()) << (themeProblems.empty() ? "" : themeProblems.front().c_str());
            _renderer = New<TurnRecordingRenderer>();
            _renderer->width = kViewWidth;
            _renderer->height = kViewHeight;
            CoreManager::GetRendererManager().SetRenderer(_renderer);

            XmlDeserializer deserializer;
            ASSERT_TRUE(LoadShippedScene(deserializer)) << ShippedSceneConfig().CStr();
            _manager = New<SceneManager>();
            _manager->Deserialize(deserializer);
            ASSERT_FALSE(deserializer.HasErrors());
            _manager->Initialize();
            EngineEnvironment::UseSceneManager(_manager);  // AppManager switches to the scene of the game through CoreManager
            AppManager::GetInstance().Initialize();

            _game = MahjongGame::GetActive();
            ASSERT_NE(_game, nullptr);
            _table = MahjongTableComponent::GetActive();
            ASSERT_NE(_table, nullptr);
            _table->UseLayoutSpec(ShippedTableLayoutSpec());  // `config/` is not mounted, so the table gets no spec of its own
            _pace = MahjongPaceComponent::GetActive();
            ASSERT_NE(_pace, nullptr);
            // Nor are the scene's bindings, which are handed from the source tree: the close buttons, `MoveLine` and `MatchOver` work as in the game
            if (HandsBindings()) {
                BindingsComponent* bindings = Bindings();
                ASSERT_NE(bindings, nullptr);
                const IntrusivePtr<const LinkedBindings> linked = LoadShippedBindings();
                ASSERT_TRUE(linked);
                bindings->Use(linked);
            }
            const Vector<uint8_t> pixels(kTextureSide * kTextureSide * 4, 255);
            IntrusivePtr<ITexture> atlas = _renderer->CreateTexture(pixels.data(), kTextureSide, kTextureSide);
            _atlasTexture = atlas.Get();
            _standInAtlas = atlas;
            ASSERT_NO_FATAL_FAILURE(SetUpBoardTiles());
            IntrusivePtr<ITexture> emblems = _renderer->CreateTexture(pixels.data(), kTextureSide, kTextureSide);
            _emblemTexture = emblems.Get();
            MahjongTableGroundComponent* ground = Ground();
            ASSERT_NE(ground, nullptr) << "no ground component below the node Table";
            ground->SetEmblemTexture(std::move(emblems));
            // Tiles are at their slots in every test but those of the flights (`MahjongTableFlightTest`), which switch them on
            _table->SetTileFlightSeconds(0.0f);
            // The score table is up with the end of a hand but in `MahjongWinHoldTest`, which switches the hold of a won one on
            _pace->SetWinHoldSeconds(0.0f);
            ASSERT_NO_FATAL_FAILURE(BeforeFirstUpdate());
            UpdateScene();  // a machine of the bindings starts only at an update; a case then looks after a draw alone
        }

        /// What a fixture has to give the game before the scene first updates (that update makes the online client, which takes its settings then).
        virtual void BeforeFirstUpdate() {}

        /// False for a fixture of a game that runs without its bindings.
        virtual bool HandsBindings() const {
            return true;
        }

        /// One update of the scene with no game time passing.
        void UpdateScene() {
            CoreManager::GetTime().Advance(0.0);
            _manager->UpdateAll();
        }

        void TearDown() override {
            CoreManager::GetUIEnvironment().SetPixelDensityOverride(std::nullopt);  // a test that stood in a phone window (`SetWindow`)
            AppManager::GetInstance().Shutdown();
            EngineEnvironment::UseSceneManager({});
            _manager.Reset();
            _boardSprites.clear();  // takes them out of the library and the cache, which the next test shares
            _standInAtlas.Reset();
            CoreManager::GetRendererManager().SetRenderer({});
            CoreManager::GetUIVars().Clear();
            CoreManager::GetUIStrings().Clear();
            CoreManager::GetUIThemes().Clear();  // the table is global: the next test starts with none
            CoreManager::GetFontAtlasLibrary().Clear();
        }

        /// The colours the table paints in now: those of the themes `SetUp` loaded (the shipped `classic`).
        TablePalette Palette() const {
            return MakeTablePalette(CoreManager::GetUIThemes());
        }

        void Start(const SeatSetup& seats, uint32_t seed = kSeed, bool flowers = false) {
            MahjongSettings settings = _game->GetSettings();
            settings.flowers = flowers;
            _game->SetSettings(settings);
            _game->SetSeats(seats);
            ASSERT_TRUE(_game->StartMatch(seed).has_value());
        }

        /// A match with `seats`, `model` laid in place of the hand in progress, and a frame drawn.
        void StartWith(const SeatSetup& seats, const HandModel& model) {
            ASSERT_NO_FATAL_FAILURE(Start(seats));
            Lay(model);
            Draw();
        }

        /// One frame as the app runs it: the item board is given a table only in an update, so an update with no game time and then the draw
        /// (`DrawOnly`).
        void Draw() {
            const float width = _table->GetLayout().viewWidth;
            const float height = _table->GetLayout().viewHeight;
            const TableProfile profile = _table->GetLayout().profile;
            UpdateScene();
            DrawOnly();
            // The update takes the view's size and profile from the last draw, so the app needs one more frame after a draw that changed them
            const TableLayout& drawn = _table->GetLayout();
            if (drawn.viewWidth != width || drawn.viewHeight != height || !(drawn.profile == profile)) {
                UpdateScene();
                DrawOnly();
            }
        }

        /// The draw of a frame, then its end as `Application::RunFrame` does it after the present (`FrameArena::Advance`), so the frame arena's
        /// memory of the box meshes is given back and a steady frame does not take a new chunk of it every few frames. For a case about the draw
        /// itself; the tiles are those of the last update.
        void DrawOnly() {
            _renderer->ClearCalls();
            GiveBoardTilesTheAtlas();
            _manager->DrawAll();
            FrameArena::Advance();
        }

        /// Lets the show and hide of the canvases run out (`kMotion*` of `UiPalette.h`: at most 0.18 s): the game clock moves in exact steps of 0.125, a frame is drawn after each, as
        /// `engine/.claude/rules/ui-transitions.md` says. The clock stands still while the tests only draw, so a canvas that was just shown or hidden is at the start of its motion (nothing
        /// of it takes a click) until this is called; a canvas of no motion is not affected. The calls of the last frame stay in the recorder.
        void SettleTransitions() {
            constexpr double kSettleStep = 0.125;  // exact in binary, so the progress adds up without a remainder
            constexpr int kSettleSteps = 8;        // one second, longer than any motion of the scene
            for (int step = 0; step < kSettleSteps; ++step) {
                CoreManager::GetTime().Advance(kSettleStep);
                Draw();
            }
        }

        /// Switches the flights of arriving tiles on, with their real duration (`kTileFlightSeconds`): `SetUp` switches them off.
        void UseFlights() {
            _table->SetTileFlightSeconds(kTileFlightSeconds);
        }

        /// The node `name` below the node `Table`; null when the scene has none.
        SceneNode* TableChild(const char* name) const {
            Scene* scene = TableScene();
            if (scene == nullptr) {
                return nullptr;
            }
            for (const auto& node : scene->GetRootNode().GetChildren()) {
                if (node->GetName() != "Table"_intern) {
                    continue;
                }
                for (const auto& child : node->GetChildren()) {
                    if (child->GetName() == PoolString::Intern(name)) {
                        return child.Get();
                    }
                }
            }
            return nullptr;
        }

        /// The item board of the table's tiles; null when the scene has none.
        ItemBoardComponent* TileBoard() const {
            SceneNode* node = TableChild("TileBoard");
            return node != nullptr ? node->GetComponent<ItemBoardComponent>().Get() : nullptr;
        }

        /// The component of what lies under the tiles (node `TableGround`); null when the scene has none.
        MahjongTableGroundComponent* Ground() const {
            SceneNode* node = TableChild("TableGround");
            return node != nullptr ? node->GetComponent<MahjongTableGroundComponent>().Get() : nullptr;
        }

        /// Gives the table's item board its item prefabs from the source tree, and the tile sprites of the game's library textures of their own
        /// (`GiveBoardTilesTheAtlas`). `SetUp` does it; an update publishes the tiles.
        void SetUpBoardTiles() {
            ItemBoardComponent* board = TileBoard();
            ASSERT_NE(board, nullptr) << "no item board below the node Table";
            board->UseNodeLoader(MakeDirectoryNodeLoader(ShippedConfigDirectory()));
            if (_boardSprites.empty()) {
                for (const LibrarySprite& sprite : ReadLibrarySprites("Tile_")) {
                    _boardSprites.push_back(MakeUnique<EvictProbeSprite>(StringView(sprite.name), sprite.rect));
                }
            }
        }

        /// Puts the stand-in atlas on the sprites of the board's items, which is how a draw of a tile of the table is told (`IsTileDraw`). Not
        /// through the library, whose tile sprites canvases show too: their pictures are no tiles of the table.
        void GiveBoardTilesTheAtlas() {
            ItemBoardComponent* board = TileBoard();
            if (board == nullptr || !_standInAtlas) {
                return;
            }
            board->VisitShownItems([&](const BoardItemShown& item) { SetTextureBelow(*board->FindItemNode(item.key), _standInAtlas); });
        }

        static void SetTextureBelow(SceneNode& node, const IntrusivePtr<ITexture>& texture) {
            if (const auto sprite = node.GetComponent<SpriteRendererComponent>()) {
                sprite->SetTexture(texture);
            }
            for (const auto& child : node.GetChildren()) {
                SetTextureBelow(*child, texture);
            }
        }

        /// Time passes on the clock of the table (`Elapse`).
        static void AdvanceTime(float seconds) {
            Elapse(seconds);
        }

        /// The draw calls of the seat emblems and their rings, in draw order.
        Vector<DrawCall> EmblemCalls() const {
            Vector<DrawCall> calls;
            for (const DrawCall& call : _renderer->calls) {
                if (call.kind == DrawKind::Texture && call.texture == _emblemTexture) {
                    calls.push_back(call);
                }
            }
            return calls;
        }

        /// Whether the call draws a tile: from the stand-in atlas of the board's sprites.
        bool IsTileDraw(const DrawCall& call) const {
            return call.kind == DrawKind::Texture && call.texture == _atlasTexture;
        }

        /// A draw of a tile and, when it was turned, the turn as the renderer was asked for it
        struct TileDraw {
            DrawCall call;
            Optional<TurnedDraw> turn;
        };

        /// The draws of tiles in the order of the layout's slots. The item board draws zone by zone and places by transforms, so a draw within
        /// `kSlotTolerance` of a slot (of the viewer's hand also raised) takes the slot's place in the order and its numbers; the other draws
        /// (tiles in the air) follow as recorded.
        Vector<TileDraw> TileDraws() const {
            Vector<TileDraw> drawn;
            for (size_t i = 0; i < _renderer->calls.size(); ++i) {
                if (!IsTileDraw(_renderer->calls[i])) {
                    continue;
                }
                TileDraw draw{_renderer->calls[i], std::nullopt};
                if (const TurnedDraw* turn = _renderer->TurnOf(i)) {
                    draw.turn = *turn;
                }
                drawn.push_back(eastl::move(draw));
            }
            const TableLayout& layout = _table->GetLayout();
            const ViewTransform view = ViewTransform::Fit(layout.viewWidth, layout.viewHeight, _renderer->width, _renderer->height);
            Vector<TileDraw> ordered;
            Vector<bool> taken(drawn.size(), false);
            const auto take = [&](const Rect& rect, float rotation) {
                const Rect out = view.ToOutput(rect.x, rect.y, rect.w, rect.h);
                for (size_t i = 0; i < drawn.size(); ++i) {
                    if (taken[i] || !SameRect(drawn[i].call.rect, out, kSlotTolerance)) {
                        continue;
                    }
                    taken[i] = true;
                    ordered.push_back(drawn[i]);
                    ordered.back().call.rect = out;
                    GiveTurnOfSlot(ordered.back().turn, rect, rotation);
                    return true;
                }
                return false;
            };
            for (const TileSlot& slot : layout.slots) {
                if (!take(slot.rect, slot.rotation) && slot.role == SlotRole::HandTile && slot.seat == layout.viewer) {
                    take(RaisedRect(slot.rect), slot.rotation);
                }
            }
            for (size_t i = 0; i < drawn.size(); ++i) {
                if (!taken[i]) {
                    ordered.push_back(drawn[i]);
                }
            }
            return ordered;
        }

        /// Writes a turn that is that of a tile on `rect` turned by `rotation`, within `kSlotTolerance`, the way the table asks for it: about the
        /// centre of the rect. The board turns about another pivot, which makes the same quad. Any other turn stays as it is.
        static void GiveTurnOfSlot(Optional<TurnedDraw>& turn, const Rect& rect, float rotation) {
            if (!turn || turn->transform.flipX || turn->transform.flipY || std::abs(std::remainder(turn->transform.rotation - rotation, 360.0f)) > kSlotTolerance) {
                return;
            }
            if (rotation == 0.0f) {
                turn.reset();
                return;
            }
            const Rect upright = UprightRect(rect, rotation);
            if (std::abs(turn->upright.w - upright.w) > kSlotTolerance || std::abs(turn->upright.h - upright.h) > kSlotTolerance) {
                return;
            }
            turn->upright = upright;
            turn->transform = DrawTransform{rotation, RectCentreX(rect), RectCentreY(rect)};
        }

        /// The draw calls of tiles, in the order of the layout's slots (`TileDraws`).
        Vector<DrawCall> TileCalls() const {
            Vector<DrawCall> calls;
            for (TileDraw& draw : TileDraws()) {
                calls.push_back(eastl::move(draw.call));
            }
            return calls;
        }

        /// The index in the recorded calls of each draw of `color` in the last frame, in the order drawn (`MarksOf`).
        Vector<size_t> CallsOf(const Color& color) const {
            Vector<size_t> found;
            for (const MarkDraw& draw : MarksOf(_renderer->calls, color)) {
                found.push_back(draw.call);
            }
            return found;
        }

        /// The rectangles of those draws, in output pixels.
        Vector<Rect> RectsOf(const Color& color) const {
            Vector<Rect> found;
            for (const MarkDraw& draw : MarksOf(_renderer->calls, color)) {
                found.push_back(draw.rect);
            }
            return found;
        }

        /// The index in the recorded calls of the tile drawn on `rect` (the design window: a view point is a pixel), within
        /// `kSlotTolerance`; the number of calls when none was.
        size_t TileCallAt(const Rect& rect) const {
            for (size_t i = 0; i < _renderer->calls.size(); ++i) {
                if (IsTileDraw(_renderer->calls[i]) && SameRect(_renderer->calls[i].rect, rect, kSlotTolerance)) {
                    return i;
                }
            }
            return _renderer->calls.size();
        }

        /// The index of the draw of `color` on `rect`, within `kSlotTolerance`; the number of calls when there is none.
        size_t MarkCallAt(const Color& color, const Rect& rect) const {
            for (const MarkDraw& draw : MarksOf(_renderer->calls, color)) {
                if (SameRect(draw.rect, rect, kSlotTolerance)) {
                    return draw.call;
                }
            }
            return _renderer->calls.size();
        }

        /// The index of the first draw of a tile or of its shadow, which the item board draws as a flat quad; the number of calls when no
        /// tile was drawn.
        size_t FirstTileCall() const {
            for (size_t i = 0; i < _renderer->calls.size(); ++i) {
                const DrawCall& call = _renderer->calls[i];
                const bool shadow = call.kind == DrawKind::Rect && (SameColor(call.color, kTileShadow) || SameColor(call.color, kTileShadowSoft));
                if (shadow || (call.kind == DrawKind::Texture && call.texture == _atlasTexture)) {
                    return i;
                }
            }
            return _renderer->calls.size();
        }

        const HandModel& Hand() const {
            return _game->GetMatch().Hand();
        }

        /// Puts a hand built on a fixed wall in place of the one in progress (the session reads the hand, so it follows).
        void Lay(const HandModel& model) {
            _game->GetMatch().Hand() = model;
            _game->GetSession().MarkChanged();  // as a move would: what the components keep by the version is made again
        }

        /// Draws the frame after a change made on the model itself (`Hand().Discard(...)`), which bypasses the session: without a new
        /// version the components keep what they made. `Lay` needs none of it, a `Draw` follows it.
        void MarkChangedAndDraw() {
            _game->GetSession().MarkChanged();
            Draw();
        }

        /// What takes a press on the viewer's hand: the gestures of the item board; null when the scene has none.
        const IUIInputHandler* BoardGestures() const {
            const ItemBoardComponent* board = TileBoard();
            const SceneNode* node = board != nullptr ? board->TryGetNode() : nullptr;
            return node != nullptr ? static_cast<const IUIInputHandler*>(node->GetComponent<ItemGesturesComponent>().Get()) : nullptr;
        }

        /// Whether `handler` is a pointer target of the table's own: the table, the hints, the board's gestures or the watcher above them.
        bool IsOwnPointerTarget(const IUIInputHandler* handler) const {
            if (handler == nullptr) {
                return false;
            }
            if (handler == static_cast<const IUIInputHandler*>(_table) || handler == static_cast<const IUIInputHandler*>(MahjongHintsComponent::GetActive())) {
                return true;
            }
            if (handler == BoardGestures()) {
                return true;
            }
            const ItemBoardComponent* board = TileBoard();
            const SceneNode* node = board != nullptr ? board->TryGetNode() : nullptr;
            if (node == nullptr) {
                return false;
            }
            for (const auto& child : node->GetChildren()) {
                if (handler == static_cast<const IUIInputHandler*>(child->GetComponent<MahjongPointerWatchComponent>().Get())) {
                    return true;
                }
            }
            return false;
        }

        /// A left click (press and release) at a point of the view through the engine's input path: a canvas above the table that takes it
        /// consumes it, otherwise it reaches the table. True when a handler other than the table's own targets took the press.
        bool Click(float x, float y, SDL_MouseID which = 0) {
            UIInput& input = CoreManager::GetUIInput();
            const bool dispatched = input.DispatchMouseButtonDown(MouseButton(x, y, true, which));
            const bool taken = dispatched && !IsOwnPointerTarget(input.LastPressTaker());
            input.DispatchMouseButtonUp(MouseButton(x, y, false, which));
            return taken;
        }

        /// A tap: the click a touch screen makes (`SDL_TOUCH_MOUSEID`).
        bool Tap(float x, float y) {
            return Click(x, y, SDL_TOUCH_MOUSEID);
        }

        /// The mouse pointer moves to a point of the view through the engine's input path (`which`: the device, `SDL_TOUCH_MOUSEID` for a touch): a canvas
        /// above the table that takes the motion keeps it from the table, which is then told the pointer left. True when a handler other than the table took it
        /// (the dispatcher names no taker of a motion, so the table's count of the motions it was given says whether it was the one).
        bool HoverAt(float x, float y, SDL_MouseID which = 0) {
            SDL_MouseMotionEvent motion{};
            motion.type = SDL_EVENT_MOUSE_MOTION;
            motion.which = which;
            motion.x = x;
            motion.y = y;
            const uint64_t before = _table->PointerMotions();
            const bool dispatched = CoreManager::GetUIInput().DispatchMouseMotion(motion);
            return dispatched && _table->PointerMotions() == before;
        }

        /// The slot of the last layout with this role, seat, index and part (`FindSlot`).
        const TileSlot* SlotOf(SlotRole role, Seat seat, int index, int part = 0) const {
            return FindSlot(_table->GetLayout(), role, seat, index, part);
        }

        /// The slot of the `index`-th concealed tile of the bottom seat in the last layout.
        const TileSlot* HandSlot(int index) const {
            return SlotOf(SlotRole::HandTile, _table->GetLayout().viewer, index);
        }

        /// What the draw of an arrival `fraction` of the way covers in the last layout, eased: the box of the tile as turned on the way (the
        /// screen rectangle of the slot at either end; between a turned and an unturned slot a tile in the air is turned by a part of the way).
        /// A failure and an empty rect when the layout has no slot for it.
        Rect BoxWhere(const Arrival& arrival, float fraction) const {
            const TileSlot* slot = LandingSlot(_table->GetLayout(), arrival);
            if (slot == nullptr) {
                return Rect();
            }
            if (fraction >= 1.0f) {
                return slot->rect;
            }
            return BoxOf(PoseBetween(arrival.from, *slot, Ease(kTileFlightEase, fraction)));
        }

        /// Clicks the middle of the `index`-th concealed tile of the bottom seat as the last draw put it.
        bool ClickHandTile(int index) {
            const TileSlot* slot = HandSlot(index);
            EXPECT_NE(slot, nullptr) << "hand tile " << index;
            return slot != nullptr && Click(slot->rect.x + slot->rect.w * 0.5f, slot->rect.y + slot->rect.h * 0.5f);
        }

        /// Taps the middle of the `index`-th concealed tile of the bottom seat as the last draw put it.
        bool TapHandTile(int index) {
            const TileSlot* slot = HandSlot(index);
            EXPECT_NE(slot, nullptr) << "hand tile " << index;
            return slot != nullptr && Tap(slot->rect.x + slot->rect.w * 0.5f, slot->rect.y + slot->rect.h * 0.5f);
        }

        /// The index of the first concealed tile of `seat` that is `tile`, -1 when it holds none.
        int IndexOf(Seat seat, Tile tile) const {
            const PlayerHand& held = Hand().GetHand(seat);
            for (size_t i = 0; i < held.concealed.size(); ++i) {
                if (held.concealed[i] == tile) {
                    return static_cast<int>(i);
                }
            }
            return -1;
        }

        /// The scene of the table; null, and a failure of the test, when there is none.
        Scene* TableScene() const {
            Scene* scene = _manager->GetSceneByName("MahjongScene"_intern);
            if (scene == nullptr) {
                ADD_FAILURE() << "no scene MahjongScene";
            }
            return scene;
        }

        /// The component that runs the scene's bindings, on the node `BindingsHost`; null when there is none.
        BindingsComponent* Bindings() const {
            Scene* scene = TableScene();
            if (scene == nullptr) {
                return nullptr;
            }
            for (const auto& child : scene->GetRootNode().GetChildren()) {
                if (child->GetName() == "BindingsHost"_intern) {
                    return child->GetComponent<BindingsComponent>().Get();
                }
            }
            return nullptr;
        }

        /// Where the machine `id` of the running bindings is; a failure of the test when nothing runs it.
        BindingMachineStatus MachineOf(const char* id) const {
            const BindingsComponent* bindings = Bindings();
            const BindingRunner* runner = bindings != nullptr ? bindings->GetRunner() : nullptr;
            if (runner != nullptr) {
                const auto& machines = runner->Bindings().machines;
                for (size_t i = 0; i < machines.size(); ++i) {
                    if (machines[i].id == PoolString::Intern(id)) {
                        return runner->MachineStatus(i);
                    }
                }
            }
            ADD_FAILURE() << "no running machine " << id;
            return {};
        }

        /// The canvas on the node `node` of the scene; null when there is none.
        IntrusivePtr<UICanvasComponent> Canvas(const char* node) const {
            Scene* scene = TableScene();
            if (scene == nullptr) {
                return {};
            }
            for (const auto& child : scene->GetRootNode().GetChildren()) {
                if (child->GetName() == PoolString::Intern(node)) {
                    return child->GetComponent<UICanvasComponent>();
                }
            }
            return {};
        }

        /// Lays the canvases of these nodes out as `window` shows them (`LayOutInWindow` in the view of the window's shape, without the insets:
        /// the table is a fixed design that the safe area does not move), so their elements are where the layout of the window's table
        /// (`TableLayoutFor`) can be compared with them. The next `Draw` lays them out for the fixture's output again. `Window` is `MatrixWindow`.
        template <class Window>
        void LayOutOnTheTable(const Vector<const char*>& nodes, const Window& window) {
            for (const char* node : nodes) {
                const auto canvas = Canvas(node);
                ASSERT_TRUE(canvas) << node;
                LayOutInWindow(*canvas, WithoutInsets(window));
            }
        }

        /// The UI element `element` of the canvas on the node `node`, laid out by the last draw; null when there is none.
        UIElement* Element(const char* node, const char* element) const {
            const auto canvas = Canvas(node);
            return canvas ? canvas->GetRoot().FindByName(PoolString::Intern(element)) : nullptr;
        }

        /// Like `Element`, with its theme colours resolved: the colours of the scene are tokens, which an element holds in its channels only once it was drawn, and one that is hidden
        /// (a button of `Actions` not on offer, a row of a screen not shown) was never drawn.
        UIElement* ResolvedElement(const char* node, const char* element) const {
            UIElement* found = Element(node, element);
            if (found) {
                found->ResolveTheme(CoreManager::GetUIThemes());
            }
            return found;
        }

        /// Whether the canvas on `node` is on screen: a canvas that is shown takes the input (a hidden one keeps the rects of its last layout).
        bool CanvasShown(const char* node) const {
            const auto canvas = Canvas(node);
            return canvas && canvas->TakesInput();
        }

        bool SetupShown() const {
            return CanvasShown("Setup");
        }

        /// Whether the home screen, the root page of the menus, is shown.
        bool HomeShown() const {
            return CanvasShown("Home");
        }

        /// The form `Setup` reached the way a player does: `Set up match` on Home, which must be up and drawn.
        void OpenFormFromHome() {
            ASSERT_TRUE(HomeShown());
            ASSERT_TRUE(ClickElement("Home", "HomeSetup"));
            Draw();
            ASSERT_TRUE(SetupShown());
        }

        bool OptionsShown() const {
            return CanvasShown("Options");
        }

        /// Whether the cover of a hot seat is shown.
        bool CoverShown() const {
            return CanvasShown("Handoff");
        }

        /// Whether the element is drawn selected (the chosen segment, a switch that is on).
        bool Selected(const char* node, const char* element) const {
            const UIElement* found = Element(node, element);
            return found != nullptr && found->selected;
        }

        /// Whether the element is on screen: it has a rect after the last draw (a hidden element or canvas has none).
        bool OnScreen(const char* node, const char* element) const {
            const UIElement* found = Element(node, element);
            return found != nullptr && found->rect.w > 0.0f && found->rect.h > 0.0f;
        }

        /// Clicks the middle of a button of the canvas as the last draw put it, as a person does: once the screens that were just shown have finished
        /// their motion (`SettleTransitions`; a click in the middle of a show is eaten, and a test of that clicks with `Click`).
        bool ClickElement(const char* node, const char* element) {
            SettleTransitions();
            const UIElement* found = Element(node, element);
            EXPECT_NE(found, nullptr) << element;
            return found != nullptr && Click(found->rect.x + found->rect.w * 0.5f, found->rect.y + found->rect.h * 0.5f);
        }

        /// The size matrix on a canvas of the scene, as Match3's HUD test does it. `minTouchSize`: the least size of a control as seen.
        /// `publishRegions` computes the named regions of each case from its view: by default the table's own (`PublishTableRegions`), so
        /// "inside its region" and "region published" are checked on every size for a canvas that names one.
        void ExpectPassesTheMatrix(const char* node, float minTouchSize, const UIMatrixRegions& publishRegions = PublishTableRegions) {
            auto canvas = Canvas(node);
            ASSERT_TRUE(canvas) << node;
            canvas->UpdateLayout(kViewWidth, kViewHeight);  // the reflected fields of the component reach the layout on its first update
            UILayoutContext base;
            base.sceneViewWidth = kViewWidth;
            base.sceneViewHeight = kViewHeight;
            UILayoutValidatorOptions options;
            options.minTouchSize = minTouchSize;

            // A `SceneView` canvas is laid out against the view each case of the matrix gets from the scene's view variants
            const auto& variants = SceneViewVariants();
            const UIMatrixViews views{kViewWidth, kViewHeight, Span<const SceneViewVariant>(variants.data(), variants.size())};
            const auto failures = ValidateOnMatrix(canvas->GetLayout(), options, base, views, publishRegions);

            EXPECT_TRUE(failures.empty()) << node << ": " << DescribeMatrixFailures(failures).c_str();
        }

        /// The validator does not see text that a label cuts with an ellipsis (it can shrink): asks every control of the canvas on the
        /// text it shows, with `air` units kept free each side of an interactive one, once the canvas is laid out for this output size.
        void ExpectWordsFit(const char* node, float outputWidth, float outputHeight, float air) {
            auto canvas = Canvas(node);
            ASSERT_TRUE(canvas) << node;
            canvas->UpdateLayout(outputWidth, outputHeight);
            Vector<const UIElement*> controls;
            CollectTextControls(canvas->GetRoot(), controls);
            const float scale = canvas->GetLayout().GetResolved().scale;
            for (const UIElement* control : controls) {
                if (control->rect.IsEmpty()) {
                    continue;
                }
                const float spare = control->IsInteractive() ? air : 0.0f;
                const UIContentFit fit = control->CheckContent(control->rect.w - 2.0f * spare, control->rect.h, scale);
                EXPECT_TRUE(!fit.hasContent || fit.fits) << node << " " << control->name.ToStringView().data() << " cuts its text at " << outputWidth << "x" << outputHeight;
            }
        }

        /// What the model says the slot shows: a tile, or nullopt for a back. `allFaces` says that every concealed tile is open, otherwise
        /// only those of `faceSeat`.
        Optional<Tile> Expected(const TileSlot& slot, bool allFaces, Seat faceSeat) const {
            const PlayerHand& held = Hand().GetHand(slot.seat);
            const bool open = allFaces || slot.seat == faceSeat;
            switch (slot.role) {
                case SlotRole::HandTile:
                    return open ? Optional<Tile>(At(held.concealed, slot.index)) : std::nullopt;
                case SlotRole::MeldTile: {
                    const Meld& meld = At(held.melds, slot.index);
                    return (!meld.concealed || open) ? Optional<Tile>(LaidTile(meld, slot.part)) : std::nullopt;
                }
                case SlotRole::BonusTile:
                    return At(held.bonus, slot.index);
                case SlotRole::DiscardTile:
                    return At(Hand().Discards(), slot.index).tile;
                case SlotRole::Indicator: {
                    const DoraIndicators indicators = slot.part == 0 ? Hand().OpenDoraIndicators() : RevealedUraIndicators(Hand());
                    return slot.index < static_cast<int>(indicators.size()) ? Optional<Tile>(indicators[slot.index]) : std::nullopt;
                }
                case SlotRole::WallStack:
                    break;
            }
            return std::nullopt;
        }

        /// Every slot of the layout was drawn once, in order, at its rect, with the face the model allows; nothing else was a tile. A slot is
        /// drawn turned exactly when its `rotation` is not 0, about the centre of its rect, with the unturned rectangle `UprightRect`.
        void ExpectTableDrawn(bool allFaces, Seat faceSeat) {
            const Vector<TileDraw> draws = TileDraws();
            const TableLayout& layout = _table->GetLayout();
            ASSERT_EQ(draws.size(), layout.slots.size());
            for (size_t i = 0; i < draws.size(); ++i) {
                const TileSlot& slot = layout.slots[i];
                const DrawCall& call = draws[i].call;
                const Optional<Tile> tile = Expected(slot, allFaces, faceSeat);
                const Rect expected = slot.role == SlotRole::WallStack ? StackRect() : tile ? SourceRect(*tile) : BackRect();
                ASSERT_TRUE(call.source.has_value()) << "slot " << i;
                EXPECT_EQ(call.source->x, expected.x) << "slot " << i << " role " << static_cast<int>(slot.role) << " seat " << slot.seat;
                EXPECT_EQ(call.source->y, expected.y) << "slot " << i << " role " << static_cast<int>(slot.role) << " seat " << slot.seat;
                EXPECT_EQ(call.rect.x, slot.rect.x) << "slot " << i;
                EXPECT_EQ(call.rect.y, slot.rect.y) << "slot " << i;
                EXPECT_EQ(call.rect.w, slot.rect.w) << "slot " << i;
                EXPECT_EQ(call.rect.h, slot.rect.h) << "slot " << i;
                const Optional<TurnedDraw>& turn = draws[i].turn;
                EXPECT_EQ(turn.has_value(), slot.rotation != 0.0f) << "slot " << i << " role " << static_cast<int>(slot.role) << " seat " << slot.seat;
                if (turn && slot.rotation != 0.0f) {
                    const Rect upright = UprightRect(slot.rect, slot.rotation);
                    EXPECT_EQ(turn->transform.rotation, slot.rotation) << "slot " << i;
                    EXPECT_EQ(turn->transform.pivotX, RectCentreX(slot.rect)) << "slot " << i;
                    EXPECT_EQ(turn->transform.pivotY, RectCentreY(slot.rect)) << "slot " << i;
                    EXPECT_FALSE(turn->transform.flipX || turn->transform.flipY) << "slot " << i;
                    EXPECT_EQ(turn->upright.x, upright.x) << "slot " << i;
                    EXPECT_EQ(turn->upright.y, upright.y) << "slot " << i;
                    EXPECT_EQ(turn->upright.w, upright.w) << "slot " << i;
                    EXPECT_EQ(turn->upright.h, upright.h) << "slot " << i;
                }
            }
        }

        /// The number of hand tiles of `seat` in the layout that are drawn face up.
        int FaceUpHandTiles(Seat seat) const {
            const Vector<DrawCall> calls = TileCalls();
            const TableLayout& layout = _table->GetLayout();
            int faceUp = 0;
            for (size_t i = 0; i < calls.size() && i < layout.slots.size(); ++i) {
                const TileSlot& slot = layout.slots[i];
                const Rect& source = Require(calls[i].source);
                const bool isBack = source.x == BackRect().x && source.y == BackRect().y;
                if (slot.role == SlotRole::HandTile && slot.seat == seat && !isBack) {
                    ++faceUp;
                }
            }
            return faceUp;
        }

        /// Steps the computers (all seats) until `done` or the limit; false when the limit came first.
        template <typename Done>
        bool StepUntil(Done done) {
            for (int step = 0; step < kActionLimit; ++step) {
                if (done()) {
                    return true;
                }
                if (_game->GetSession().GetPhase() != SessionPhase::Playing || !_game->GetSession().StepComputer().has_value()) {
                    return false;
                }
            }
            return false;
        }

        const ITexture* _atlasTexture = nullptr;
        const ITexture* _emblemTexture = nullptr;  // the emblem atlas of the seat plates (`MahjongTableGroundComponent::SetEmblemTexture`)
        IntrusivePtr<TurnRecordingRenderer> _renderer;
        IntrusivePtr<SceneManager> _manager;
        MahjongGame* _game = nullptr;
        MahjongTableComponent* _table = nullptr;
        MahjongPaceComponent* _pace = nullptr;
        IntrusivePtr<ITexture> _standInAtlas;               // what `_atlasTexture` points at, held for the sprites of the board
        Vector<UniquePtr<EvictProbeSprite>> _boardSprites;  // `SetUpBoardTiles`
    };

}  // namespace BECore::Mahjong::Tests
