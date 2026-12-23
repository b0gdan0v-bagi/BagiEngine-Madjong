#include "MahjongStateJson.h"

#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/RuleQuestions.h>

namespace BECore::Mahjong {

    namespace {

        StringView TurnPhaseName(Phase phase) {
            return NameOf(kTurnPhaseNames, phase, "finished");
        }

        StringView MeldKindName(MeldKind kind) {
            return NameOf(kMeldKindNames, kind, "pung");
        }

        StringView ResultKindName(ResultKind kind) {
            return NameOf(kResultKindNames, kind, "drawn");
        }

        StringView SourceName(WinSource source) {
            return NameOf(kWinSourceNames, source, "self_draw");
        }

        /// The tiles of a meld as they lie: three in sequence for a chow, three or four of a kind.
        void WriteMeldTiles(JsonWriter& writer, const Meld& meld) {
            writer.BeginArray();
            for (const Tile tile : MeldFaces(meld)) {
                WriteTile(writer, tile);
            }
            writer.EndArray();
        }

        void WriteSeatFlags(JsonWriter& writer, const Array<bool, kSeatCount>& flags) {
            writer.BeginArray();
            for (const bool flag : flags) {
                writer.Value(flag);
            }
            writer.EndArray();
        }

        /// The seats whose flag is set.
        void WriteFlaggedSeats(JsonWriter& writer, const Array<bool, kSeatCount>& flags) {
            writer.BeginArray();
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (flags[static_cast<size_t>(seat)]) {
                    writer.Value(seat);
                }
            }
            writer.EndArray();
        }

