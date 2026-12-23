#include "MahjongTableModel.h"

#include <BECore/GameManager/CoreManager.h>
#include <BECore/Profiler/Profiler.h>
#include <BECore/UI/UIThemes.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/Table/AnimationSpeed.h>
#include <Mahjong/Table/CallingMarks.h>
#include <Mahjong/Table/SeatPlates.h>
#include <Mahjong/Table/TableBursts.h>
#include <Mahjong/Table/TileAtlas.h>
#include <Mahjong/Table/TileHover.h>
#include <Mahjong/Table/WindMarks.h>

namespace BECore::Mahjong {

    namespace {

        /// The entry of the pile that is the last move (a discard nobody has claimed yet); -1 when the last move is something else.
        int LastDiscardEntry(const HandModel& hand) {
            if (hand.Moves().empty() || hand.Discards().empty()) {
                return -1;
            }
            // A discard that took a win left the pile: the entry at the end is an earlier one, even when it has the same seat and tile
            if (hand.Result() && hand.Result()->source == WinSource::Discard) {
                return -1;
            }
            const HandMove& move = hand.Moves().back();
            const DiscardEntry& last = hand.Discards().back();
            if (move.kind != MoveKind::Discard || last.seat != move.seat || last.tile != move.tile) {
                return -1;
            }
            return static_cast<int>(hand.Discards().size()) - 1;
        }

        /// Whether two layouts are of one view, between whose frames a tile can fly
        bool SameView(const TableLayout& a, const TableLayout& b) {
            return a.viewer == b.viewer && a.shape == b.shape && a.viewWidth == b.viewWidth && a.viewHeight == b.viewHeight && a.profile == b.profile;
        }

        /// The entries of the pile the table marks; -1 for none
        struct PileMarks {
            int pending = -1;  // the discard the viewer may claim
            int last = -1;     // the discard that was the last move
        };

        PileMarks PileMarksOf(const TableSession& session, const HandModel& hand) {
            PileMarks marks;
            marks.last = LastDiscardEntry(hand);
            // Only the viewer who is asked sees the frame: a window that only computers may claim in shows nothing
            const Seat asked = FacesOf(session).seat;
            if (session.GetPhase() == SessionPhase::Playing && hand.GetPhase() == Phase::Claim && !hand.Discards().empty() && IsSeat(asked) && hand.AwaitsClaim(asked)) {
                marks.pending = static_cast<int>(hand.Discards().size()) - 1;
            }
            return marks;
        }

        /// What the flights need besides the layout (`TableSnapshot`): the face-up hands, the pile, the open sets, the wall and the tile just
        /// drawn (for an opponent only that there was one, never which: its slot is the last of its backs).
        void FillSnapshot(TableSnapshot& snapshot, const HandModel& hand, const Faces& faces) {
            BE_PROFILE_SCOPE("MahjongTable::FillSnapshot");
            for (const DiscardEntry& entry : hand.Discards()) {
                snapshot.pile.push_back(entry.tile);
            }
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                snapshot.melds[seat] = hand.GetHand(seat).melds;
                if (faces.Shows(seat)) {
                    snapshot.openHand[seat] = hand.GetHand(seat).concealed;
                }
                if (snapshot.drawSeat == kNoSeat && hand.DrawnTile(seat).IsValid()) {
                    snapshot.drawSeat = seat;
                    snapshot.drawIndex = faces.Shows(seat) ? DrawnIndexOf(hand, seat) : static_cast<int>(hand.GetHand(seat).concealed.size()) - 1;
                }
            }
            snapshot.wallRemaining = static_cast<int>(hand.GetWall().Remaining());
            // A mahjong on a discard: the winning tile joined the winner's concealed tiles, the last copy of it is the one that flew in
            if (IsWonOnDiscard(hand)) {
                snapshot.winSeat = hand.Result()->winner;
                snapshot.winIndex = WinningTileIndex(hand);
            }
        }

