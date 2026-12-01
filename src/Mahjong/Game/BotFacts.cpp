#include "BotFacts.h"

#include <BECore/Memory/Immortal.h>
#include <Generated/BotFacts.gen.hpp>
#include <Mahjong/Game/ComputerTurn.h>

namespace BECore::Mahjong {

    namespace {

        template <typename T>
        LevelIndex AddLevel(ContextDecl& declaration, StringView name) {
            const std::expected<LevelIndex, LinkError> level = declaration.Add<T>(name);
            ASSERT(level.has_value(), "a level of the bot facts was refused");
            return level.value_or(LevelIndex{0});
        }

        BotFactsDecl MakeBotFactsDecl() {
            BotFactsDecl facts;
            facts.table = AddLevel<BotTableFacts>(facts.declaration, "table");
            facts.rules = AddLevel<RuleSet>(facts.declaration, "rules");
            facts.candidate = AddLevel<BotCandidateFacts>(facts.declaration, "candidate");
            facts.accept = AddLevel<BotAcceptanceFacts>(facts.declaration, "accept");
            facts.wait = AddLevel<BotWaitFacts>(facts.declaration, "wait");
            return facts;
        }

        /// The concealed tiles without one copy of `tile`.
        TileCounts CountsWithout(const TableView& view, Tile tile) {
            TileCounts counts = CountTiles(view.own.concealed);
            ASSERT(counts[tile.Id()] > 0);
            --counts[tile.Id()];
            return counts;
        }

    }  // namespace

    const BotFactsDecl& GetBotFactsDecl() {
        static const Immortal<BotFactsDecl> facts(MakeBotFactsDecl());
        return facts.value;
    }

    BotTableFacts MakeBotTableFacts(const TableView& view) {
        BotTableFacts facts;
        facts.seatWind = view.seatWind;
        facts.roundWind = view.roundWind;
        facts.liveCount = view.liveCount;
        facts.discards = view.own.discardCount;
        facts.melds = MeldCountOf(view);
        facts.callingDeclared = view.own.callingDeclared;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (seat == view.seat) {
                continue;
            }
            const PublicSeat& other = view.seats[seat];
            facts.declaredOpponents += other.callingDeclared ? 1 : 0;
            facts.opponentMelds += static_cast<int32_t>(other.openMelds.size()) + other.concealedKongs;
        }
        return facts;
    }

    BotCandidateFacts MakeBotCandidateFacts(const TableView& view, Tile tile, int shanten, int danger) {
        return MakeBotCandidateFacts(view, tile, shanten, danger, ValueTilesOf(view));
    }

    BotCandidateFacts MakeBotCandidateFacts(const TableView& view, Tile tile, int shanten, int danger, const ValueTiles& values) {
        BotCandidateFacts facts;
        facts.suit = tile.Suit();
        facts.rank = tile.Rank();
        facts.suited = tile.IsSuit();
        facts.honour = tile.IsHonour();
        facts.wind = tile.IsWind();
        facts.dragon = tile.IsDragon();
        facts.terminal = tile.IsTerminal();
        facts.simple = tile.IsSimple();
        facts.valueTile = values.Contains(tile);
        facts.held = view.own.CountConcealed(tile);
        facts.unseen = UnseenCopies(view, tile);
        for (const PublicSeat& seat : view.seats) {
            facts.discarded += seat.discardedKinds[tile.Id()];
        }
        facts.shanten = shanten;
        facts.keep = KeepValue(tile, values);
        facts.danger = danger;
        return facts;
    }

    BotAcceptanceFacts MakeBotAcceptanceFacts(const TableView& view, Tile tile) {
        BotAcceptanceFacts facts;
        facts.acceptance = AcceptanceOf(view, CountsWithout(view, tile), MeldCountOf(view));
        return facts;
    }

    BotWaitFacts MakeBotWaitFacts(const TableView& view, Tile tile) {
        BotWaitFacts facts;
        facts.copies = UnseenWinningCopies(view, CountsWithout(view, tile), MeldCountOf(view), CountMeldTiles(view.own.melds)).value_or(0);
        return facts;
    }

}  // namespace BECore::Mahjong
