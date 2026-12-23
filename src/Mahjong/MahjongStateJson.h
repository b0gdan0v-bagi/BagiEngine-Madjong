#pragma once

#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/TableSession.h>
#include <Mahjong/MahjongWireJson.h>

namespace BECore::Mahjong {

    /// The members only the online view has (`ready`, `format`, `hintsAllowed`); the control state does not.
    struct OnlineViewParts {
        /// Who pressed "next hand" in the ready check of a finished hand.
        Array<bool, kSeatCount> ready{};
        int format = 0;
        bool hintsAllowed = false;
    };

    /// What differs between the two users of the table state: the control API (`MahjongGameControl`, over a `TableSession`) and the
    /// online view (`MahjongSeatedGame`, over a `Match` alone). They share the keys, so a change here is a change of the wire format
    /// (the "A view" bullet of `src/Mahjong/Online/CLAUDE.md`). Pointers are borrowed for the call.
    struct StateJsonContext {
        const Match& match;
        /// The phase of the session, or `PhaseOfMatch(match)` for a user with no `TableSession`.
        SessionPhase phase = SessionPhase::Playing;
        uint64_t version = 0;
        /// The seat the view is made for; `kNoSeat` is a spectator (no own tiles, `seat` and `seatWind` null).
        Seat viewSeat = kNoSeat;
        /// The kind of each seat for the `kind` key of `seats[i]`; null leaves the key out (online: the lobby says who is a person).
        const SeatSetup* kinds = nullptr;
        /// The level of each seat for the `level` and `levels` keys; null leaves both out. `level` is `FirstComputerLevel(kinds, levels)`
        /// (without `kinds` every seat counts as a computer).
        const SeatLevels* levels = nullptr;
        /// The id of the table theme for the `theme` key; empty leaves the key out (the control state names it, the online view must not).
        StringView theme;
        /// The online view's `ready`, `format` and `hintsAllowed`, each in its place in byte order; null leaves all three out.
        const OnlineViewParts* online = nullptr;
    };

    /// One name of the wire format and the value it stands for. The tables below are the only place a name is written: the writers
    /// (`NameOf`) and the readers (`ValueOf`) of the state, the online view and the match log share them, so a name cannot differ
    /// between the two directions. A new enumerator needs a row (`MahjongWireJsonTest` counts them).
    template <typename TEnum>
    struct NamedValue {
        StringView name;
        TEnum value;
    };

    inline constexpr NamedValue<Phase> kTurnPhaseNames[] = {{"discard", Phase::Discard}, {"claim", Phase::Claim}, {"rob_kong", Phase::RobKong}, {"finished", Phase::Finished}};
    inline constexpr NamedValue<MeldKind> kMeldKindNames[] = {{"chow", MeldKind::Chow}, {"pung", MeldKind::Pung}, {"kong", MeldKind::Kong}};
    inline constexpr NamedValue<ResultKind> kResultKindNames[] = {{"win", ResultKind::Win}, {"drawn", ResultKind::Drawn}};
    inline constexpr NamedValue<DrawnKind> kDrawnKindNames[] = {{"exhaustive", DrawnKind::Exhaustive}, {"nine_terminals", DrawnKind::NineTerminals},
                                                                {"four_winds", DrawnKind::FourWinds},  {"four_declarations", DrawnKind::FourDeclarations},
                                                                {"four_kongs", DrawnKind::FourKongs},  {"three_wins", DrawnKind::ThreeWins}};
    inline constexpr NamedValue<WinSource> kWinSourceNames[] = {{"discard", WinSource::Discard}, {"self_draw", WinSource::SelfDraw}, {"robbed_kong", WinSource::RobbedKong}};
    /// Who plays a seat, as the state of the control API writes it and the editor's cheats read it.
    inline constexpr NamedValue<SeatKind> kSeatKindNames[] = {{"person", SeatKind::Person}, {"computer", SeatKind::Computer}};
    inline constexpr NamedValue<SessionPhase> kSessionPhaseNames[] = {{"playing", SessionPhase::Playing}, {"hand_over", SessionPhase::HandOver}, {"match_over", SessionPhase::MatchOver}};

    /// The name of `value` in `table`; `fallback` for a value the table lacks (a corrupted enum).
    template <typename TEnum, size_t N>
    [[nodiscard]] constexpr StringView NameOf(const NamedValue<TEnum> (&table)[N], TEnum value, StringView fallback) noexcept {
        for (const NamedValue<TEnum>& row : table) {
            if (row.value == value) {
                return row.name;
            }
        }
        return fallback;
    }

    /// The value named `name` in `table`, nullopt for another text.
    template <typename TEnum, size_t N>
    [[nodiscard]] constexpr Optional<TEnum> ValueOf(const NamedValue<TEnum> (&table)[N], StringView name) noexcept {
        for (const NamedValue<TEnum>& row : table) {
            if (row.name == name) {
                return row.value;
            }
        }
        return std::nullopt;
    }

    /// "playing" | "hand_over" | "match_over".
    [[nodiscard]] StringView PhaseName(SessionPhase phase);

    /**
     * The writers append one value to @p writer, leave no container open and write every object's keys in byte order (the wire of the
     * room and the control answers are read by text; `MahjongWireJson.h`). A member with no value is an explicit `null`; a member a
     * writer says it leaves out is absent.
     */

    /// The open melds of a seat as the state lists them.
    void WriteMelds(JsonWriter& writer, const Vector<Meld>& melds);

    /// What a finished hand came to, all four hands open: the `result` of the state. The keys of a rule are there only under it, so
    /// other rules keep their bytes: `alsoWon`, `draw`, `nagashi`, `stakesLeft`, `waiting`; `voidedStake` and `uraIndicators` only
    /// when there is one to name.
    void WriteResult(JsonWriter& writer, const HandModel& hand);

    /// The settlement `next_hand` answers: the outcome and the money, not the breakdowns (they are in `result`).
    void WriteSettlement(JsonWriter& writer, const HandSettlement& settlement);

    /// One entry of `seats`. `view` is the view of `context.viewSeat` (of any seat for a spectator, whose own tiles are not read); the
    /// melds of the viewing seat are its own, with the concealed kongs. Reads of the other hands: their size only.
    void WriteSeat(JsonWriter& writer, const StateJsonContext& context, const TableView& view, Seat seat);

    /// The whole state object from `view`; `kind`, `level`, `levels`, `theme` and the online part only when the context has them,
    /// `result` when `context.phase` is not `Playing`, and `doraIndicators`, `furiten`, `honba`, `tableStakes` and `shownKongs` of a
    /// seat only under rules that have them, so that the bytes of other rules stay. `furiten` is the viewing seat's alone, while the
    /// hand is played: whether another seat is in it is never told.
    void WriteTableState(JsonWriter& writer, const StateJsonContext& context, const TableView& view);

}  // namespace BECore::Mahjong
