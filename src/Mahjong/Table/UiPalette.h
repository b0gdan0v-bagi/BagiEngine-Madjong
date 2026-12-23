#pragma once

#include <BECore/Math/Color.h>
#include <EASTL/array.h>

namespace BECore::Mahjong {

    /**
     * The look of the game in numbers: the roles of the palette, the type scale and the spacing grid. The colours of the palette are not here
     * but in `config/UIThemes.xml`, one table per theme (`kUiPaletteNames` and `kTablePaletteNames` list the roles every theme defines); the
     * scene file writes `@role`, the sizes of `kFontScale` and every position and size on the grid of `kGridUnit`, and `MahjongUiStyleTest`
     * holds it to all three. The roles are in `config/CLAUDE.md` ("UI style"): a new control takes the role of what it does, never a new
     * literal. The colours that stay here, from `kTileShadow` to `kAdvisedFrame` and the marks of the plates, are the table's marks: they sit
     * on the ivory tiles, which no theme changes, so they are constants and not tokens.
     *
     * **Gold is the table's family of marks**, and nothing else on the table is gold; the wind bars, the danger marks and the dealer mark
     * are roles of their own. `kClaimLostFrame`, `kSeatTurnFrame` and `kPanelTurnLight` each have an alpha of their own, because the tests find a mark by its colour.
     */

    /// The table: its colours are the `felt`, `feltRim` and `feltLip` tokens (`TablePalette`).
    /// The rim is this wide on every side of the view.
    inline constexpr float kRimWidth = 8.0f;
    /// A thin line on the inner side of the rim, under every tile.
    inline constexpr float kFeltLipWidth = 2.0f;
    /// The two layers of a tile's shadow, both under the tile: the tight one at an offset, the fainter one round it. Neither is a mark.
    inline constexpr Color kTileShadow{0, 0, 0, 70};
    inline constexpr Color kTileShadowSoft{0, 0, 0, 34};
    /// A tile's shadow falls this far down and right.
    inline constexpr float kTileShadowOffset = 2.0f;
    /// How far the soft layer of a tile's shadow reaches past the tight one on every side, in view units.
    inline constexpr float kTileShadowSoftMargin = 2.0f;
    /// The rack under the viewer's hand (the bottom seat, whoever sits there): the `handRackLip` colour is the whole plate, the `handRack`
    /// colour lies on it with the lip left on three sides, so it reads as raised. Wood in every theme, nowhere near the gold of a mark;
    /// under every tile and mark.
    inline constexpr float kRackPadding = 4.0f;
    inline constexpr float kHandRackLipWidth = 2.0f;
    /// Behind the hand of the seat whose turn it is.
    inline constexpr Color kTurnMark{255, 214, 80, 90};
    /// How far past the tiles the fill behind the acting seat's hand or a set just laid, and the frame of a declared hand, reach.
    inline constexpr float kActingMargin = 4.0f;
    /// Round the discard that waits for a claim.
    inline constexpr Color kPendingFrame{255, 214, 80, 200};
    /// How far the frame of a pending discard reaches past its tile; also the width of the frame inside a hand tile a chow would take.
    inline constexpr float kPendingMargin = 3.0f;
    /// A tint over the face of the last discard (not a frame, so it stays apart from `kPendingFrame`, which shows besides it).
    inline constexpr Color kLastDiscardMark{255, 214, 80, 110};
    /// A tint over the face of the tile the viewer has just drawn, in its place in the sorted hand.
    inline constexpr Color kDrawnTileMark{255, 214, 80, 130};
    /// The bar along the edge of the claimed tile of an open set that faces the seat it came from.
    inline constexpr Color kClaimedEdge{255, 214, 80, 255};
    inline constexpr float kClaimedEdgeWidth = 4.0f;
    /// Behind the set that was just laid, blinking: on for the first half of each `kClaimBlinkSeconds`, for `kClaimHighlightSeconds`.
    inline constexpr Color kClaimHighlight{255, 214, 80, 120};
    inline constexpr float kClaimHighlightSeconds = 2.0f;
    inline constexpr float kClaimBlinkSeconds = 0.5f;
    /// Round the plate of a seat whose claim lost to a better one in the last claim window; the plate of the seat that won blinks in
    /// `kClaimHighlight`. Both last as long as the set just laid is highlighted, so the two signs of one window end together.
    inline constexpr Color kClaimLostFrame{255, 214, 80, 180};
    inline constexpr float kClaimLostSeconds = kClaimHighlightSeconds;
    /// The score table of a hand seen won waits this long after the winning tile lies in the hand, so that the burst on it plays before the
    /// plate lies down.
    inline constexpr float kWinHoldSeconds = 1.5f;
    /// Round the hand of a seat that has declared its calling hand (public), behind the tiles; it stays while the declaration stands.
    inline constexpr Color kCallingFrame{255, 214, 80, 160};
    inline constexpr float kCallingFrameWidth = 3.0f;
    /// A bar inside the bottom edge of a tile of the viewer's declared hand whose discard leaves the hand waiting (`KeepsWaitingDiscards`).
    /// Inside the tile, so it stays apart from the `kDeclareMark` bar of the hints (under the tile).
    inline constexpr Color kKeepsWaitingMark{255, 214, 80, 220};
    inline constexpr float kKeepsWaitingBarHeight = 6.0f;
    /// A bar along the top edge of a hand tile that is the own seat wind or the round wind (`WindMarkOf`); a tile that is both has the left
    /// half in the first and the right half in the second. At the edge the hints' bars do not use. Not gold: they say what the tile is
    /// worth, not what to do.
    inline constexpr Color kSeatWindMark{90, 180, 255, 255};
    inline constexpr Color kRoundWindMark{200, 140, 255, 255};
    inline constexpr float kWindMarkBarHeight = 6.0f;
    /// Over a tile that cannot be discarded now (the next discard has to declare the calling hand).
    inline constexpr Color kVeil{0, 0, 0, 140};
    /// The danger marks of the hints (`DangerMarks`): a bar inside the left edge of a hand tile while an opponent has declared. Each is a
    /// role of its own, none gold, a wind bar or the dealer's red.
    inline constexpr Color kSafeMark{70, 200, 110, 255};
    inline constexpr Color kRiskyMark{255, 140, 30, 255};
    inline constexpr Color kDangerMark{235, 40, 70, 255};
    inline constexpr float kDangerMarkWidth = 5.0f;
    /// The hints' marks on the viewer's hand, in the gold family: a bar under a tile whose discard declares the calling hand, and the
    /// frame on the tile the computer would discard (they differ in shape and in alpha).
    inline constexpr Color kDeclareMark{255, 214, 80, 255};
    inline constexpr Color kAdvisedFrame{255, 214, 80, 230};