        /// The seat that keeps its stake because its declaration never stood; `kNoSeat` for none.
        Seat VoidedStakeSeat(const HandModel& hand) {
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (hand.GetHand(seat).callingDeclared && IsStakeVoided(hand, seat)) {
                    return seat;
                }
            }
            return kNoSeat;
        }

        void WriteIndicators(JsonWriter& writer, const DoraIndicators& indicators) {
            writer.BeginArray();
            for (const Tile tile : indicators) {
                WriteTile(writer, tile);
            }
            writer.EndArray();
        }

        void WriteMeld(JsonWriter& writer, const Meld& meld) {
            writer.BeginObject();
            writer.Key("claimed");
            if (meld.concealed) {
                writer.Null();
            } else {
                WriteTile(writer, meld.claimed);
            }
            writer.Member("concealed", meld.concealed);
            writer.Key("from");
            if (meld.concealed) {
                writer.Null();
            } else {
                WriteSeatOrNull(writer, meld.from);
            }
            writer.Member("fromDiscard", meld.fromDiscard);
            writer.Member("kind", MeldKindName(meld.kind));
            writer.Key("tiles");
            WriteMeldTiles(writer, meld);
            writer.EndObject();
        }

    }  // namespace

    StringView PhaseName(SessionPhase phase) {
        return NameOf(kSessionPhaseNames, phase, "playing");
    }

    void WriteMelds(JsonWriter& writer, const Vector<Meld>& melds) {
        writer.BeginArray();
        for (const Meld& meld : melds) {
            WriteMeld(writer, meld);
        }
        writer.EndArray();
    }

    void WriteResult(JsonWriter& writer, const HandModel& hand) {
        const HandSettlement settlement = SettleHand(hand);
        const HandResult result = hand.Result().value_or(HandResult{});
        const bool won = result.kind == ResultKind::Win;
        const RuleSet& rules = hand.GetSettings().rules;
        writer.BeginObject();
        if (rules.allRonWin) {
            writer.Key("alsoWon");
            WriteFlaggedSeats(writer, settlement.alsoWon);
        }
        writer.Key("deltas");
        WriteSeatScores(writer, settlement.deltas);
        if (rules.abortiveDraws) {
            writer.Member("draw", NameOf(kDrawnKindNames, settlement.draw, "exhaustive"));
        }
        writer.Key("from");
        WriteSeatOrNull(writer, result.from);
        writer.Member("kind", ResultKindName(result.kind));
        writer.Member("lastLiveTile", result.lastLiveTile);
        writer.Member("loose", result.loose);
        if (rules.nagashiScore > 0) {
            writer.Key("nagashi");
            WriteSeatFlags(writer, settlement.nagashi);
        }
        writer.Key("scores");
        WriteSeatScores(writer, settlement.scores);
        writer.Key("seats");
        writer.BeginArray();
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const PlayerHand& tiles = hand.GetHand(seat);
            writer.BeginObject();
            writer.Key("bonus");
            WriteTiles(writer, tiles.bonus);
            writer.Key("breakdown");
            WriteBreakdown(writer, settlement.breakdowns[static_cast<size_t>(seat)]);
            writer.Key("concealed");
            WriteTiles(writer, tiles.concealed);
            writer.Key("melds");
            WriteMelds(writer, tiles.melds);
            writer.EndObject();
        }
        writer.EndArray();
        writer.Key("source");
        if (won) {
            writer.Value(SourceName(result.source));
        } else {
            writer.Null();
        }
        if (rules.callingStake > 0) {
            writer.Member("stakesLeft", settlement.stakesLeft);
        }
        if (const DoraIndicators ura = RevealedUraIndicators(hand); !ura.empty()) {
            writer.Key("uraIndicators");
            WriteIndicators(writer, ura);
        }
        if (const Seat voided = VoidedStakeSeat(hand); rules.callingStake > 0 && IsSeat(voided)) {
            writer.Member("voidedStake", voided);
        }
        if (rules.drawPool > 0 || rules.dealerRepeats) {
            writer.Key("waiting");
            WriteSeatFlags(writer, settlement.waiting);
        }
        writer.Key("winner");
        WriteSeatOrNull(writer, settlement.winner);
        writer.Key("winningTile");
        if (won) {
            WriteTile(writer, result.winningTile);
        } else {
            writer.Null();
        }
        writer.EndObject();
    }

    void WriteSettlement(JsonWriter& writer, const HandSettlement& settlement) {
        writer.BeginObject();
        writer.Key("deltas");
        WriteSeatScores(writer, settlement.deltas);
        writer.Member("kind", ResultKindName(settlement.kind));
        writer.Key("scores");
        WriteSeatScores(writer, settlement.scores);
        writer.Key("winner");
        WriteSeatOrNull(writer, settlement.winner);
        writer.EndObject();
    }

    void WriteSeat(JsonWriter& writer, const StateJsonContext& context, const TableView& view, Seat seat) {
        const HandModel& hand = context.match.Hand();
        const PublicSeat& open = view.seats[static_cast<size_t>(seat)];
        writer.BeginObject();
        writer.Key("bonus");
        WriteTiles(writer, open.bonus);
        writer.Member("calling", open.callingDeclared);
        writer.Member("concealedCount", hand.GetHand(seat).concealed.size());
        writer.Member("concealedKongs", open.concealedKongs);
        writer.Member("discardCount", open.discardCount);
        if (context.kinds != nullptr) {
            writer.Member("kind", NameOf(kSeatKindNames, (*context.kinds)[static_cast<size_t>(seat)], "computer"));
        }
        writer.Key("melds");
        WriteMelds(writer, seat == context.viewSeat ? view.own.melds : open.openMelds);
        writer.Member("score", context.match.Scores()[static_cast<size_t>(seat)]);
        if (view.rules.shownConcealedKong) {
            writer.Key("shownKongs");
            WriteMelds(writer, open.shownKongs);
        }
        writer.Member("wind", EnumUtils<Wind>::ToString(hand.SeatWind(seat)));
        writer.EndObject();
    }

    void WriteTableState(JsonWriter& writer, const StateJsonContext& context, const TableView& view) {
        const HandModel& hand = context.match.Hand();
        const bool spectator = context.viewSeat == kNoSeat;

        writer.BeginObject();
        writer.Key("discards");
        writer.BeginArray();
        for (const DiscardEntry& entry : hand.Discards()) {
            writer.BeginObject();
            writer.Member("seat", entry.seat);
            writer.Key("tile");
            WriteTile(writer, entry.tile);
            writer.EndObject();
        }
        writer.EndArray();
        if (view.rules.doraWall) {
            writer.Key("doraIndicators");
            WriteIndicators(writer, view.doraIndicators);
        }
        writer.Member("east", hand.East());
        if (context.online != nullptr) {
            writer.Member("format", context.online->format);
        }
        if (view.rules.furiten && !spectator && context.phase == SessionPhase::Playing) {
            writer.Member("furiten", IsFuriten(view.own, view.rules.sevenPairsAnySuits, hand.DrawnTile(context.viewSeat)));
        }
        writer.Key("hand");
        if (spectator) {
            writer.BeginArray();
            writer.EndArray();
        } else {
            WriteTiles(writer, view.own.concealed);
        }
        writer.Member("handsPlayed", context.match.HandsPlayed());
        writer.Member("handsTotal", context.match.HandsTotal());
        if (context.online != nullptr) {
            writer.Member("hintsAllowed", context.online->hintsAllowed);
        }
        if (view.rules.honbaPayment > 0) {
            writer.Member("honba", view.honba);
        }
        if (context.levels != nullptr) {
            constexpr SeatSetup kAllComputers{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer};
            writer.Member("level", LevelNumber(FirstComputerLevel(context.kinds != nullptr ? *context.kinds : kAllComputers, *context.levels)));
            writer.Key("levels");
            writer.BeginArray();
            for (const ComputerLevel level : *context.levels) {
                writer.Value(LevelNumber(level));
            }
            writer.EndArray();
        }
        writer.Member("phase", PhaseName(context.phase));
        if (context.online != nullptr) {
            writer.Key("ready");
            writer.BeginArray();
            for (const bool flag : context.online->ready) {
                writer.Value(flag);
            }
            writer.EndArray();
        }
        if (context.phase != SessionPhase::Playing) {
            writer.Key("result");
            WriteResult(writer, hand);
        }
        writer.Member("roundWind", EnumUtils<Wind>::ToString(view.roundWind));
        writer.Key("rules");
        WriteRules(writer, context.match.GetSettings());
        writer.Key("seat");
        WriteSeatOrNull(writer, context.viewSeat);
        writer.Key("seatWind");
        if (spectator) {
            writer.Null();
        } else {
            writer.Value(EnumUtils<Wind>::ToString(view.seatWind));
        }
        writer.Key("seats");
        writer.BeginArray();
        for (Seat other = 0; other < kSeatCount; ++other) {
            WriteSeat(writer, context, view, other);
        }
        writer.EndArray();
        if (view.rules.callingStake > 0) {
            writer.Member("tableStakes", view.tableStakes);
        }
        if (!context.theme.empty()) {
            writer.Member("theme", context.theme);
        }

        // The fact of a claim window and its tile are public (the table waits, so the pause shows it); who may claim is not: no `actions`
        // for a seat that cannot, and a `pass` has no `applied`.
        writer.Key("turn");
        writer.BeginObject();
        writer.Key("current");
        if (view.phase == Phase::Finished) {
            writer.Null();
        } else {
            WriteSeatOrNull(writer, view.currentSeat);
        }
        writer.Key("pendingTile");
        WriteTile(writer, view.pendingTile);
        writer.Member("phase", TurnPhaseName(view.phase));
        writer.Member("yourTurn", !spectator && !view.legal.empty());
        writer.EndObject();

        writer.Member("version", context.version);
        writer.Member("wall", view.liveCount);
        writer.EndObject();
    }

}  // namespace BECore::Mahjong
