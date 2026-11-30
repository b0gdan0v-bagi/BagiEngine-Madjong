#pragma once

#if BE_WITH_EDITOR

#include <BECore/Control/ControlTypes.h>
#include <BECore/Reflection/ReflectionMarkers.h>
#include <Mahjong/Game/Seats.h>
#include <Widgets/PanelAssets/IPanelModel.h>

namespace BECore::Mahjong {

    class MahjongGame;

    /// The commands of the debug panel's buttons, as its asset writes them.
    namespace MahjongDebugCommands {
        inline constexpr StringView kDeal = "mahjongDebug.deal";
        inline constexpr StringView kHand = "mahjongDebug.hand";
        inline constexpr StringView kFinishHand = "mahjongDebug.finishHand";
        inline constexpr StringView kNextHand = "mahjongDebug.nextHand";
        inline constexpr StringView kFinishMatch = "mahjongDebug.finishMatch";
        /// The argument is the seat.
        inline constexpr StringView kToggleSeat = "mahjongDebug.toggleSeat";
    }  // namespace MahjongDebugCommands

    /// Whether `id` is one of `MahjongDebugCommands`.
    [[nodiscard]] bool IsMahjongDebugCommand(StringView id);

    /// A seat of the match as the panel lists it. Nothing of its tiles.
    struct MahjongDebugSeatRow {
        BE_CLASS(MahjongDebugSeatRow)

        BE_REFLECT_FIELD uint32_t seat = 0;
        BE_REFLECT_FIELD String wind;
        BE_REFLECT_FIELD String kind;
        BE_REFLECT_FIELD int32_t score = 0;
    };

    /// What the debug panel's asset binds to: the local match (empty while `available` is false), what the person typed and the answer
    /// to the last cheat.
    struct MahjongDebugPanelView {
        BE_CLASS(MahjongDebugPanelView)

        /// A local match to show and to cheat on: there is a game, it is in no online room and a match has begun
        BE_REFLECT_FIELD bool available = false;
        BE_REFLECT_FIELD uint64_t version = 0;
        BE_REFLECT_FIELD uint32_t seed = 0;
        BE_REFLECT_FIELD String phase;
        BE_REFLECT_FIELD String hand;
        BE_REFLECT_FIELD String actor;
        BE_REFLECT_FIELD Vector<MahjongDebugSeatRow> seats;

        /// The tiles of `deal`, in notation
        BE_REFLECT_FIELD String tiles;
        /// The tiles drawn after the deal; empty: none named
        BE_REFLECT_FIELD String draws;
        /// The seat `deal` gives the tiles to; `kNoSeat`: the first person
        BE_REFLECT_FIELD int32_t dealSeat = kNoSeat;
        /// The hand `Go to hand` deals, from 1
        BE_REFLECT_FIELD int32_t handNumber = 1;
        /// The seed of `deal` and of `Go to hand`; empty: the match's
        BE_REFLECT_FIELD String wallSeed;

        /// The answer to the last cheat; `failed`: it is a refusal
        BE_REFLECT_FIELD String status;
        BE_REFLECT_FIELD bool failed = false;
    };

    /**
     * @brief The model of the debug panel (`Editor/CLAUDE.md`): the local match as a reflected view, and the cheats run from the view's
     *        own fields through `MahjongEditorCheats`. No ImGui. Main thread only.
     */
    class MahjongDebugPanelModel : public IPanelModel {
        BE_CLASS(MahjongDebugPanelModel)
    public:
        MahjongDebugPanelModel() = default;

        [[nodiscard]] TypedRef GetObject() override;
        /// Makes the view again only when the match, the room or the game moved, so a steady frame allocates nothing.
        void Update() override;
        bool RunCommand(StringView id, StringView argument) override;

        /// The game to show and to cheat on, null for none. It has to outlive the model.
        void SetGame(MahjongGame* game);

        [[nodiscard]] MahjongDebugPanelView& GetView() {
            return _view;
        }
        /// How often the view was made.
        [[nodiscard]] uint32_t RebuildCount() const {
            return _rebuilds;
        }

    private:
        /// What the view was made from.
        struct Shown {
            const MahjongGame* game = nullptr;
            uint64_t version = 0;
            uint64_t starts = 0;
            bool online = false;

            bool operator==(const Shown&) const = default;
        };

        void RebuildView();
        /// The cheat of a button that takes no argument.
        [[nodiscard]] std::expected<void, ControlError> RunCheat(StringView id);
        [[nodiscard]] std::expected<void, ControlError> Deal();
        [[nodiscard]] std::expected<void, ControlError> GoToHand();
        /// Nothing for an argument that is no seat.
        void ToggleSeat(StringView argument);
        void Report(const std::expected<void, ControlError>& done);

        MahjongGame* _game = nullptr;
        MahjongDebugPanelView _view;
        Shown _shown;
        uint32_t _rebuilds = 0;
    };

}  // namespace BECore::Mahjong

#endif  // BE_WITH_EDITOR
