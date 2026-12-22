#include "ComputerNetInput.h"

#include <Mahjong/Game/ComputerClaim.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/DiscardDanger.h>

namespace BECore::Mahjong {

    namespace {

        constexpr int kSetPung = 1;
        constexpr int kSetOpenKong = 2;
        constexpr int kSetConcealedKong = 3;
        /// The steps of `DiscardShanten` above the best one that are told apart.
        constexpr int kShantenStepMax = 2;
        constexpr size_t kPlanesPerOther = static_cast<size_t>(NetPlane::Other2Sets) - static_cast<size_t>(NetPlane::Other1Sets);

        uint8_t ToByte(int value) {
            return static_cast<uint8_t>(eastl::clamp(value, 0, static_cast<int>(std::numeric_limits<uint8_t>::max())));
        }

        class InputWriter {
        public:
            explicit InputWriter(NetInput& input) : _input(input) {}

            uint8_t& Plane(NetPlane plane, uint8_t kind, size_t offset = 0) {
                return _input.planes[(static_cast<size_t>(plane) + offset) * kKindCount + kind];
            }
            void Scalar(NetScalar scalar, int value, int offset = 0) {
                _input.scalars[static_cast<size_t>(scalar) + static_cast<size_t>(offset)] = ToByte(value);
            }
            void Melds(const Vector<Meld>& melds, NetPlane sets, NetPlane chows, size_t offset = 0) {
                for (const Meld& meld : melds) {
                    if (meld.kind == MeldKind::Chow) {
                        ++Plane(chows, meld.first.Id(), offset);
                    } else if (meld.kind == MeldKind::Pung) {
                        Plane(sets, meld.first.Id(), offset) = kSetPung;
                    } else {
                        Plane(sets, meld.first.Id(), offset) = meld.concealed ? kSetConcealedKong : kSetOpenKong;
                    }
                }
            }
            void Counts(const TileCounts& counts, NetPlane plane, size_t offset = 0) {
                eastl::copy(counts.begin(), counts.end(), &Plane(plane, 0, offset));
            }

        private:
            NetInput& _input;
        };

        void WriteOthers(const TableView& view, InputWriter& writer) {
            for (int step = 1; step < kSeatCount; ++step) {
                const PublicSeat& seat = view.seats[static_cast<size_t>((view.seat + step) % kSeatCount)];
                const int other = step - 1;
                const size_t planes = static_cast<size_t>(other) * kPlanesPerOther;
                writer.Melds(seat.openMelds, NetPlane::Other1Sets, NetPlane::Other1Chows, planes);
                writer.Counts(seat.discardedKinds, NetPlane::Other1Discards, planes);
                writer.Counts(seat.passedKinds, NetPlane::Other1Passed, planes);
                writer.Scalar(NetScalar::Other1Declared, seat.callingDeclared ? 1 : 0, other);
                writer.Scalar(NetScalar::Other1Melds, static_cast<int>(seat.openMelds.size()) + seat.concealedKongs, other);
                writer.Scalar(NetScalar::Other1HiddenKongs, seat.concealedKongs, other);
                writer.Scalar(NetScalar::Other1DiscardCount, seat.discardCount, other);
            }
        }

        /// The shanten of the tiles of each suit with the honours, as if the other two suits were not held: how far a one-suit hand is.
        void WriteSuits(const TileCounts& counts, int meldCount, InputWriter& writer) {
            for (int suit = 0; suit < kSuitCount; ++suit) {
                TileCounts kept = counts;
                for (int id = 0; id < kSuitTileCount; ++id) {
                    if (id / kRanksPerSuit != suit) {
                        kept[static_cast<size_t>(id)] = 0;
                    }
                }
                writer.Scalar(NetScalar::DotsShanten, Shanten(kept, meldCount) + 1, suit);
            }
        }

        void WriteTurn(const TableView& view, const TileCounts& counts, int meldCount, const ValueTiles& values, InputWriter& writer) {
            const Vector<DiscardOption> options = RateDiscards(counts, meldCount, view, values, true);
            const int best = options.empty() ? 0 : options.front().shanten;
            writer.Scalar(NetScalar::Shanten, best + 1);
            for (const DiscardOption& option : options) {
                const uint8_t kind = option.tile.Id();
                writer.Plane(NetPlane::DiscardShanten, kind) = ToByte(1 + eastl::min(option.shanten - best, kShantenStepMax));
                writer.Plane(NetPlane::DiscardCopies, kind) = ToByte(option.acceptance);
                writer.Plane(NetPlane::DiscardDanger, kind) = ToByte(option.danger);
            }
            for (const WaitingDiscard& waiting : WaitingDiscards(view, true)) {
                writer.Plane(NetPlane::DeclareCopies, waiting.tile.Id()) = ToByte(waiting.copies + 1);
            }
            for (const HandAction& action : view.legal) {
                if (action.kind == ActionKind::ConcealedKong || action.kind == ActionKind::UpgradeKong) {
                    writer.Plane(NetPlane::KongShanten, action.tile.Id()) = ToByte(RateKong(view, counts, action).shanten + 2);
                }
            }
        }

