#pragma once

#include <Mahjong/Components/MahjongTableBoard.h>
#include <Mahjong/Components/MahjongTableState.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Table/ActionButtons.h>
#include <Mahjong/Table/TableLayout.h>
#include <Mahjong/Table/TableLayoutSpec.h>
#include <Mahjong/Table/TileFlights.h>

namespace BECore::Mahjong {

    class MahjongGame;

    /// What the person at the screen has chosen, as the viewer's hand shows it; refers to what its caller holds
    struct TableChoices {
        const ActionButtons& buttons;                ///< what the canvases show
        const Array<bool, kTileIdCount>& declaring;  ///< the tiles whose discard declares
        Span<const Tile> listed;                     ///< the faces the viewer may discard, under rules that refuse some; empty: none is refused
        Optional<int> selected;                      ///< the selected tile, an index of the concealed ones
        Optional<ButtonKind> hoveredButton;          ///< the shown button under the pointer
        bool declareNext = false;                    ///< the next discard declares
    };

    /// What the table shows of the viewer's hand beyond the slots
    struct ViewerHandLook {
        Array<HandTileMarks, kMaxConcealedTiles> marks{};
        ChowTakes chowTakes;
        Optional<int> selected;  // the tile raised
        bool faceUp = false;
    };

    /**
     * @brief The tiles of the table on screen: lays the table out, plans its flights and gives both to the item board. It reads the game
     * and knows of the scene only the board.
     *
     * **Two tables are kept.** The one drawn (`Lay`), which the screen's marks and hit tests are read from, and the one the board was
     * given (`Publish`), as a board takes no view in a draw. A batch of flights is planned against the table the board was given, not
     * the last one drawn, and is given to it once: a draw that sees a move first holds its batch until then.
     *
     * **Flights.** All moves since the table planned against are one batch (`PlanFlights`), whoever made them. A win is no move, so the
     * snapshot carries it. A new hand, match, viewer, shape, view size or layout profile starts with none. A flight is a move of the
     * board's item and carries no face, so nothing is face up that its slot would not show. There is no clock of a flight here: the
     * board's items say what is still on its way.
     */
    class MahjongTableModel {
    public:
        /// What a draw finds new in `Moves()`
        struct NewMoves {
            bool restarted = false;  // another hand, match or game than the one followed: what is on the table is not news
            size_t first = 0;        // the index of the first move not followed before
        };

        /// Takes the board below @p table, once; false while the node lacks it
        bool FindBoard(const SceneNode& table) {
            return _tableBoard.Found() || _tableBoard.Find(table);
        }
        /// Takes the tiles off the board and forgets the batch
        void ClearBoard();

        [[nodiscard]] bool HasTiles() const {
            return _tableBoard.HasTiles();
        }
        void DropHover() {
            _tableBoard.DropHover();
        }
        [[nodiscard]] bool HoldsPress(uint32_t which) const {
            return _tableBoard.HoldsPress(which);
        }

        /// Starts a draw: the table drawn last becomes the one before, and `GetLayout()` and `DrawnLook()` are empty until made again
        void BeginDraw();
        /// Follows `Moves()` of the hand shown; once in a draw that has a match
        NewMoves FollowMoves(const MahjongGame& game);
        /// Whether the hand of `game` is the one `FollowMoves` saw last
        [[nodiscard]] bool Follows(const MahjongGame& game) const {
            return SeenHandOf(game) == _seenHand;
        }
        /// Lays out the drawn table for the viewer
        void Lay(const MahjongGame& game, const TableLayoutSpec& spec, const TableProfile& profile, float viewWidth, float viewHeight);
        /// Plans the flights of the table just laid for the frames until the board is given it. False when this draw starts with no
        /// flight (also with no board), so nothing may wait for a tile to land
        bool PlanBatch(const MahjongGame& game, const NewMoves& news);
        /// The viewer's hand as this draw shows it, kept until the next one
        const ViewerHandLook& LookAtDrawnHand(const MahjongGame& game, const TableChoices& choices);
        /// Whether the board does not show the drawn table yet
        [[nodiscard]] bool BoardLags(const MahjongGame& game) const;

