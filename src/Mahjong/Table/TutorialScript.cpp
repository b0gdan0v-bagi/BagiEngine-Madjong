#include "TutorialScript.h"

#include <BECore/Cook/ContentCooker.h>
#include <BECore/Reflection/IDeserializer.h>
#include <Generated/TutorialScript.gen.hpp>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/Match.h>

namespace BECore::Mahjong {

    namespace {

        // Makes the file cookable, and a typed object in the Config Editor
        const CookableConfig<TutorialHandFile> kTutorialHandCookable{kTutorialScriptName, true};

        bool IsWindowAction(const HandAction& action) noexcept {
            return action.kind == ActionKind::Claim || action.kind == ActionKind::Pass;
        }

        bool IsWindow(const HandModel& hand) noexcept {
            return hand.GetPhase() == Phase::Claim || hand.GetPhase() == Phase::RobKong;
        }

        /// The tiles of the field `where`; a text that does not read is a problem and gives none.
        Vector<Tile> ReadTiles(const String& text, const String& where, Vector<String>& problems) {
            Optional<Vector<Tile>> tiles = ParseTiles(text);
            if (!tiles.has_value()) {
                problems.push_back(Format("{}: cannot read the tiles '{}'", where, text));
                return {};
            }
            return std::move(*tiles);
        }

        Tile ReadTile(const String& text, const String& where, Vector<String>& problems) {
            const Optional<Tile> tile = TryParse(text);
            if (!tile.has_value()) {
                problems.push_back(Format("{}: '{}' is not a tile", where, text));
                return Tile{};
            }
            return *tile;
        }

        HandAction ReadAction(const TutorialMoveEntry& entry, const String& where, Vector<String>& problems) {
            const auto tile = [&] { return ReadTile(entry.tile, Format("{}.tile", where), problems); };
            switch (entry.action) {
                case ActionKind::Discard:
                    return HandAction::MakeDiscard(tile(), entry.declare);
                case ActionKind::DeclareWin:
                    return HandAction::MakeDeclareWin();
                case ActionKind::ConcealedKong:
                    return HandAction::MakeConcealedKong(tile());
                case ActionKind::UpgradeKong:
                    return HandAction::MakeUpgradeKong(tile());
                case ActionKind::Claim:
                    return HandAction::MakeClaim(entry.claim, entry.claim == ClaimKind::Chow ? ReadTile(entry.chow, Format("{}.chow", where), problems) : Tile{});
                case ActionKind::AbortDraw:
                    return HandAction::MakeAbortDraw();
                case ActionKind::Pass:
                    break;
            }
            return HandAction::MakePass();
        }

        TutorialScript ReadScript(const TutorialHandFile& file, Vector<String>& problems) {
            TutorialScript script;
            FixedDeal& deal = script.start.deal;
            deal.east = file.east;
            if (file.hands.size() != deal.hands.size()) {
                problems.push_back(Format("hands: needs the hands of {} seats, has {}", deal.hands.size(), file.hands.size()));
            }
            for (size_t seat = 0; seat < deal.hands.size() && seat < file.hands.size(); ++seat) {
                deal.hands[seat] = ReadTiles(file.hands[seat], Format("hands[{}]", seat), problems);
            }
            deal.live = ReadTiles(file.live, "live", problems);
            deal.loose = ReadTiles(file.loose, "loose", problems);
            script.start.scores.fill(TutorialSettings().startingScore);

            script.moves.reserve(file.moves.size());
            for (size_t i = 0; i < file.moves.size(); ++i) {
                const TutorialMoveEntry& entry = file.moves[i];
                const String where = Format("moves[{}]", i);
                if (!IsSeat(entry.seat)) {
                    problems.push_back(Format("{}.seat: {} is not a seat", where, entry.seat));
                }
                if (entry.mark == TutorialMark::End) {
                    problems.push_back(Format("{}.mark: '{}' is the end of the script, no move carries it", where, EnumUtils<TutorialMark>::ToString(entry.mark)));
                } else if (entry.mark != TutorialMark::None && script.MovesBefore(entry.mark).has_value()) {
                    problems.push_back(Format("{}.mark: an earlier move carries '{}'", where, EnumUtils<TutorialMark>::ToString(entry.mark)));
                }
                script.moves.push_back({entry.seat, ReadAction(entry, where, problems), entry.mark});
            }
            return script;
        }

