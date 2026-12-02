#include "TutorialFacts.h"

#include <BECore/Cook/ContentCooker.h>
#include <BECore/Tutorial/TutorialData.h>
#include <Generated/TutorialFacts.gen.hpp>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/Shanten.h>
#include <Mahjong/Table/Hints.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/SeatName.h>

namespace BECore::Mahjong {

    namespace {

        // Strict values, as the loader of a tutorial reads: a release reads the cooked file
        const CookableConfig<TutorialLibrary> kTutorialStepsCookable{kTutorialStepsName, true};

        constexpr StringView kPressOnce = "tutorial.press.click";
        constexpr StringView kPressTwice = "tutorial.press.tapTwice";

        void ReadMoves(TutorialFacts& facts, const Vector<HandAction>& legal) {
            for (const HandAction& action : legal) {
                const bool claim = action.kind == ActionKind::Claim;
                facts.canPung |= claim && action.claim == ClaimKind::Pung;
                facts.canChow |= claim && action.claim == ClaimKind::Chow;
                facts.canKong |= (claim && action.claim == ClaimKind::Kong) || action.kind == ActionKind::ConcealedKong || action.kind == ActionKind::UpgradeKong;
                facts.canWin |= (claim && action.claim == ClaimKind::Mahjong) || action.kind == ActionKind::DeclareWin;
            }
        }

        void ReadWaits(TutorialFacts& facts, const TableView& view, const UIStrings& strings) {
            String names;
            for (const WaitEntry& wait : WaitingTiles(view)) {
                ++facts.waitKinds;
                facts.waitCopies += wait.unseen;
                AppendFormat(names, "{}{}", names.empty() ? "" : ", ", TileName(strings, wait.tile));
            }
            facts.waits = PoolString::Intern(StringView(names));
        }

    }  // namespace

    TutorialFacts MakeTutorialFacts(const TutorialFactsSource& source, const UIStrings& strings) {
        const TableView& view = source.view;
        TutorialFacts facts;
        facts.press = PoolString::Intern(source.tapToSelect ? kPressTwice : kPressOnce);
        facts.declaring = source.declaring;
        if (!IsSeat(view.seat)) {
            return facts;
        }
        facts.discards = source.counts.discards;
        facts.pungs = source.counts.pungs;
        facts.chows = source.counts.chows;
        facts.kongs = source.counts.kongs;
        ReadMoves(facts, view.legal);
        facts.calling = view.seats[view.seat].callingDeclared;
        facts.handOver = view.phase == Phase::Finished;
        facts.shanten = Shanten(CountTiles(view.own.concealed), static_cast<int>(view.own.melds.size()));
        ReadWaits(facts, view, strings);

        const bool window = view.phase == Phase::Claim || view.phase == Phase::RobKong;
        if (window) {
            const Seat east = Offset(static_cast<int>(view.seatWind), view.seat);
            facts.from = PoolString::Intern(StringView(SeatName(strings, view.currentSeat, MakeSeatWinds(east)[view.currentSeat])));
        }
        if (source.next.has_value()) {
            const Tile tile = source.next->kind == ActionKind::Claim ? view.pendingTile : source.next->tile;
            facts.tile = PoolString::Intern(StringView(TileName(strings, tile)));
        }
        if (facts.handOver && source.winner != nullptr) {
            facts.points = source.winner->points;
            facts.doubles = source.winner->doubles;
            facts.score = source.winner->score;
        }
        return facts;
    }

}  // namespace BECore::Mahjong
