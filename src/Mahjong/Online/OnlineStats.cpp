#include "OnlineStats.h"

#include <Mahjong/Table/ScoreText.h>

namespace BECore::Mahjong {

    namespace {

        /// FNV-1a over the values of a hand, each one byte. Every list goes in with its length, so no two hands feed the same bytes.
        class HandHash {
        public:
            void Add(uint8_t byte) noexcept {
                _hash ^= byte;
                _hash *= StringUtils::kHashPrime;
            }

            void Add(Tile tile) noexcept {
                Add(tile.Id());
            }

            void AddSeat(Seat seat) noexcept {
                Add(static_cast<uint8_t>(seat));
            }

            void AddCount(size_t count) noexcept {
                Add(static_cast<uint8_t>(count));
            }

            void Add(const Vector<Tile>& tiles) noexcept {
                AddCount(tiles.size());
                for (const Tile tile : tiles) {
                    Add(tile);
                }
            }

            void Add(const Meld& meld) noexcept {
                Add(static_cast<uint8_t>(meld.kind));
                Add(static_cast<uint8_t>(meld.concealed));
                Add(meld.first);
                AddSeat(meld.from);
                Add(static_cast<uint8_t>(meld.fromDiscard));
                Add(meld.claimed);
            }

            /// Never the 0 that stands for no hand.
            [[nodiscard]] uint64_t Key() const noexcept {
                return _hash != 0 ? _hash : StringUtils::kHashOffset;
            }

        private:
            uint64_t _hash = StringUtils::kHashOffset;
        };

    }  // namespace

    uint64_t OnlineHandKey(const OnlineTable& table) noexcept {
        if (!table.result) {
            return 0;
        }
        // Not the version, the ready flags, the phase, `handsPlayed`, the scores or the winds of the seats: they differ between two views
        // of one finished hand
        const OnlineResult& result = *table.result;
        HandHash hash;
        hash.AddSeat(table.seat);
        hash.AddCount(table.discards.size());
        for (const DiscardEntry& entry : table.discards) {
            hash.Add(entry.tile);
            hash.AddSeat(entry.seat);
        }
        hash.Add(static_cast<uint8_t>(result.kind));
        hash.AddSeat(result.winner);
        hash.Add(result.winningTile);
        for (const OnlineResultSeat& seat : result.seats) {
            hash.Add(seat.concealed);
            hash.AddCount(seat.melds.size());
            for (const Meld& meld : seat.melds) {
                hash.Add(meld);
            }
            hash.Add(seat.bonus);
        }
        return hash.Key();
    }

    StringView OnlineRulesNameOf(const OnlineTable& table) noexcept {
        return table.rules != nullptr ? table.rules->name.ToStringView() : kClassicRulesName;
    }

    StatsHand OnlineStatsHandOf(const OnlineTable& table) {
        StatsHand hand;
        const Seat person = table.seat;
        if (!table.result || !IsSeat(person)) {
            return hand;
        }
        const OnlineResult& result = *table.result;
        if (result.kind == ResultKind::Drawn) {
            hand.kind = StatsHandKind::Drawn;
        } else if (result.winner == person || result.alsoWon[person]) {
            hand.kind = StatsHandKind::Won;
            const HandResult ended = HandResultOf(result);
            hand.score = table.rules != nullptr ? HandScoreOf(result.scores, table.east, ended, person, table.rules->rules) : result.scores[person];
            hand.doubles = result.breakdowns[static_cast<size_t>(person)].doubles;
            const OnlineResultSeat& own = result.seats[static_cast<size_t>(person)];
            PlayerHand tiles;
            tiles.concealed = own.concealed;
            tiles.melds = own.melds;
            hand.tiles = WinningTilesOf(ended, &tiles, !result.alsoWon[person]);
        } else if (result.from == person && result.source != WinSource::SelfDraw) {
            hand.kind = StatsHandKind::GivenAway;
        }
        return hand;
    }

    StatsMatch OnlineStatsMatchOf(const OnlineTable& table) {
        StatsMatch match;
        match.rules = String(OnlineRulesNameOf(table));
        match.hands = table.handsPlayed;
        match.person = table.seat;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            match.scores[seat] = table.seats[static_cast<size_t>(seat)].score;
        }
        return match;
    }

}  // namespace BECore::Mahjong