    /// The seat plates (the table paints them; the words are labels of the node `SeatPlates`): the fill starts at the `hudPanel` colour; the plate of the seat whose turn it is gets the tint
    /// `kTurnMark` and the frame `kSeatTurnFrame`, the emblem's turn and calling rings are tinted `kSeatTurnFrame` and `kCallingFrame` (no new gold), the dealer gets a red bar along the top edge.
    inline constexpr Color kSeatTurnFrame{255, 214, 80, 240};
    inline constexpr float kSeatTurnFrameWidth = 4.0f;
    inline constexpr Color kDealerMark{200, 70, 60, 255};
    inline constexpr float kDealerMarkHeight = 6.0f;

    /// The centre panel (the table paints it; the words are labels of the node `CenterPanel`): its ground is the plates' panel, the turn
    /// light a gold bar along the edge that faces the seat to play, the dealer a red bar on the inner boundary of the dealer's cell.
    inline constexpr Color kPanelTurnLight{255, 214, 80, 250};
    inline constexpr float kPanelTurnLightWidth = 4.0f;
    inline constexpr Color kPanelDealerMark{200, 70, 60, 250};
    /// The riichi stick of a declared seat: an ivory bar with a red dot, on the wall ring.
    inline constexpr Color kRiichiStick{240, 236, 222, 254};
    inline constexpr Color kRiichiStickDot{200, 70, 60, 254};
    inline constexpr float kRiichiStickLength = 80.0f;
    inline constexpr float kRiichiStickThickness = 8.0f;

    /// The HUD and the seat plates keep this far clear of a discard block and of the wall ring, in view units.
    inline constexpr float kPlatePadding = 4.0f;

    /// The roles of the scene file's colours, tokens of `config/UIThemes.xml` (`kUiPaletteNames` holds them in the order of the file).
    inline constexpr int kUiPaletteSize = 28;
    // clang-format off
    inline constexpr Array<const char*, kUiPaletteSize> kUiPaletteNames{{
        "scrim",
        "surface",
        "surfaceRaised",
        "header",
        "hudPanel",
        "primary",
        "secondary",
        "neutral",
        "danger",
        "text",
        "textMuted",
        "accent",
        "primaryDeep",
        "secondaryDeep",
        "neutralDeep",
        "dangerDeep",
        "surfaceDeep",
        "surfaceRaisedDeep",
        "headerDeep",
        "hudPanelDeep",
        "frame",
        "frameLight",
        "shadow",
        "highlight",
        "outline",
        "glowPrimary",
        "winnerRow",
        "placeBadge",
    }};
    // clang-format on

