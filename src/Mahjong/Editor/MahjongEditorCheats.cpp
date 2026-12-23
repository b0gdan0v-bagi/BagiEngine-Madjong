#include "MahjongEditorCheats.h"

#if BE_WITH_EDITOR

#include <Apps/IControllableApp.h>
#include <EASTL/algorithm.h>
#include <Mahjong/Game/Deal.h>
#include <Mahjong/Game/TileSet.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/MahjongSetState.h>

namespace BECore::Mahjong {

    namespace {

        /// The most hands `CheatFinishMatch` plays, the drawn ones a match replays included; more is a defect.
        constexpr int kMaxFinishedHands = 16 * kMaxHandsPerMatch;

        std::unexpected<ControlError> NoModel(String message) {
            return std::unexpected(MakeControlError(AppControlErrors::kNoActiveModel, std::move(message)));
        }

        std::unexpected<ControlError> IllegalAction(String message) {
            return std::unexpected(MakeControlError(AppControlErrors::kIllegalAction, std::move(message)));
        }

        /// A session that refused its own computer or its next hand, or a loop with no end.
        std::unexpected<ControlError> Defect(String message) {
            ASSERT(false, "a cheat could not play the match on");
            return std::unexpected(MakeControlError(ControlErrors::kInternalError, std::move(message)));
        }

        std::expected<void, ControlError> RequireMatch(const MahjongGame& game) {
            if (game.IsOnlineTable()) {
                return NoModel("the game is playing in an online room");
            }
            if (game.GetLocalMatch().GetPhase() == MatchPhase::NotStarted) {
                return NoModel("no match has been started");
            }
            return {};
        }

        void ShowTable(MahjongGame& game) {
            game.CloseSetup();
            game.CloseRules();
            game.CloseReview();
        }

        Seat FirstPersonSeat(const TableSession& session) {
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (session.KindOf(seat) == SeatKind::Person) {
                    return seat;
                }
            }
            return 0;
        }

        /**
         * `chosen` (13 tiles, or none) for East, `draws` at the front of the live wall, and every other hand, the loose tiles and the rest
         * of the live wall from the unused tiles of the set in the order of `seed`, the indicators of a wall that has them too; the rest
         * of the dead wall is left to the wall's own padding. A tile the set does not have that often stays in the deal, for
         * `TryBuildFixedWall` to refuse.
         */
        FixedDeal MakeCheatDeal(Seat east, const Vector<Tile>& chosen, const Vector<Tile>& draws, const MahjongSettings& settings, uint32_t seed) {
            Vector<Tile> unused = BuildTileSet(settings.flowers, settings.rules.redFives);
            for (const Vector<Tile>* named : {&chosen, &draws}) {
                for (const Tile tile : *named) {
                    if (const auto found = eastl::find(unused.begin(), unused.end(), tile); found != unused.end()) {
                        unused.erase(found);
                    }
                }
            }
            MahjongRng rng(seed);
            rng.Shuffle(unused);

            size_t next = 0;
            const auto fill = [&unused, &next](Vector<Tile>& tiles, size_t size) {
                while (tiles.size() < size && next < unused.size()) {
                    tiles.push_back(unused[next++]);
                }
            };
            FixedDeal deal;
            deal.east = east;
            deal.hands[static_cast<size_t>(east)] = chosen;
            for (Vector<Tile>& hand : deal.hands) {
                fill(hand, static_cast<size_t>(kDealtTiles));
            }
            const WallShape shape = WallShapeOf(settings.rules);
            fill(deal.loose, shape.reserve);
            deal.live = draws;
            fill(deal.live, static_cast<size_t>(RingSize(StacksPerSide(settings.flowers)) - kSeatCount * kDealtTiles) - shape.reserve - shape.dead);
            if (shape == kDoraWallShape) {
                fill(deal.dora, kMostDoraIndicators);
                fill(deal.ura, kMostDoraIndicators);
            }
            return deal;
        }

        /// The match goes on from `start`, with its own settings, scores, honba and stakes and the session's seats and levels.
        std::expected<void, ControlError> StartPosition(MahjongGame& game, FixedStart start, uint32_t seed) {
            const Match& match = game.GetLocalMatch();
            start.scores = match.Scores();
            start.honba = match.Honba();
            start.tableStakes = match.TableStakes();
            SetStateDeal request;
            request.start = std::move(start);
            request.seed = seed;
            request.seats = game.GetLocalSession().Seats();
            request.levels = game.GetLocalSession().Levels();
            request.settings = game.GetLocalMatch().GetSettings();
            if (std::expected<void, ControlError> started = StartSetState(game, SetStateRequest(std::move(request))); !started) {
                return started;
            }
            ShowTable(game);
            return {};
        }

