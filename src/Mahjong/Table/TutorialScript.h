#pragma once

#include <BECore/Reflection/TypeTraits.h>
#include <BECore/Utils/EnumUtils.h>
#include <Mahjong/Game/FixedWall.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/Seats.h>

namespace BECore {

    class IDeserializer;

}  // namespace BECore

namespace BECore::Mahjong {

    /// The config (`config/MahjongTutorialHand.xml`) that holds the hand of the tutorial.
    inline constexpr StringView kTutorialScriptName = "MahjongTutorialHand";

    /// The seat of the person who learns; the other seats are computers.
    inline constexpr Seat kTutorialPerson = 0;

    /// The seed of the tutorial's match: the deal and every move are the script's, so it only has to be one seed.
    inline constexpr uint32_t kTutorialSeed = 1;

    /// The places of the script a step of the tutorial can bring the table to: each is right before the move that carries it. `None`:
    /// no mark; `End`: after the last move, never written on a move.
    CORE_ENUM(TutorialMark, uint8_t, None, Draw, AfterDraw, Pung, PungDiscard, AfterPungDiscard, Chow, ChowDiscard, AfterChowDiscard, Kong, Declare, AfterDeclare, Win, End)

    /// One move of the script as the file writes it.
    struct TutorialMoveEntry {
        BE_CLASS(TutorialMoveEntry)

        BE_REFLECT_FIELD BE_FIELD_ATTRS(required) int32_t seat = 0;
        BE_REFLECT_FIELD BE_FIELD_ATTRS(required) ActionKind action = ActionKind::Pass;
        /// The tile of a discard or a kong, in the notation of `Tile.h`
        BE_REFLECT_FIELD String tile;
        /// What a `Claim` claims the pending tile for
        BE_REFLECT_FIELD ClaimKind claim = ClaimKind::Chow;
        /// The lowest tile of the sequence of a chow
        BE_REFLECT_FIELD String chow;
        /// The calling hand is declared with the discard
        BE_REFLECT_FIELD bool declare = false;
        BE_REFLECT_FIELD TutorialMark mark = TutorialMark::None;
    };

    /// The document of the config: a deal (`FixedDeal`, its tiles as texts) and the moves of the four seats.
    struct TutorialHandFile {
        BE_CLASS(TutorialHandFile)

        /// The dealer
        BE_REFLECT_FIELD int32_t east = 0;
        /// The 13 tiles of each seat, by seat, in the order the deal gives them
        BE_REFLECT_FIELD Vector<String> hands;
        /// The tiles drawn after the deal, in order
        BE_REFLECT_FIELD String live;
        /// The loose tiles, in the order they are drawn
        BE_REFLECT_FIELD String loose;
        /// Every action of the hand in order, but the passes of the computers
        BE_REFLECT_FIELD Vector<TutorialMoveEntry> moves;
    };

    /// One move of a script that was read.
    struct TutorialMove {
        Seat seat = 0;
        HandAction action;
        TutorialMark mark = TutorialMark::None;
    };

    /// The accepted actions of the person in the hand so far.
    struct TutorialCounts {
        int discards = 0;
        int pungs = 0;
        int chows = 0;
        int kongs = 0;

        void Add(const HandAction& action) noexcept;

        bool operator==(const TutorialCounts&) const = default;
    };

    /**
     * @brief The scripted hand of the tutorial: the position it starts from and the moves that finish it.
     *
     * A script that was read replays on a match of `TutorialSettings()` to a finished hand, so whoever follows it meets no refused
     * move and no turn without one. The moves leave out the passes of the computers: a computer in a claim window with no move due
     * passes. The person passes only by a move.
     */
    struct TutorialScript {
        FixedStart start;
        Vector<TutorialMove> moves;

        /// The number of moves before `mark`; nullopt for `None` and for a mark no move carries.
        [[nodiscard]] Optional<size_t> MovesBefore(TutorialMark mark) const noexcept;
        /// The move `actor` makes on `hand` once `done` moves are made: the next one, when it is the actor's and of the kind the phase
        /// asks for (a claim or a pass in a window, anything else on a turn); null otherwise.
        [[nodiscard]] const TutorialMove* DueMove(size_t done, const HandModel& hand, Seat actor) const noexcept;
        /// What the script has `actor`, a computer, do: its due move, else a pass in a window; nullopt on a turn without a move.
        [[nodiscard]] Optional<HandAction> ComputerAction(size_t done, const HandModel& hand, Seat actor) const;
    };

    /// The settings the tutorial is played under, whatever the player chose: the classic rules, the words and the deal are written for them.
    [[nodiscard]] MahjongSettings TutorialSettings();

    /// The script read from a document and what was wrong with it; the script is used only when `Ok()`.
    struct TutorialScriptParse {
        TutorialScript script;
        /// One line per problem: the document, the field and what is wrong
        Vector<String> errors;

        [[nodiscard]] bool Ok() const noexcept {
            return errors.empty();
        }
    };

    /// Reads the document from @p reader (positioned at its root), strict about numbers, booleans, names and keys (a cooked file has no
    /// unknown key, the cook refuses it), and ends the load. Refused besides: a tile that does not read, a mark written twice or `End`,
    /// a deal the wall refuses and moves that do not play the hand to its end. Pure: it asks no service.
    [[nodiscard]] TutorialScriptParse ParseTutorialScript(IDeserializer& reader, StringView documentName);

}  // namespace BECore::Mahjong
