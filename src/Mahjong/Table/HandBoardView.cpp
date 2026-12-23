#include "HandBoardView.h"

#include <EASTL/algorithm.h>
#include <EASTL/array.h>

namespace BECore::Mahjong {

    namespace {

        /// The first key of a face-down tile: past every key of a face-up one
        constexpr uint32_t kFaceDownKeys = 1 + kTileIdCount * kCopiesPerTile;

        /// The names of the view states of the item prefab (`config/nodes/MahjongHandTile.xml`)
        struct States {
            static constexpr auto drawn = "drawn"_intern;
            static constexpr auto chow = "chow"_intern;
            static constexpr auto advised = "advised"_intern;
            static constexpr auto keeps = "keeps"_intern;
            static constexpr auto windSeat = "windSeat"_intern;
            static constexpr auto windRound = "windRound"_intern;
            static constexpr auto windBoth = "windBoth"_intern;
            static constexpr auto veil = "veil"_intern;
        };

        /// The most states one tile can be in: one wind of the three
        constexpr size_t kMaxStates = 6;

        /// The face of a tile for `ItemFaceComponent`, whose prefix is `kSpritePrefix`; interned once
        PoolString FaceOf(Tile tile) {
            static const Array<PoolString, kTileIdCount> faces = [] {
                Array<PoolString, kTileIdCount> made;
                for (uint8_t id = 0; id < kTileIdCount; ++id) {
                    made[id] = PoolString::Intern(ToString(Tile(id)));
                }
                return made;
            }();
            static const Array<PoolString, kSuitCount> redFives = [] {
                Array<PoolString, kSuitCount> made;
                for (size_t suit = 0; suit < made.size(); ++suit) {
                    made[suit] = PoolString::Intern(ToString(Tile::RedFive(static_cast<TileSuit>(suit + 1))));
                }
                return made;
            }();
            if (tile.IsRed()) {
                return redFives[SuitIndex(tile.Suit())];
            }
            return tile.IsValid() ? faces[tile.Id()] : PoolString{};
        }

        PoolString BackFaceOf(const TileBackSet& backs) {
            static const Array<PoolString, kTileBackSetCount> faces = [] {
                Array<PoolString, kTileBackSetCount> made;
                for (int i = 0; i < kTileBackSetCount; ++i) {
                    const String sprite = BackSpriteName(kTileBackSets[i]);
                    made[i] = PoolString::Intern(StringView(sprite).substr(StringView(kSpritePrefix).size()));
                }
                return made;
            }();
            return faces[&backs - kTileBackSets];
        }

        /// The states of the marks, written into @p states; returns how many
        size_t StatesOf(const HandTileMarks& marks, Array<PoolString, kMaxStates>& states) {
            size_t count = 0;
            const auto add = [&](bool on, PoolString name) {
                if (on) {
                    states[count++] = name;
                }
            };
            add(marks.drawn, States::drawn);
            add(marks.chow, States::chow);
            add(marks.keepsWaiting, States::keeps);
            add(marks.wind == WindMark::Seat, States::windSeat);
            add(marks.wind == WindMark::Round, States::windRound);
            add(marks.wind == WindMark::Both, States::windBoth);
            add(marks.advised, States::advised);
            add(marks.veiled, States::veil);
            return count;
        }

        template <typename T>
        bool Assign(T& target, const T& value) {
            if (target == value) {
                return false;
            }
            target = value;
            return true;
        }

    }  // namespace

    uint32_t HandTileKey(Span<const Tile> concealed, int index, bool faceUp) {
        if (!faceUp) {
            return kFaceDownKeys + static_cast<uint32_t>(index);
        }
        const Tile tile = concealed[static_cast<size_t>(index)];
        const auto copy = eastl::count_if(concealed.begin(), concealed.begin() + index, [tile](Tile held) { return SameKind(held, tile); });
        return 1 + static_cast<uint32_t>(tile.Id()) * kCopiesPerTile + static_cast<uint32_t>(copy);
    }

    bool WriteHandBoardView(const HandBoardInput& hand, BoardView& view) {
        bool changed = view.items.size() != hand.concealed.size();
        view.items.resize(hand.concealed.size());
        for (size_t i = 0; i < hand.concealed.size(); ++i) {
            BoardViewItem& item = view.items[i];
            const HandTileMarks marks = i < hand.marks.size() ? hand.marks[i] : HandTileMarks{};
            changed |= Assign(item.key, HandTileKey(hand.concealed, static_cast<int>(i), hand.faceUp));
            changed |= Assign(item.zone, marks.raised ? PoolString(HandBoardZones::raised) : PoolString(HandBoardZones::hand));
            changed |= Assign(item.index, marks.raised ? 0 : static_cast<int32_t>(i));
            changed |= Assign(item.face, hand.faceUp ? FaceOf(hand.concealed[i]) : BackFaceOf(*hand.backs));
            Array<PoolString, kMaxStates> states;
            const size_t count = StatesOf(marks, states);
            if (item.states.size() != count || !eastl::equal(item.states.begin(), item.states.end(), states.begin())) {
                item.states.assign(states.begin(), states.begin() + count);
                changed = true;
            }
        }
        return changed;
    }

}  // namespace BECore::Mahjong