        /// Plays the hand in progress to its end, a person's seat by a computer player of the default level through the person's way in.
        /// False when the session refuses an action or the hand does not end.
        bool PlayOutHand(MahjongGame& game) {
            TableSession& session = game.GetLocalSession();
            ComputerPlayer standIn(session.Seed());
            for (int step = 0; step < kMaxComputerSteps && session.GetPhase() == SessionPhase::Playing; ++step) {
                if (!session.ActorIsPerson()) {
                    if (!session.StepComputer()) {
                        return false;
                    }
                } else if (!session.PerformPerson(standIn.Choose(MakeTableView(game.GetLocalMatch().Hand(), session.Actor())))) {
                    return false;
                }
            }
            return session.GetPhase() != SessionPhase::Playing;
        }

    }  // namespace

    std::expected<Vector<Tile>, ControlError> ParseCheatTiles(StringView name, StringView text) {
        Optional<Vector<Tile>> tiles = ParseTiles(text);
        if (!tiles) {
            return InvalidParams(Format("'{}' has to be tiles in notation with one space between them, such as \"1p 5s Ew\"", name));
        }
        return std::move(*tiles);
    }

    std::expected<void, ControlError> CheatDeal(MahjongGame& game, const DealCheat& deal) {
        if (std::expected<void, ControlError> ready = RequireMatch(game); !ready) {
            return ready;
        }
        const Match& match = game.GetLocalMatch();
        const Seat seat = deal.seat.value_or(FirstPersonSeat(game.GetLocalSession()));
        if (!IsSeat(seat)) {
            return InvalidParams(Format("'seat' has to be a seat from 0 to {}", kSeatCount - 1));
        }
        if (deal.hand.size() != static_cast<size_t>(kDealtTiles)) {
            return InvalidParams(Format("'hand' needs {} tiles, has {}", kDealtTiles, deal.hand.size()));
        }
        if (eastl::any_of(deal.hand.begin(), deal.hand.end(), [](Tile tile) { return tile.IsBonus(); })) {
            return InvalidParams("'hand' cannot hold a bonus tile: the deal lays it open and replaces it");
        }
        const MahjongSettings& settings = match.GetSettings();
        const uint32_t seed = deal.seed.value_or(game.GetLocalSession().Seed());

        FixedStart start;
        start.deal = MakeCheatDeal(seat, deal.hand, deal.draws, settings, seed);
        // Of a finished match the last hand is dealt again
        start.handsPlayed = match.HandsBeforeTableHand();
        if (const std::expected<Wall, String> wall = TryBuildFixedWall(start.deal, settings.flowers, WallShapeOf(settings.rules), settings.rules.redFives); !wall) {
            return InvalidParams(Format("'hand' and 'draws' cannot be dealt: {}", wall.error()));
        }
        return StartPosition(game, std::move(start), seed);
    }

    std::expected<void, ControlError> CheatHand(MahjongGame& game, int number, Optional<uint32_t> seed) {
        if (std::expected<void, ControlError> ready = RequireMatch(game); !ready) {
            return ready;
        }
        const Match& match = game.GetLocalMatch();
        // The hands of an extra wind are hands of the match too
        const int hands = MaxHandsPlayed(match.GetSettings());
        if (number < 1 || number > hands) {
            return InvalidParams(Format("'number' has to be a hand of the match, from 1 to {}", hands));
        }
        const uint32_t used = seed.value_or(game.GetLocalSession().Seed());
        FixedStart start;
        start.deal = MakeCheatDeal(match.East(), {}, {}, match.GetSettings(), used);
        start.handsPlayed = number - 1;
        return StartPosition(game, std::move(start), used);
    }

    std::expected<void, ControlError> CheatFinishHand(MahjongGame& game) {
        if (std::expected<void, ControlError> ready = RequireMatch(game); !ready) {
            return ready;
        }
        if (game.GetLocalSession().GetPhase() != SessionPhase::Playing) {
            return IllegalAction("finish_hand is possible only while a hand is played");
        }
        game.ExcludeMatchFromStats();
        if (!PlayOutHand(game)) {
            return Defect("the hand could not be played to its end");
        }
        ShowTable(game);
        return {};
    }

    std::expected<void, ControlError> CheatNextHand(MahjongGame& game) {
        if (std::expected<void, ControlError> ready = RequireMatch(game); !ready) {
            return ready;
        }
        TableSession& session = game.GetLocalSession();
        if (session.GetPhase() != SessionPhase::HandOver) {
            return IllegalAction("next_hand is possible only when the hand is over");
        }
        game.ExcludeMatchFromStats();
        if (const std::expected<HandSettlement, MatchError> settled = session.NextHand(); !settled) {
            return IllegalAction(Format("the hand cannot be settled: {}", EnumUtils<MatchError>::ToString(settled.error())));
        }
        session.RunComputers();
        ShowTable(game);
        return {};
    }

    std::expected<void, ControlError> CheatFinishMatch(MahjongGame& game) {
        if (std::expected<void, ControlError> ready = RequireMatch(game); !ready) {
            return ready;
        }
        TableSession& session = game.GetLocalSession();
        if (session.GetPhase() == SessionPhase::MatchOver) {
            return IllegalAction("the match is over already");
        }
        game.ExcludeMatchFromStats();
        for (int hand = 0; hand < kMaxFinishedHands; ++hand) {
            if (!PlayOutHand(game) || !session.NextHand()) {
                break;
            }
            if (session.GetPhase() == SessionPhase::MatchOver) {
                ShowTable(game);
                return {};
            }
        }
        return Defect("the match could not be played to its end");
    }

    std::expected<void, ControlError> CheatSeatKind(MahjongGame& game, Seat seat, SeatKind kind) {
        if (std::expected<void, ControlError> ready = RequireMatch(game); !ready) {
            return ready;
        }
        if (!IsSeat(seat)) {
            return InvalidParams(Format("'seat' has to be a seat from 0 to {}", kSeatCount - 1));
        }
        if (game.GetLocalSession().KindOf(seat) == kind) {
            return {};
        }
        // A copy: the replay clears the recorder and fills it again
        SetStateLog request{game.GetRecordedEvents()};
        if (request.events.empty()) {
            return IllegalAction("this match is not recorded, so its seats cannot be switched: begin one first (Start of Setup, the control 'reset', mahjong.deal or mahjong.hand)");
        }
        request.events.front().seats[static_cast<size_t>(seat)] = kind;
        if (std::expected<void, ControlError> started = StartSetState(game, SetStateRequest(std::move(request))); !started) {
            return started;
        }
        ShowTable(game);
        return {};
    }

}  // namespace BECore::Mahjong

#endif  // BE_WITH_EDITOR
