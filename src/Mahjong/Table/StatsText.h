#pragma once

#include <Mahjong/Save/PlayerStats.h>
#include <Mahjong/Table/OnlineRatingState.h>
#include <Mahjong/Table/Words.h>

namespace BECore::Mahjong {

    /**
     * The screen `Statistics` (the node `Stats`) as plain data: what it is turned to and the page that shows. No scene: the component only
     * puts the page into variables. Every word is a key `stats.*` of `config/UIStrings.xml`; a number stands in a column of its own or
     * after a colon, so no sentence needs a plural form.
     *
     * The pages are one list: the matches, the hands and the best hand of the filter's rules, then the recent matches of all rules. All of
     * them are of the one source the screen is turned to: the device's numbers and the online ones are never added up. The online list
     * starts with one page more, the player's rating, which is the server's: it is of no rules, and erasing does not touch it.
     */

    /// The rows a page holds: what a canvas of 320 units has room for; the scene file has exactly that many.
    inline constexpr int kStatsRows = 6;
    /// A recent match is its date and rules, then its points, then the computers' levels with its place beside them. The first two rows have
    /// no value: nothing fits beside either on the narrowest canvas.
    inline constexpr int kStatsRowsPerMatch = 3;
    inline constexpr int kStatsMatchesPerPage = kStatsRows / kStatsRowsPerMatch;

    /// In the order of the pages; the device's list has no `Rating`.
    CORE_ENUM(StatsSection, uint8_t, Rating, Matches, Hands, BestHand, Recent)

    /// The rating of the signed-in player as the page `Rating` shows it. The numbers are read in `Rated` only.
    struct StatsRating {
        OnlineRatingState state = OnlineRatingState::Idle;
        int rating = 0;
        /// The rated matches
        int matches = 0;
        /// What the last rated match did to the rating
        int lastChange = 0;
    };

    /// What the screen is turned to. The numbers are handed to each command, since they are the game's and may be erased meanwhile.
    class StatsScreen {
    public:
        [[nodiscard]] StatsSource Source() const noexcept {
            return _source;
        }
        /// The rules whose numbers the first three sections show; empty: all together.
        [[nodiscard]] StringView Filter() const noexcept {
            return StringView(_filter.c_str(), _filter.size());
        }
        /// From 0 over the whole list of pages.
        [[nodiscard]] int Page() const noexcept {
            return _page;
        }
        [[nodiscard]] bool IsConfirmingReset() const noexcept {
            return _confirmingReset;
        }
        /// Whether the page is `Rating`, whose numbers are asked of a server.
        [[nodiscard]] bool ShowsRating() const noexcept {
            return _source == StatsSource::Online && _page == 0;
        }
        /// Moves with every change of the four above.
        [[nodiscard]] uint64_t Version() const noexcept {
            return _version;
        }

        /// The first page of all rules of @p source and no question: how the screen opens, and what erasing the numbers leaves.
        void Restart(StatsSource source = StatsSource::Device);
        /// Turns to the other source: all rules, the first page from the first and else the page of the same section, or the last one.
        /// Nothing under the question.
        void ToggleSource(const MahjongStatsSave& stats);
        /// @p step filters further in `StatsFilters`, round its ends. Nothing under the question and on a page the filter says nothing of.
        void StepFilter(const MahjongStatsSave& stats, int step);
        /// @p step pages further, stopping at the first and the last. Nothing under the question.
        void StepPage(const MahjongStatsSave& stats, int step);
        /// Puts the question of erasing the numbers up; nothing when there is nothing to erase, and on `Rating`.
        void AskReset(const MahjongStatsSave& stats);
        /// Takes the question down, which is one step of Escape or Back. False when none was up: the screen is to close.
        bool CancelReset();

    private:
        StatsSource _source = StatsSource::Device;
        String _filter;
        int _page = 0;
        bool _confirmingReset = false;
        uint64_t _version = 0;
    };

    struct StatsRow {
        String caption;
        /// Empty: the caption has the whole row
        String value;
    };

    /// One page in the current language.
    struct StatsPage {
        StatsSection section = StatsSection::Matches;
        String title;
        /// The name of the source the page counts
        String source;
        /// The name of the rules the page counts
        String filter;
        /// Whether another filter can be chosen here
        bool canFilter = false;
        /// At most `kStatsRows`
        Vector<StatsRow> rows;
        /// The sentence of a page that has nothing to count, then without rows
        String note;
        /// How the rating counts, under the rows of a rating that has numbers
        String scale;
        /// The best hand, at most `kMaxWinningTiles`
        Vector<Tile> tiles;
        String pager;
        bool hasPrevious = false;
        bool hasNext = false;
        /// There is something to erase, in either source; never on `Rating`
        bool canReset = false;
        bool confirmingReset = false;
    };

    /// Whether either source holds anything: what erasing erases.
    [[nodiscard]] bool HasStats(const MahjongStatsSave& stats) noexcept;

    /// What the filter steps through: all rules (the empty name), then the rules that have numbers in @p source, the offered presets in
    /// their order and then any other.
    [[nodiscard]] Vector<String> StatsFilters(const MahjongStatsSave& stats, StatsSource source);

    /// How many pages @p source has: one per section of its list, and as many of the recent matches as they need.
    [[nodiscard]] int StatsPageCount(const MahjongStatsSave& stats, StatsSource source) noexcept;

    /// The page @p screen is turned to; a page past the end is the last one, and a filter with no numbers is that of all rules. @p rating
    /// is read on the page `Rating` only.
    [[nodiscard]] StatsPage FormatStatsPage(const UIStrings& strings, const MahjongStatsSave& stats, const StatsScreen& screen, const StatsRating& rating);

}  // namespace BECore::Mahjong