        /// The input of the layout of `hand` for `viewer`, written over `input` so that its lists keep their capacity.
        void FillInput(TableInput& input, const HandModel& hand, Seat viewer) {
            BE_PROFILE_SCOPE("MahjongTable::FillInput");
            input.viewer = viewer;
            input.profile = TableProfile{};
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const PlayerHand& held = hand.GetHand(seat);
                input.concealedCount[seat] = static_cast<int>(held.concealed.size());
                input.melds[seat] = held.melds;
                input.bonusCount[seat] = static_cast<int>(held.bonus.size());
            }
            input.discardSeats.clear();
            for (const DiscardEntry& entry : hand.Discards()) {
                input.discardSeats.push_back(entry.seat);
            }
            input.wallRemaining = static_cast<int>(hand.GetWall().Remaining());
            input.indicatorRows = IndicatorRowsOf(hand);
        }

        /// `snapshot` emptied for the next table with the capacity of its lists kept.
        void ClearSnapshot(TableSnapshot& snapshot) {
            TableSnapshot cleared;
            cleared.layout.slots = eastl::move(snapshot.layout.slots);
            cleared.layout.slots.clear();
            cleared.layout.zones.freeRegions = eastl::move(snapshot.layout.zones.freeRegions);
            cleared.layout.zones.freeRegions.clear();
            cleared.pile = eastl::move(snapshot.pile);
            cleared.pile.clear();
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                cleared.melds[seat] = eastl::move(snapshot.melds[seat]);
                cleared.melds[seat].clear();
                cleared.openHand[seat] = eastl::move(snapshot.openHand[seat]);
                cleared.openHand[seat].clear();
            }
            snapshot = eastl::move(cleared);
        }

    }  // namespace

    void MahjongTableModel::ClearBoard() {
        _tableBoard.Clear();
        DropUngivenFlights();
    }

    void MahjongTableModel::BeginDraw() {
        eastl::swap(_previous, _shown);
        ClearSnapshot(_shown);
        _drawnLook = ViewerHandLook{};
    }

    MahjongTableModel::NewMoves MahjongTableModel::FollowMoves(const MahjongGame& game) {
        BE_PROFILE_SCOPE("MahjongTable::FollowMoves");
        const size_t moves = game.GetMatch().Hand().Moves().size();
        const SeenHand now = SeenHandOf(game);
        const bool restarted = now != _seenHand || moves < _movesSeen;
        const NewMoves news{restarted, restarted ? moves : _movesSeen};
        _seenHand = now;
        _movesSeen = moves;
        return news;
    }

    void MahjongTableModel::Fill(TableSnapshot& snapshot, const MahjongGame& game, const TableLayoutSpec& spec, const TableProfile& profile, float viewWidth, float viewHeight) {
        const TableSession& session = game.GetSession();
        const HandModel& hand = game.GetMatch().Hand();
        FillInput(_input, hand, BottomSeat(session));
        _input.profile = profile;
        RebuildTableLayout(snapshot.layout, _input, spec, viewWidth, viewHeight);
        FillSnapshot(snapshot, hand, FacesOf(session));
    }

    void MahjongTableModel::Lay(const MahjongGame& game, const TableLayoutSpec& spec, const TableProfile& profile, float viewWidth, float viewHeight) {
        Fill(_shown, game, spec, profile, viewWidth, viewHeight);
    }

    bool MahjongTableModel::MayFly(const TableSnapshot& before, const HandModel& hand, size_t movesSeen) {
        return hand.Moves().size() > movesSeen || static_cast<int>(hand.GetWall().Remaining()) < before.wallRemaining || (IsWonOnDiscard(hand) && before.winSeat == kNoSeat);
    }

    bool MahjongTableModel::PlanBatch(const MahjongGame& game, const NewMoves& news) {
        BE_PROFILE_SCOPE("MahjongTable::PlanBatch");
        const HandModel& hand = game.GetMatch().Hand();
        // Without a board nothing flies
        if (news.restarted || !_tableBoard.Found() || !SameView(_previous.layout, _shown.layout) || _flightSeconds <= 0.0f) {
            DropUngivenFlights();
            return false;
        }
        // The common frame: no move since the last draw, no tile drawn from the wall and no win
        if (!MayFly(_previous, hand, news.first)) {
            return true;
        }
        const Vector<HandMove>& moves = hand.Moves();
        // The update before this draw may have given the board this very table, and its items are on their way already
        const bool taken = _givenHand == _seenHand && !MayFly(_given, hand, _givenMoves);
        if (Vector<TileFlight> batch = taken ? Vector<TileFlight>{} : PlanFlights(_previous, _shown, {moves.data() + news.first, moves.size() - news.first}); !batch.empty()) {
            _ungivenFlights = eastl::move(batch);
        }
        return true;
    }

    bool MahjongTableModel::FliesTo(SlotRole role, Seat seat, int index) const {
        if (eastl::any_of(_ungivenFlights.begin(), _ungivenFlights.end(), [&](const TileFlight& flight) { return flight.key.role == role && flight.key.seat == seat && flight.key.index == index; })) {
            return true;
        }
        // Every tile of a meld
        return eastl::any_of(_given.layout.slots.begin(), _given.layout.slots.end(),
                             [&](const TileSlot& slot) { return slot.role == role && slot.seat == seat && slot.index == index && _tableBoard.IsMoving(_given.layout, SlotKey::Of(slot)); });
    }

    const TileSlot* MahjongTableModel::HoveredSlot() const {
        const Optional<TableBoardSlot> marked = _tableBoard.HoveredSlot();
        const TileSlot* slot = marked ? TableSlotAt(_shown.layout, marked->zone, marked->index) : nullptr;
        if (slot == nullptr || eastl::any_of(_ungivenFlights.begin(), _ungivenFlights.end(), [&](const TileFlight& flight) { return flight.key.Matches(*slot); })) {
            return nullptr;
        }
        return slot;
    }

    ViewerHandLook MahjongTableModel::LookAtViewerHand(const MahjongGame& game, const TableChoices& choices) {
        BE_PROFILE_SCOPE("MahjongTable::LookAtViewerHand");
        ViewerHandLook look;
        const TableSession& session = game.GetSession();
        const HandModel& hand = game.GetMatch().Hand();
        const Faces faces = FacesOf(session);
        const Seat bottom = BottomSeat(session);
        if (!IsSeat(bottom)) {
            return look;
        }
        look.faceUp = faces.Shows(bottom);
        const bool own = faces.seat == bottom;
        const Vector<Tile>& concealed = hand.GetHand(bottom).concealed;

        // The two tiles an offered chow takes are framed only in a face-up hand of the person to act (so not under the cover)
        Array<int, 2> chowIndex{-1, -1};
        const bool acts = own && PersonActs(game) && session.Actor() == bottom;
        if (acts) {
            look.chowTakes = ChowTilesTaken(choices.buttons, hand.PendingTile(), choices.hoveredButton);
            for (int k = 0; k < look.chowTakes.count; ++k) {
                for (size_t i = 0; i < concealed.size(); ++i) {
                    // By face: of a red five and a plain one the chow takes the one its button shows
                    if (concealed[i] == look.chowTakes.tiles[static_cast<size_t>(k)]) {
                        chowIndex[static_cast<size_t>(k)] = static_cast<int>(i);
                        break;  // one copy of each tile of the sequence
                    }
                }
            }
        }
        // The selected tile is the viewer's own and drawn raised, in a face-up hand
        if (choices.selected && acts) {
            look.selected = choices.selected;
        }
        // The drawn tile is tinted only in a face-up hand: under the cover and for a spectator nothing marks it
        const int drawnIndex = session.GetPhase() == SessionPhase::Playing && own ? DrawnIndexOf(hand, bottom) : -1;
        // The computer's tile, framed once the position of the practice is answered and not a frame before
        const Tile advised = game.IsPracticeOpen() && game.GetPractice().Answered() ? game.GetPractice().Current()->explained.Action().tile : Tile{};

        // The keeps-waiting bars, not tied to the hints switch: only on the viewer's own turn in a face-up hand, the guard before the
        // view because the view allocates
        Array<bool, kTileIdCount> keepsWaiting{};
        if (session.GetPhase() == SessionPhase::Playing && own && hand.GetPhase() == Phase::Discard && hand.CurrentSeat() == bottom && hand.GetHand(bottom).callingDeclared) {
            // The bars are worked out again only when the session moved
            const TableAnswerKey key{&game, &session, session.Version(), session.StartCount(), bottom};
            if (_keepsKey != key) {
                // In a room `legal` is the server's list (a display hand lists nothing): it says what may be discarded
                _keeps = KeepsWaitingDiscards(game.ViewerTableView(bottom));
                _keepsKey = key;
            }
            keepsWaiting = _keeps;
        } else {
            _keepsKey.reset();
        }

        // The wind marks follow the viewer: under the cover and for a spectator nothing marks them, and the winds are read only then
        const bool windMarks = session.GetPhase() == SessionPhase::Playing && own;
        if (windMarks) {
            const TableAnswerKey key{&game, &session, session.Version(), session.StartCount(), bottom};
            if (_windKey != key) {
                _windDoubles = WindDoublesOf(hand.GetSettings().rules, hand.SeatWind(bottom), hand.RoundWind());
                _windKey = key;
            }
        }

        if (!look.faceUp) {
            return look;  // a back says nothing about its tile
        }
        for (size_t i = 0; i < concealed.size() && i < look.marks.size(); ++i) {
            const Tile tile = concealed[i];
            HandTileMarks& marks = look.marks[i];
            const int index = static_cast<int>(i);
            marks.drawn = index == drawnIndex;
            marks.chow = index == chowIndex[0] || index == chowIndex[1];
            const bool refused = acts && !choices.listed.empty() && eastl::find(choices.listed.begin(), choices.listed.end(), tile) == choices.listed.end();
            // By face here: the bars go by kind, and a locked hand may throw the red five it drew but not its plain twin
            marks.keepsWaiting = keepsWaiting[tile.Id()] && !refused;
            marks.wind = windMarks ? WindMarkOf(tile, _windDoubles) : WindMark::None;
            marks.advised = advised.IsValid() && tile == advised;
            marks.veiled = refused || (choices.declareNext && bottom == session.Actor() && !choices.declaring[tile.Id()]);
            marks.raised = look.selected == index;
        }
        return look;
    }

    const ViewerHandLook& MahjongTableModel::LookAtDrawnHand(const MahjongGame& game, const TableChoices& choices) {
        _drawnLook = LookAtViewerHand(game, choices);
        return _drawnLook;
    }

    TableBoardInput MahjongTableModel::BoardInputOf(const MahjongGame& game, const TableLayout& layout, const ViewerHandLook& look) {
        const HandModel& hand = game.GetMatch().Hand();
        const PileMarks pile = PileMarksOf(game.GetSession(), hand);
        const TileBackSet& backs = BackSetOf(CoreManager::GetUIThemes().GetTheme().ToStringView());
        TableBoardInput input{.layout = layout, .hand = hand, .marks = {look.marks.data(), look.marks.size()}, .backs = &backs, .pendingDiscard = pile.pending, .lastDiscard = pile.last};
        const Faces faces = FacesOf(game.GetSession());
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            input.faceUp[seat] = faces.Shows(seat);
        }
        return input;
    }

    bool MahjongTableModel::BoardLags(const MahjongGame& game) const {
        return _tableBoard.Found() && !_tableBoard.Shows(BoardInputOf(game, _shown.layout, _drawnLook));
    }

    void MahjongTableModel::Publish(const MahjongGame& game, const TableChoices& choices, const TableLayoutSpec& spec, const TableProfile& profile, float viewWidth, float viewHeight) {
        const HandModel& hand = game.GetMatch().Hand();
        ClearSnapshot(_giving);
        Fill(_giving, game, spec, profile, viewWidth, viewHeight);

        const Vector<HandMove>& moves = hand.Moves();
        const SeenHand now = SeenHandOf(game);
        const bool sameHand = now == _givenHand && moves.size() >= _givenMoves;
        // Planned against the table the board shows, so a batch is given to it once: none into an empty board, across hands or views
        Vector<TileFlight> flights;
        if (sameHand && _tableBoard.HasTiles() && _flightSeconds > 0.0f && SameView(_given.layout, _giving.layout) && MayFly(_given, hand, _givenMoves)) {
            flights = PlanFlights(_given, _giving, {moves.data() + _givenMoves, moves.size() - _givenMoves});
        }
        const ViewerHandLook look = LookAtViewerHand(game, choices);
        TableBoardInput table = BoardInputOf(game, _giving.layout, look);
        table.flights = {flights.data(), flights.size()};
        table.sources = &_given.layout;
        TableBoardMotion motion{.settle = !sameHand};
        // A table that stands holds the board's moves, as it holds its own clocks
        if (_flightSeconds > 0.0f) {
            motion.durationScale = TableIsLive(game) ? ScaledSeconds(_flightSeconds, game.GetAnimationSpeed()) / kTileFlightSeconds : kHeldDurationScale;
        }
        _tableBoard.Publish(table, motion);
        DropUngivenFlights();  // the board has this table now, and whatever the last draw saw fly in it

        eastl::swap(_given, _giving);
        _givenHand = now;
        _givenMoves = moves.size();
    }

}  // namespace BECore::Mahjong
