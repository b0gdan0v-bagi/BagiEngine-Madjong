#include <Mahjong/MahjongGame.h>

#if BE_WITH_EDITOR

#include <BECore/Control/ControlParams.h>
#include <BECore/GameManager/CoreManager.h>
#include <Games/GameEditorTools.h>
#include <Mahjong/Editor/MahjongDebugPanel.h>
#include <Mahjong/Editor/MahjongEditorCheats.h>
#include <Mahjong/MahjongOptions.h>

namespace BECore::Mahjong {

    namespace {

        constexpr StringView kParamHand = "hand";
        constexpr StringView kParamSeat = "seat";
        constexpr StringView kParamDraws = "draws";
        constexpr StringView kParamSeed = "seed";
        constexpr StringView kParamNumber = "number";
        constexpr StringView kParamKind = "kind";

        /// The panel's window is `###GamePanel/mahjong/<id>`: a layout keeps it by this id
        constexpr StringView kPanelId = "debug";
        constexpr StringView kPanelTitle = "Mahjong debug";

        /// What a command does with its arguments, whose declared types the engine has checked.
        using CommandBody = std::expected<void, ControlError> (*)(MahjongGame& game, JsonView arguments);

        std::expected<int, ControlError> ReadInt(JsonView arguments, StringView name, int low, int high) {
            const Optional<int64_t> value = GetParamInt(arguments, name);
            if (!value || *value < low || *value > high) {
                return InvalidParams(Format("'{}' has to be an integer from {} to {}", name, low, high));
            }
            return static_cast<int>(*value);
        }

        std::expected<Optional<uint32_t>, ControlError> ReadSeed(JsonView arguments) {
            if (!FindParam(arguments, kParamSeed)) {
                return Optional<uint32_t>();
            }
            const std::expected<uint32_t, ControlError> seed = ReadSeedOption(arguments, 0);
            if (!seed) {
                return std::unexpected(seed.error());
            }
            return Optional<uint32_t>(*seed);
        }

        /// The tiles of the parameter `name`; none when it is absent.
        std::expected<Vector<Tile>, ControlError> ReadTiles(JsonView arguments, StringView name) {
            const Optional<String> text = GetParamString(arguments, name);
            if (!text) {
                return Vector<Tile>();
            }
            return ParseCheatTiles(name, *text);
        }

        std::expected<void, ControlError> RunDeal(MahjongGame& game, JsonView arguments) {
            std::expected<Vector<Tile>, ControlError> hand = ReadTiles(arguments, kParamHand);
            if (!hand) {
                return std::unexpected(hand.error());
            }
            std::expected<Vector<Tile>, ControlError> draws = ReadTiles(arguments, kParamDraws);
            if (!draws) {
                return std::unexpected(draws.error());
            }
            const std::expected<Optional<uint32_t>, ControlError> seed = ReadSeed(arguments);
            if (!seed) {
                return std::unexpected(seed.error());
            }
            DealCheat deal{.hand = std::move(*hand), .seat = {}, .draws = std::move(*draws), .seed = *seed};
            if (FindParam(arguments, kParamSeat)) {
                const std::expected<int, ControlError> seat = ReadInt(arguments, kParamSeat, 0, kSeatCount - 1);
                if (!seat) {
                    return std::unexpected(seat.error());
                }
                deal.seat = *seat;
            }
            return CheatDeal(game, deal);
        }

        std::expected<void, ControlError> RunHand(MahjongGame& game, JsonView arguments) {
            // The bound of every match; the cheat holds the number to the hands of this one
            const std::expected<int, ControlError> number = ReadInt(arguments, kParamNumber, 1, kMaxHandsPerMatch);
            if (!number) {
                return std::unexpected(number.error());
            }
            const std::expected<Optional<uint32_t>, ControlError> seed = ReadSeed(arguments);
            if (!seed) {
                return std::unexpected(seed.error());
            }
            return CheatHand(game, *number, *seed);
        }

