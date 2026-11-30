#include "MahjongDebugPanelModel.h"

#if BE_WITH_EDITOR

#include <Generated/MahjongDebugPanelModel.gen.hpp>
#include <Mahjong/Editor/MahjongEditorCheats.h>
#include <Mahjong/MahjongGame.h>

namespace BECore::Mahjong {

    namespace {

        constexpr StringView kDoneStatus = "Done";

        /// The seed a person typed, none for an empty field.
        std::expected<Optional<uint32_t>, ControlError> ParseSeed(StringView text) {
            if (text.empty()) {
                return Optional<uint32_t>();
            }
            const Optional<uint32_t> seed = StringUtils::ParseNumber<uint32_t>(text);
            if (!seed) {
                return InvalidParams("'seed' has to be an integer from 0 to 4294967295, or empty");
            }
            return seed;
        }

    }  // namespace

    bool IsMahjongDebugCommand(StringView id) {
        using namespace MahjongDebugCommands;
        return id == kDeal || id == kHand || id == kFinishHand || id == kNextHand || id == kFinishMatch || id == kToggleSeat;
    }

    TypedRef MahjongDebugPanelModel::GetObject() {
        return TypedRef::Of(_view);
    }

    void MahjongDebugPanelModel::SetGame(MahjongGame* game) {
        _game = game;
        Update();
    }

    void MahjongDebugPanelModel::Update() {
        Shown now;
        if (_game != nullptr) {
            const TableSession& session = _game->GetLocalSession();
            now = Shown{_game, session.Version(), session.StartCount(), _game->IsOnlineTable()};
        }
        if (_rebuilds != 0 && now == _shown) {
            return;
        }
        _shown = now;
        RebuildView();
    }

    bool MahjongDebugPanelModel::RunCommand(StringView id, StringView argument) {
        if (!IsMahjongDebugCommand(id)) {
            return false;
        }
        if (_game != nullptr) {
            if (id == MahjongDebugCommands::kToggleSeat) {
                ToggleSeat(argument);
            } else {
                Report(RunCheat(id));
            }
        }
        Update();
        return true;
    }

    std::expected<void, ControlError> MahjongDebugPanelModel::RunCheat(StringView id) {
        if (id == MahjongDebugCommands::kDeal) {
            return Deal();
        }
        if (id == MahjongDebugCommands::kHand) {
            return GoToHand();
        }
        if (id == MahjongDebugCommands::kFinishHand) {
            return CheatFinishHand(*_game);
        }
        if (id == MahjongDebugCommands::kNextHand) {
            return CheatNextHand(*_game);
        }
        return CheatFinishMatch(*_game);
    }

    std::expected<void, ControlError> MahjongDebugPanelModel::Deal() {
        std::expected<Vector<Tile>, ControlError> tiles = ParseCheatTiles("hand", _view.tiles);
        if (!tiles) {
            return std::unexpected(tiles.error());
        }
        std::expected<Vector<Tile>, ControlError> draws = ParseCheatTiles("draws", _view.draws);
        if (!draws) {
            return std::unexpected(draws.error());
        }
        const std::expected<Optional<uint32_t>, ControlError> seed = ParseSeed(_view.wallSeed);
        if (!seed) {
            return std::unexpected(seed.error());
        }
        DealCheat deal{.hand = std::move(*tiles), .seat = {}, .draws = std::move(*draws), .seed = *seed};
        if (_view.dealSeat != kNoSeat) {
            deal.seat = _view.dealSeat;
        }
        return CheatDeal(*_game, deal);
    }

    std::expected<void, ControlError> MahjongDebugPanelModel::GoToHand() {
        const std::expected<Optional<uint32_t>, ControlError> seed = ParseSeed(_view.wallSeed);
        if (!seed) {
            return std::unexpected(seed.error());
        }
        return CheatHand(*_game, _view.handNumber, *seed);
    }

    void MahjongDebugPanelModel::ToggleSeat(StringView argument) {
        const Optional<Seat> seat = StringUtils::ParseNumber<Seat>(argument);
        if (!seat || !IsSeat(*seat)) {
            return;
        }
        const SeatKind other = _game->GetLocalSession().KindOf(*seat) == SeatKind::Person ? SeatKind::Computer : SeatKind::Person;
        Report(CheatSeatKind(*_game, *seat, other));
    }

    void MahjongDebugPanelModel::Report(const std::expected<void, ControlError>& done) {
        _view.failed = !done;
        _view.status = done ? String(kDoneStatus) : done.error().message;
    }

    void MahjongDebugPanelModel::RebuildView() {
        ++_rebuilds;
        _view.available = _game != nullptr && !_game->IsOnlineTable() && _game->GetLocalMatch().GetPhase() != MatchPhase::NotStarted;
        if (!_view.available) {
            _view.version = 0;
            _view.seed = 0;
            _view.phase.clear();
            _view.hand.clear();
            _view.actor.clear();
            _view.seats.clear();
            return;
        }
        const Match& match = _game->GetLocalMatch();
        const TableSession& session = _game->GetLocalSession();
        const auto kindOf = [&session](Seat seat) { return NameOf(kSeatKindNames, session.KindOf(seat), {}); };
        _view.version = session.Version();
        _view.seed = session.Seed();
        _view.phase = String(PhaseName(session.GetPhase()));
        // A finished match has counted every hand and shows its last one
        _view.hand = Format("{} of {}", eastl::min(match.HandsPlayed() + 1, match.HandsTotal()), match.HandsTotal());
        const Seat actor = session.Actor();
        _view.actor = IsSeat(actor) ? Format("seat {} ({})", actor, kindOf(actor)) : String("nobody");

        const SeatWinds winds = match.Winds();
        _view.seats.resize(kSeatCount);
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            MahjongDebugSeatRow& row = _view.seats[static_cast<size_t>(seat)];
            row.seat = static_cast<uint32_t>(seat);
            row.wind = String(EnumUtils<Wind>::ToString(winds[static_cast<size_t>(seat)]));
            row.kind = String(kindOf(seat));
            row.score = match.Scores()[static_cast<size_t>(seat)];
        }
    }

}  // namespace BECore::Mahjong

#endif  // BE_WITH_EDITOR
