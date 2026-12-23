#pragma once

#include <EASTL/array.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Table/Words.h>

namespace BECore::Mahjong {

    /**
     * The action buttons of the table (the node and canvas `Actions`): what the person to act can do besides clicking a tile to discard
     * it. Plain C++, no scene: `MakeActionButtons` turns `HandModel::LegalActions` into the shown buttons, the `HandAction` each performs,
     * the tiles pictured on it and the key of its hint. The words are keys of `config/UIStrings.xml`: this file holds no English.
     */
    CORE_ENUM(ButtonKind, uint8_t, Win, ClaimMahjong, ClaimPung, ClaimPung1, ClaimKong, ClaimChow0, ClaimChow1, ClaimChow2, ClaimChow3, ClaimChow4, Pass, ConcealedKong0, ConcealedKong1,
              ConcealedKong2, UpgradeKong, UpgradeKong1, UpgradeKong2, AbortDraw, Declare)

    inline constexpr int kButtonCount = static_cast<int>(EnumUtils<ButtonKind>::Count());
    /// A red five of the hand makes a claim two, with it and without it: a pung of a five twice, and at most five chows, when a 4 or a 6
    /// completes two sequences that take a five from the hand and one that does not.
    inline constexpr int kPungButtons = 2;
    inline constexpr int kChowButtons = 5;
    /// Fourteen concealed tiles hold at most three sets of four equal tiles, and a turn lists at most three kongs of both sorts.
    inline constexpr int kConcealedKongButtons = 3;
    inline constexpr int kUpgradeKongButtons = 3;

    /// The most tiles pictured on one button: the three tiles of a chow.
    inline constexpr int kMaxButtonTiles = 3;
    /// The longest sentence of `HintOf` in characters (code points, in any language of the table): two lines of the hint label of the scene.
    inline constexpr size_t kMaxHintLength = 90;

    /// How the scene file names a button: its element, the action and value it emits, the key of the word the file shows on it
    /// (`button.<ButtonKind>`), the key of its hint under the classic rules (`hint.<ButtonKind>`; the buttons of one sort share one,
    /// as the chows do `hint.ClaimChow`; `WordKey` and `HintKey` know the rules) and the most tiles pictured on it. The keys are
    /// literals that live as long as the program.
    struct ButtonSpec {
        const char* element;
        const char* action;
        const char* value;
        const char* wordKey;
        const char* hintKey;
        int maxTiles;
    };

    [[nodiscard]] const ButtonSpec& SpecOf(ButtonKind kind) noexcept;

    /// The name of the element with a `UIImageComponent` that pictures tile `t` (0..`maxTiles` - 1) on the button, as the scene file has
    /// it ("Chow1Tile2").
    [[nodiscard]] inline String TileImageName(ButtonKind kind, int t) {
        return Format("{}Tile{}", SpecOf(kind).element, t);
    }

    /// The values of the toggle `Declare`: it emits the state it asks for (`SpecOf(Declare).value` is "on", this is the other one).
    inline constexpr StringView kDeclareOn = "on";
    inline constexpr StringView kDeclareOff = "off";

    /// The button that emits `action` with `value`, nullopt for an action that no button emits.
    [[nodiscard]] Optional<ButtonKind> ButtonOf(StringView action, StringView value) noexcept;

    /// The key of the word of the button under `rules`, a literal: `SpecOf(kind).wordKey`, but where a declaration costs a bet
    /// (`RuleSet::callingStake`) `Declare` is riichi. That button's word is therefore a variable of the scene, not a key in its file.
    [[nodiscard]] StringView WordKey(ButtonKind kind, const RuleSet& rules) noexcept;

    /// The key of the sentence of the button under `rules`, never empty, a literal: `SpecOf(kind).hintKey`, but `Declare` has
    /// another one for riichi, and where no win needs the declaration (`IsCallingOptional`).
    [[nodiscard]] StringView HintKey(ButtonKind kind, const RuleSet& rules) noexcept;

    /// The word under rules without a bet; of `Declare` ask the overload that takes the rules.
    [[nodiscard]] String WordOf(const UIStrings& strings, ButtonKind kind);
    [[nodiscard]] String WordOf(const UIStrings& strings, ButtonKind kind, const RuleSet& rules);

    /// The sentence that tells the player what the button does under `rules` (never empty).
    [[nodiscard]] String HintOf(const UIStrings& strings, ButtonKind kind, const RuleSet& rules);

    /// One button. `Declare` performs no action: it only sets the flag of the next discard. `tiles` has fewer than `maxTiles` when a
    /// tile is not known; `hintKey` is empty while the button is not shown. The state holds no language, so it stays equal by value when
    /// the language changes.
    struct ButtonState {
        bool shown = false;
        HandAction action;
        Array<Tile, kMaxButtonTiles> tiles;
        int tileCount = 0;
        StringView hintKey;

        bool operator==(const ButtonState&) const = default;
    };

    struct ActionButtons {
        Array<ButtonState, kButtonCount> buttons;

        [[nodiscard]] const ButtonState& operator[](ButtonKind kind) const noexcept {
            return buttons[static_cast<size_t>(kind)];
        }
        [[nodiscard]] ButtonState& operator[](ButtonKind kind) noexcept {
            return buttons[static_cast<size_t>(kind)];
        }

        bool operator==(const ActionButtons&) const = default;
    };

    /**
     * The buttons for the actions a seat can take now (`HandModel::LegalActions`). A discard is no button (the tile is clicked);
     * `Declare` is shown when some listed discard declares the calling hand. One button per listed pung, chow, concealed kong and
     * added kong, in the order listed. Pictured tiles: the three of a chow, the `pendingTile` (the discard or the robbed kong's
     * tile; none when unknown) for a claim of mahjong, pung or kong, the tile of a concealed or added kong. A claim that takes the
     * red five of the hand pictures it, so the two buttons of one claim differ. The hint keys are those of the table's `rules`.
     */
    [[nodiscard]] ActionButtons MakeActionButtons(const Vector<HandAction>& legal, Optional<Tile> pendingTile, const RuleSet& rules);

    /// The tiles of the hand a chow takes: the two of its sequence besides the pending discard.
    struct ChowTakes {
        Array<Tile, 2> tiles;
        int count = 0;
    };

    /**
     * The tiles of the hand to mark while chows are offered: those of the `hovered` chow button, else of the one chow on offer; none when
     * several are offered and none is hovered. The sequence is the three tiles pictured on the button less the `pending` discard (the
     * first of its kind); each tile is a face, so a red five and a plain one of a hand are told apart.
     */
    [[nodiscard]] ChowTakes ChowTilesTaken(const ActionButtons& buttons, Tile pending, Optional<ButtonKind> hovered);

}  // namespace BECore::Mahjong