    /// The roles the table paints itself (`TablePalette`), tokens of `config/UIThemes.xml` beside `kUiPaletteNames`; `stageBackdrop` tints Home's
    /// 3D backdrop. The seat plates and the centre panel take `hudPanel` / `hudPanelDeep` as their fill.
    inline constexpr int kTablePaletteSize = 9;
    // clang-format off
    inline constexpr Array<const char*, kTablePaletteSize> kTablePaletteNames{{
        "felt",
        "feltRim",
        "feltLip",
        "handRack",
        "handRackLip",
        "plateFrame",
        "plateShadow",
        "plateHighlight",
        "stageBackdrop",
    }};
    // clang-format on

    /// The type scale: small, body, title. No other `fontSize` in the scene file.
    inline constexpr Array<int, 3> kFontScale{{18, 22, 28}};

    /// The families of the text (`TextConfig.xml` of the engine): the display font of headlines and scores (outlined in the `outline`
    /// role) and the text font, whose bold is the text of a button. A family is not a size: `kFontScale` stays the only sizes.
    inline constexpr const char* kFontFamilyDisplay = "Russo One";
    inline constexpr const char* kFontFamilyText = "PT Sans";
    inline constexpr int kFontWeightRegular = 400;
    inline constexpr int kFontWeightBold = 700;
    inline constexpr int kTextOutlineWidth = 2;

    /// The scale of the skin (`config/CLAUDE.md`, "UI style"): three corner radii by kind of box, one border width, one soft shadow for a
    /// raised thing and none for a row. `MahjongUiStyleTest` holds the scene file to them.
    inline constexpr int kCornerSmall = 8;
    inline constexpr int kCornerMiddle = 12;
    inline constexpr int kCornerLarge = 16;
    inline constexpr Array<int, 3> kCornerScale{{kCornerSmall, kCornerMiddle, kCornerLarge}};
    inline constexpr int kBorderWidth = 2;
    inline constexpr int kShadowOffsetY = 4;
    inline constexpr int kShadowBlur = 8;

    /// The motion of a modal screen (`transition*` fields of its canvas; `config/CLAUDE.md`, "UI style"): a fade, and for a card in the
    /// middle of the window also a rise about the centre. A plate that must keep its rect for the cover test fades only; state-bound
    /// plates have none, since a fade there is latency. `MahjongUiStyleTest` holds the scene file to these numbers.
    inline constexpr float kMotionShowSeconds = 0.18f;
    inline constexpr float kMotionHideSeconds = 0.12f;
    inline constexpr float kMotionScaleFrom = 0.96f;
    inline constexpr const char* kMotionEase = "QuadOut";

    /// The table's own panels, the four seat plates and the centre panel, painted by `MahjongTableComponent` as one rounded framed box
    /// (the order of `UIElement::DrawBoxIn`). The radius and the border are those of the scale above times the table's unit; a mark's bar
    /// along an edge is inset by the radius at both ends so it stays on the straight part. The colours are the `TablePalette` of the theme (the
    /// fill is `hudPanel` to `hudPanelDeep`), and `SeatPlatesTest` holds the numbers equal to the scale.
    inline constexpr float kSeatPlateCorner = static_cast<float>(kCornerMiddle);
    inline constexpr float kSeatPlateBorder = static_cast<float>(kBorderWidth);

    /// The spacing grid: every position, size, spacing and padding of the scene file is a multiple of the unit; the step is the usual gap
    /// between controls and the margin to the edge of the view.
    inline constexpr int kGridUnit = 4;
    inline constexpr int kGridStep = 8;

    /// The anatomy of a modal screen (`Setup`, `Handoff`, `HandOver`, `MatchOver`), in view units; the tests of the screens check it.
    inline constexpr float kModalPadding = 16.0f;
    inline constexpr float kModalGap = static_cast<float>(kGridStep);
    inline constexpr float kModalSectionGap = 16.0f;
    inline constexpr float kModalTitleHeight = 48.0f;
    inline constexpr float kMainButtonHeight = 64.0f;
    inline constexpr float kViewMargin = 8.0f;

}  // namespace BECore::Mahjong