        /// Plays the script on a match of its own: what keeps it from finishing the hand, nullopt when nothing does.
        Optional<String> ReplayProblemOf(const TutorialScript& script) {
            if (const std::expected<Wall, String> wall = TryBuildFixedWall(script.start.deal, TutorialSettings().flowers); !wall.has_value()) {
                return wall.error();
            }
            Match match;
            if (!match.Start(TutorialSettings(), kTutorialSeed, script.start)) {
                return String("the match refuses the position");
            }
            HandModel& hand = match.Hand();
            size_t done = 0;
            while (hand.GetPhase() != Phase::Finished) {
                const Seat actor = ComputerTable::NextActor(hand);
                const TutorialMove* due = script.DueMove(done, hand, actor);
                Optional<HandAction> action;
                if (actor != kTutorialPerson) {
                    action = script.ComputerAction(done, hand, actor);
                } else if (due != nullptr) {
                    action = due->action;
                }
                if (!action.has_value()) {
                    return Format("moves[{}]: seat {} has to act and the script has no move for it", done, actor);
                }
                if (const HandStatus applied = hand.Apply(actor, *action); !applied) {
                    return Format("moves[{}]: seat {} is refused ({})", done, actor, EnumUtils<HandError>::ToString(applied.error()));
                }
                done += due != nullptr ? 1 : 0;
            }
            if (done != script.moves.size()) {
                return Format("moves[{}]: the hand is over before this move", done);
            }
            return std::nullopt;
        }

    }  // namespace

    void TutorialCounts::Add(const HandAction& action) noexcept {
        switch (action.kind) {
            case ActionKind::Discard:
                ++discards;
                break;
            case ActionKind::ConcealedKong:
            case ActionKind::UpgradeKong:
                ++kongs;
                break;
            case ActionKind::Claim:
                pungs += action.claim == ClaimKind::Pung ? 1 : 0;
                chows += action.claim == ClaimKind::Chow ? 1 : 0;
                kongs += action.claim == ClaimKind::Kong ? 1 : 0;
                break;
            case ActionKind::DeclareWin:
            case ActionKind::Pass:
            case ActionKind::AbortDraw:
                break;
        }
    }

    Optional<size_t> TutorialScript::MovesBefore(TutorialMark mark) const noexcept {
        if (mark == TutorialMark::End) {
            return moves.size();
        }
        if (mark == TutorialMark::None) {
            return std::nullopt;
        }
        for (size_t i = 0; i < moves.size(); ++i) {
            if (moves[i].mark == mark) {
                return i;
            }
        }
        return std::nullopt;
    }

    const TutorialMove* TutorialScript::DueMove(size_t done, const HandModel& hand, Seat actor) const noexcept {
        if (done >= moves.size() || moves[done].seat != actor || IsWindowAction(moves[done].action) != IsWindow(hand)) {
            return nullptr;
        }
        return &moves[done];
    }

    Optional<HandAction> TutorialScript::ComputerAction(size_t done, const HandModel& hand, Seat actor) const {
        if (const TutorialMove* due = DueMove(done, hand, actor)) {
            return due->action;
        }
        if (IsWindow(hand)) {
            return HandAction::MakePass();
        }
        return std::nullopt;
    }

    MahjongSettings TutorialSettings() {
        return MahjongSettings{};
    }

    TutorialScriptParse ParseTutorialScript(IDeserializer& reader, StringView documentName) {
        TutorialHandFile file;
        reader.SetStrictValues(true);
        reader.SetDiagnostics(DiagnosticsMode::Error);
        file.Deserialize(reader);
        reader.FinishLoad();

        Vector<String> problems;
        for (const DeserializeError& error : reader.GetErrors()) {
            problems.push_back(error.path.empty() ? error.errorMessage : Format("{}: {}", error.path, error.errorMessage));
        }
        TutorialScriptParse parse;
        // What failed to load keeps its default, so the checks of a half-read document would only add noise
        if (problems.empty()) {
            parse.script = ReadScript(file, problems);
        }
        if (problems.empty()) {
            if (Optional<String> problem = ReplayProblemOf(parse.script)) {
                problems.push_back(std::move(*problem));
            }
        }
        for (const String& problem : problems) {
            parse.errors.push_back(Format("Config '{}': {}", documentName, problem));
        }
        return parse;
    }

}  // namespace BECore::Mahjong