        void WriteWindow(const TableView& view, const TileCounts& counts, int meldCount, const ValueTiles& values, InputWriter& writer) {
            writer.Scalar(NetScalar::Shanten, Shanten(counts, meldCount) + 1);
            writer.Scalar(NetScalar::From, (view.currentSeat - view.seat + kSeatCount) % kSeatCount);
            if (view.pendingTile.IsPlayable()) {
                writer.Plane(NetPlane::Pending, view.pendingTile.Id()) = 1;
            }
            for (const Tile tile : FixedImprovingTiles(counts, meldCount)) {
                writer.Plane(NetPlane::Improving, tile.Id()) = 1;
            }
            for (const HandAction& action : view.legal) {
                if (action.kind != ActionKind::Claim || action.claim == ClaimKind::Mahjong) {
                    continue;
                }
                int slot = 0;
                switch (action.claim) {
                    case ClaimKind::Chow:
                        slot = view.pendingTile.Id() - action.chowFirst.Id();
                        break;
                    case ClaimKind::Pung:
                        slot = kMostChowStarts;
                        break;
                    case ClaimKind::Kong:
                    case ClaimKind::Mahjong:
                        slot = kMostChowStarts + 1;
                        break;
                }
                const DiscardRating after = RateClaim(view, action, values);
                writer.Scalar(NetScalar::ChowLowShanten, after.shanten + 1, slot);
                writer.Scalar(NetScalar::ChowLowCopies, after.acceptance, slot);
            }
        }

    }  // namespace

    NetInput MakeNetInput(const TableView& view) {
        NetInput input;
        InputWriter writer(input);
        const TileCounts counts = CountTiles(view.own.concealed);
        const int meldCount = MeldCountOf(view);
        const ValueTiles values = ValueTilesOf(view);

        writer.Counts(counts, NetPlane::OwnConcealed);
        writer.Melds(view.own.melds, NetPlane::OwnSets, NetPlane::OwnChows);
        writer.Counts(view.seats[static_cast<size_t>(view.seat)].discardedKinds, NetPlane::OwnDiscards);
        for (uint8_t kind = 0; kind < kKindCount; ++kind) {
            writer.Plane(NetPlane::Unseen, kind) = ToByte(UnseenCopies(view, Tile{kind}));
            writer.Plane(NetPlane::ValueTile, kind) = values.Contains(Tile{kind}) ? 1 : 0;
        }
        WriteOthers(view, writer);

        writer.Scalar(NetScalar::Phase, static_cast<int>(view.phase));
        writer.Scalar(NetScalar::Live, view.liveCount);
        writer.Scalar(NetScalar::OwnMelds, meldCount);
        writer.Scalar(NetScalar::OwnDiscardCount, view.own.discardCount);
        writer.Scalar(NetScalar::SeatWind, static_cast<int>(view.seatWind));
        writer.Scalar(NetScalar::OwnDeclared, view.own.callingDeclared ? 1 : 0);
        WriteSuits(counts, meldCount, writer);
        if (view.phase == Phase::Discard) {
            WriteTurn(view, counts, meldCount, values, writer);
        } else {
            WriteWindow(view, counts, meldCount, values, writer);
        }
        return input;
    }

    int NetActionIndex(const TableView& view, const HandAction& action) noexcept {
        switch (action.kind) {
            case ActionKind::Discard:
                return (action.declareCalling ? kNetDeclare : kNetDiscard) + action.tile.Id();
            case ActionKind::DeclareWin:
                return kNetWin;
            case ActionKind::ConcealedKong:
                return kNetConcealedKong + action.tile.Id();
            case ActionKind::UpgradeKong:
                return kNetUpgradeKong + action.tile.Id();
            // The network has no output for an abort: no network plays rules that list it.
            case ActionKind::AbortDraw:
            case ActionKind::Pass:
                return kNetPass;
            case ActionKind::Claim:
                break;
        }
        switch (action.claim) {
            case ClaimKind::Chow:
                return kNetChow + view.pendingTile.Id() - action.chowFirst.Id();
            case ClaimKind::Pung:
                return kNetPung;
            case ClaimKind::Kong:
                return kNetKong;
            case ClaimKind::Mahjong:
                break;
        }
        return kNetMahjong;
    }

}  // namespace BECore::Mahjong
