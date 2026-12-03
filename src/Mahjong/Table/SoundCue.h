#pragma once

#include <BECore/Audio/AudioTypes.h>
#include <BECore/PoolString/PoolString.h>
#include <Mahjong/Game/HandModel.h>

namespace BECore::Mahjong {

    /// The sounds of the table and of a button: one clip per cue (`SoundCue.cpp` holds the path, the bus and the volume of each).
    CORE_ENUM(SoundCue, uint8_t, Draw, Discard, Chow, Pung, Kong, Win, DrawnHand, Click)

    /// What happened on one table between two looks at the same hand, public data only.
    struct TableChange {
        /// The entries of `HandModel::Moves()` made since.
        Span<const HandMove> moves;
        /// Tiles left the wall.
        bool drew = false;
        /// The hand ended since.
        bool ended = false;
        /// Somebody won it; read with `ended` only.
        bool won = false;
        /// The seat the table is seen from, and the one whose turn it is now (who drew).
        Seat viewer = kNoSeat;
        Seat current = kNoSeat;
    };

    /// What sounds for a change: at most one cue of a move or of the end, and the draw beside it.
    struct TableCues {
        Optional<SoundCue> main;
        bool draw = false;
        /// Made by another seat than the viewer's: played at `kOthersVolume`. The end of a hand is everybody's.
        bool mainOfOthers = false;
        bool drawOfOthers = false;
    };

    /// How loud the moves of the other three sound beside the player's own: three of every four sounds of a table are theirs.
    inline constexpr float kOthersVolume = 0.5f;

    /**
     * @brief The cues of @p change. One main cue, the most important thing that happened: the end of the hand, else a kong, a pung, a chow,
     *        else a discard (a claim and the discard after it are one step of the table, and the claim is the news).
     *
     * The draw sounds beside a discard, since the rules draw in the same step when nobody can claim. It is silent beside a kong, whose
     * replacement tile is part of it, and at the end of the hand.
     */
    [[nodiscard]] TableCues CuesOf(const TableChange& change);

    /// The virtual path of the clip of a cue. Interned on the first call, so every later frame allocates nothing.
    [[nodiscard]] PoolString ClipPath(SoundCue cue);
    /// `Sfx` for the table, `Ui` for the button.
    [[nodiscard]] AudioBus CueBus(SoundCue cue);
    /// How loud a cue plays, 0 to 1, before the bus and the master level.
    [[nodiscard]] float CueVolume(SoundCue cue);

}  // namespace BECore::Mahjong