        std::expected<void, ControlError> RunSeat(MahjongGame& game, JsonView arguments) {
            const std::expected<int, ControlError> seat = ReadInt(arguments, kParamSeat, 0, kSeatCount - 1);
            if (!seat) {
                return std::unexpected(seat.error());
            }
            const Optional<String> text = GetParamString(arguments, kParamKind);
            const Optional<SeatKind> kind = text ? ValueOf(kSeatKindNames, StringView(*text)) : std::nullopt;
            if (!kind) {
                return InvalidParams(Format("'{}' has to be \"person\" or \"computer\"", kParamKind));
            }
            return CheatSeatKind(game, *seat, *kind);
        }

        /// Registers `command` to run `body`; a command that went through answers what the table is now.
        void AddCheat(GameEditorTools& tools, MahjongGame& game, GameToolCommand command, CommandBody body) {
            command.run = [&game, body](JsonView arguments, JsonWriter& result) -> std::expected<void, ControlError> {
                if (std::expected<void, ControlError> done = body(game, arguments); !done) {
                    return done;
                }
                const TableSession& session = game.GetLocalSession();
                result.BeginObject();
                result.Member("phase", PhaseName(session.GetPhase()));
                result.Member("seed", session.Seed());
                result.Member("version", session.Version());
                result.EndObject();
                return {};
            };
            tools.AddCommand(std::move(command));
        }

    }  // namespace

    void MahjongGame::RegisterEditorTools(GameEditorTools& tools) {
        const GameCommandParam seed{String(kParamSeed), GameCommandParamType::Integer, false, "Of the tiles not named and the next hands; absent: the seed of the match"};

        AddCheat(tools, *this,
                 {.name = "deal",
                  .title = "Deal a hand",
                  .summary = "Deals the current hand again with 13 chosen tiles for one seat, which becomes East",
                  .params = {{String(kParamHand), GameCommandParamType::String, true, "13 tiles, such as \"1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Rd Rd\""},
                             {String(kParamSeat), GameCommandParamType::Integer, false, "0..3; absent: the first person"},
                             {String(kParamDraws), GameCommandParamType::String, false, "The tiles drawn after the deal, in order"},
                             seed}},
                 &RunDeal);
        AddCheat(tools, *this,
                 {.name = "hand",
                  .title = "Go to a hand",
                  .summary = "Deals the hand of a given number, East and the scores kept",
                  .params = {{String(kParamNumber), GameCommandParamType::Integer, true, "From 1 to the hands of the match"}, seed}},
                 &RunHand);
        AddCheat(tools, *this, {.name = "finish_hand", .title = "Finish the hand", .summary = "Plays the hand to its end, the seats of people too"},
                 [](MahjongGame& game, JsonView) { return CheatFinishHand(game); });
        AddCheat(tools, *this, {.name = "next_hand", .title = "Next hand", .summary = "Settles the hand that is over and deals the next one"},
                 [](MahjongGame& game, JsonView) { return CheatNextHand(game); });
        AddCheat(tools, *this, {.name = "finish_match", .title = "Finish the match", .summary = "Plays and settles hands until the match is over"},
                 [](MahjongGame& game, JsonView) { return CheatFinishMatch(game); });
        AddCheat(tools, *this,
                 {.name = "seat",
                  .title = "Switch a seat",
                  .summary = "Gives a seat to a person or to a computer by replaying the recorded match",
                  .params = {{String(kParamSeat), GameCommandParamType::Integer, true, "0..3"}, {String(kParamKind), GameCommandParamType::String, true, "\"person\" or \"computer\""}}},
                 &RunSeat);

        GameToolPanel panel;
        panel.id = String(kPanelId);
        panel.title = String(kPanelTitle);
        panel.draw = [host = MakeUnique<MahjongDebugPanel>(*this, CoreManager::GetConfigManager())] { host->Draw(); };
        tools.AddPanel(std::move(panel));
    }

}  // namespace BECore::Mahjong

#endif  // BE_WITH_EDITOR