        /// Gives the board the table of `game` as it is now, with the tiles that fly to it. Not in a draw
        void Publish(const MahjongGame& game, const TableChoices& choices, const TableLayoutSpec& spec, const TableProfile& profile, float viewWidth, float viewHeight);

        /// The layout of the last draw in the view units of the scene; empty before the first draw and while nothing is drawn.
        [[nodiscard]] const TableLayout& GetLayout() const noexcept {
            return _shown.layout;
        }
        [[nodiscard]] const ViewerHandLook& DrawnLook() const noexcept {
            return _drawnLook;
        }
        /// The slot of the drawn layout whose tile the board's hover marked; null without one, and for a tile the board has not been
        /// given yet, which does not stand on its slot
        [[nodiscard]] const TileSlot* HoveredSlot() const;

        /// The length of a flight at `Normal` speed (the game's speed scales it); 0 or less plans no flight.
        void SetFlightSeconds(float seconds) noexcept {
            _flightSeconds = seconds;
        }
        [[nodiscard]] float GetFlightSeconds() const noexcept {
            return _flightSeconds;
        }
        /// The tiles in the air now.
        [[nodiscard]] size_t FlightCount() const {
            return _ungivenFlights.size() + _tableBoard.FlyingCount();
        }
        /// Whether a tile in the air is bound for the thing `index` of `seat` in the role `role`: a tile of the hand, any tile of a meld, a
        /// discard by its entry. Until its item on the board has landed, a tile of a hand that closes up included
        [[nodiscard]] bool FliesTo(SlotRole role, Seat seat, int index) const;
        /// Whether a batch waits for the board
        [[nodiscard]] bool HasUngivenFlights() const noexcept {
            return !_ungivenFlights.empty();
        }
        /// Forgets the batch the board has not been given
        void DropUngivenFlights() noexcept {
            _ungivenFlights.clear();
        }

    private:
        /// Writes the layout and the public facts of the hand of `game` into `snapshot`, which is empty
        void Fill(TableSnapshot& snapshot, const MahjongGame& game, const TableLayoutSpec& spec, const TableProfile& profile, float viewWidth, float viewHeight);
        /// `_keeps` and `_windDoubles` are made again only when their keys moved.
        [[nodiscard]] ViewerHandLook LookAtViewerHand(const MahjongGame& game, const TableChoices& choices);
        /// The table of `layout` as the board takes it, with no tile in the air; refers to what it is given
        [[nodiscard]] static TableBoardInput BoardInputOf(const MahjongGame& game, const TableLayout& layout, const ViewerHandLook& look);

        /// Whether a frame of `hand` can have a tile to fly against `before`: a move past the first `movesSeen`, a tile drawn from the wall
        /// or a win on a discard, which is no move
        [[nodiscard]] static bool MayFly(const TableSnapshot& before, const HandModel& hand, size_t movesSeen);

        MahjongTableBoard _tableBoard;
        TableSnapshot _shown;                // the table of the last draw
        TableSnapshot _previous;             // `BeginDraw` swaps the two and empties one, so their lists keep their capacity
        TableInput _input;                   // kept for the capacity of its lists
        ViewerHandLook _drawnLook;           // the viewer's hand as the last draw showed it
        SeenHand _seenHand;                  // the hand the draws follow
        size_t _movesSeen = 0;               // and how many `Moves()` of it they have
        TableSnapshot _given;                // the table the board was given last, what its next batch is planned against,
        TableSnapshot _giving;               // and the one being given: the two trade places, as `_shown` and `_previous` do
        SeenHand _givenHand;                 // the hand of `_given`
        size_t _givenMoves = 0;              // and how many `Moves()` it had made
        Vector<TileFlight> _ungivenFlights;  // the batch a draw saw and the board has not been given yet, to slots of `_shown.layout`
        float _flightSeconds = kTileFlightSeconds;
        Optional<TableAnswerKey> _keepsKey;  // the key `_keeps` was made for; none while the keeps-waiting bars are not asked for
        Array<bool, kTileIdCount> _keeps{};  // `KeepsWaitingDiscards` of the viewer's own turn
        Optional<TableAnswerKey> _windKey;   // the key `_windDoubles` was made for
        WindDoubles _windDoubles;            // what the rules make of the viewer's wind tiles
    };

}  // namespace BECore::Mahjong
