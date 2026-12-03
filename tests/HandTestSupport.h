#pragma once

#include <Common/Printers.h>
#include <Common/Require.h>
#include <EASTL/algorithm.h>
#include <Mahjong/Arena/ArenaPlayer.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/Payments.h>
#include <Mahjong/Game/PlayerHand.h>
#include <Mahjong/Game/Seats.h>
#include <Mahjong/Game/Tile.h>
#include <Mahjong/Game/Wall.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>

/**
 * What the tests of a `HandModel` share, and several other test files with them: the seat names, a snapshot of everything an
 * action could change, a lap of discards, the quiet table and the claim windows that several files set up, the checks of
 * `LegalActions` against `Apply` and the chooser that plays a hand with random legal actions. Header only.
 */
namespace BECore::Mahjong::Tests {

    /// Far more steps than a hand needs (a draw, a discard and the odd claim per tile of the wall): a loop that plays a hand
    /// until it is over stops with a failure after this many instead of hanging until the ctest timeout.
    inline constexpr int kHandStepLimit = 2000;

    inline constexpr Seat kSeat0 = 0;
    inline constexpr Seat kSeat1 = 1;
    inline constexpr Seat kSeat2 = 2;
    inline constexpr Seat kSeat3 = 3;

    /// The starting score of a seat, written out and not taken from the header (2000), for the tests of a match.
    inline constexpr int kExpectedStartingScore = 2000;
    inline constexpr int kTableTotal = kSeatCount * kExpectedStartingScore;

    /// Not a positive multiple of 4, so `StartMatch` refuses it as `BadSettings`.
    inline constexpr int kUnplayableHandsPerMatch = 6;

    /// The total of a number per seat (the points of the four seats, or the change of a hand: zero).
    inline int Sum(const SeatScores& scores) {
        int total = 0;
        for (const int value : scores) {
            total += value;
        }
        return total;
    }

    /// The name of an enum value, for a failure message.
    template <typename E>
    String Name(E value) {
        const auto name = EnumUtils<E>::ToString(value);
        return String(name.data(), name.size());
    }

    /// The name of a level, for a failure message: its number (`LevelText`).
    inline String Name(ComputerLevel level) {
        return String(LevelText(level));
    }

    /// The tile of a text such as "5p" or "Rd"; the text is the test's own, so a bad one aborts at once.
    inline Tile T(const char* text) {
        return TryParse(text).value();
    }

    /// The tiles of a text counted per kind; a text that does not read fails the case.
    inline TileCounts Counts(const String& text) {
        return CountTiles(BECore::Tests::Require(ParseTiles(text)));
    }

    /// The tiles of a seat as the model counts a hand: the concealed ones and three for each meld, a kong too, so that it is 14 for
    /// the seat to act and 13 for the others whatever the kongs.
    inline size_t HeldTiles(const PlayerHand& hand) {
        constexpr size_t kCountedPerMeld = 3;
        return hand.concealed.size() + kCountedPerMeld * hand.melds.size();
    }

    /// The error of a status, nullopt for a success (to compare with `EXPECT_EQ`).
    inline Optional<HandError> Error(const HandStatus& status) {
        return status.has_value() ? std::nullopt : Optional<HandError>(status.error());
    }

    /// Whether `actions` holds `wanted`.
    inline bool Has(const Vector<HandAction>& actions, const HandAction& wanted) {
        return eastl::find(actions.begin(), actions.end(), wanted) != actions.end();
    }

    /// Everything an action could change, as text: phase and seat to act, per seat the concealed tiles, the melds (kind, first
    /// tile, concealed), the bonus tiles, the calling fields and the claim status, then the pile, the live and loose counts and
    /// whether a result exists.
    inline String Snapshot(const HandModel& model) {
        String text = Format("{} seat {}", static_cast<int>(model.GetPhase()), model.CurrentSeat());
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const PlayerHand& hand = model.GetHand(seat);
            text += " |";
            for (const Tile tile : hand.concealed) {
                text += " ";
                AppendFormat(text, "{}", ToString(tile));
            }
            text += " melds";
            for (const Meld& meld : hand.melds) {
                text += Format(" {}{}{}", static_cast<int>(meld.kind), ToString(meld.first), meld.concealed);
            }
            text += Format(" bonus {}", hand.bonus.size());
            text += Format(" calling {}/{}/{}", hand.callingDeclared, hand.callingAtDiscardCount, hand.discardCount);
            text += Format(" claim {}", static_cast<int>(model.GetClaimStatus(seat)));
        }
        text += " | pile";
        for (const DiscardEntry& entry : model.Discards()) {
            text += " ";
            AppendFormat(text, "{}", ToString(entry.tile));
        }
        text += Format(" | live {} loose {}", model.GetWall().LiveCount(), model.GetWall().LooseCount());
        text += model.Result().has_value() ? " result" : " open";
        return text;
    }

    /// Each seat in turn discards the next tile of `tiles`; the seats in `declaring` declare the calling hand with their discard.
    /// No discard of a lap may open a claim window: fails at the first discard that is refused or opens one, with the discards
    /// before it made.
    [[nodiscard]] inline ::testing::AssertionResult Lap(HandModel& model, const String& tiles, std::initializer_list<Seat> declaring = {}) {
        const Vector<Tile> parsed = BECore::Tests::Require(ParseTiles(tiles));
        for (const Tile tile : parsed) {
            const Seat seat = model.CurrentSeat();
            const bool declare = eastl::find(declaring.begin(), declaring.end(), seat) != declaring.end();
            const HandStatus status = model.Discard(seat, tile, declare);
            if (!status.has_value()) {
                return ::testing::AssertionFailure() << "seat " << seat << " cannot discard " << ToStd(ToString(tile));
            }
            if (model.GetPhase() != Phase::Discard) {
                return ::testing::AssertionFailure() << "the discard of " << ToStd(ToString(tile)) << " by seat " << seat << " opened a window";
            }
        }
        return ::testing::AssertionSuccess();
    }

    // ----- the quiet table and its claim windows -----

    // The quiet table, a hand per seat: no pair and no two tiles of a suit near each other, so no seat is waiting. The seats share
    // winds and single honours.
    inline constexpr const char* kQuiet0 = "1p 4p 7p 1s 4s 7s 1m 4m 7m Sw Ww Nw Gd";
    inline constexpr const char* kQuiet1East = "2p 5p 8p 2s 5s 8s 2m 5m 8m Sw Ww Nw Ew";
    inline constexpr const char* kQuiet2 = "3p 6p 9p 3s 6s 9s 3m 6m 9m Sw Ww Nw Wd";
    inline constexpr const char* kQuiet3 = "3p 6p 9p 3s 6s 9s 3m 6m 9m Sw Ww Nw Gd";

    /// The quiet table with nothing laid in the wall.
    inline FixedWallSpec QuietSpec() {
        FixedWallSpec spec;
        spec.hands[kSeat0] = kQuiet0;
        spec.hands[kSeat1] = kQuiet1East;
        spec.hands[kSeat2] = kQuiet2;
        spec.hands[kSeat3] = kQuiet3;
        return spec;
    }

    /// East draws the 5p, then the 9m comes. Seat 1 can chow the 5p with its 4p 6p; seat 2 holds the same two tiles but is not the
    /// next seat.
    inline FixedWallSpec ChowSpec() {
        FixedWallSpec spec = QuietSpec();
        spec.hands[kSeat1] = "4p 6p 2s 5s 8s 2m 5m 8m Sw Ww Nw Rd Wd";
        spec.hands[kSeat2] = "4p 6p 3s 6s 9s 3m 6m 9m Sw Ww Nw Rd Wd";
        spec.hands[kSeat3] = "3p 8p 3s 6s 9s 3m 6m 9m Sw Ww Nw Rd Wd";
        spec.live = "5p 9m";
        return spec;
    }

    /// East holds four pungs of honours less one tile and wins a limit hand on the Nw, its second draw, after it declared with the
    /// first and the others each discarded theirs.
    inline FixedWallSpec LimitHandSpec() {
        FixedWallSpec spec;
        spec.hands[kSeat0] = "Ew Ew Ew Sw Sw Sw Ww Ww Ww Rd Rd Rd Nw";
        spec.hands[kSeat1] = "2p 5p 8p 2s 5s 8s 2m 5m 8m 3s 6s 9p 4m";
        spec.hands[kSeat2] = "3p 6p 9p 3s 6s 9s 3m 6m 9m 4p 7s 5m 1m";
        spec.hands[kSeat3] = "4p 7p 1s 4s 7s 1m 7m 9m 3m 6m 8s 5p 2m";
        spec.live = "Gd Wd 1p 9s Nw";
        return spec;
    }

    /// The hand of `LimitHandSpec` with the winning tile drawn: East may say so.
    inline HandModel AboutToWinTheLimit() {
        HandModel model = MakeModel(LimitHandSpec());
        EXPECT_TRUE(model.Discard(kSeat0, T("Gd"), true).has_value());
        EXPECT_TRUE(Lap(model, "Wd 1p 9s"));
        return model;
    }

    inline constexpr const char* kContestedTile = "4p";
    inline constexpr const char* kContestedChowFirst = "3p";

    /// Seat 3 has just discarded `kContestedTile` into a window with every kind of claim: seat 0 can chow it from
    /// `kContestedChowFirst`, seat 1 can pung it, seat 2 has declared a calling hand that waits on it.
    inline HandModel ContestedWindow() {
        FixedWallSpec spec;
        spec.hands[kSeat0] = "3p 5p 1s 4s 7s 1m 4m 7m 2s 8s Sw Ww Gd";
        spec.hands[kSeat1] = "4p 4p 7p 1s 4s 7s 2m 5m 8m Sw Ww Rd 9p";
        spec.hands[kSeat2] = "3p 5p 4s 5s 6s 7m 8m 9m Ew Ew Ew 1m 1m";
        spec.hands[kSeat3] = "2p 5p 8p 2s 5s 8s 2m 5m 8m Rd Wd Nw 9s";
        spec.live = Format("Wd Gd Nw {}", kContestedTile);
        HandModel model = MakeModel(spec);
        EXPECT_TRUE(Lap(model, "Wd Gd Nw", {kSeat2}));
        EXPECT_TRUE(model.GetHand(kSeat2).callingDeclared);
        EXPECT_EQ(model.CurrentSeat(), kSeat3);
        EXPECT_TRUE(model.Discard(kSeat3, T(kContestedTile)).has_value());
        return model;
    }

    /// Every action of every seat's list is accepted by `Apply` (on a copy, so that each is tried from the same state).
    inline void ExpectEveryLegalActionIsAccepted(const HandModel& model) {
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            for (const HandAction& action : model.LegalActions(seat)) {
                HandModel copy = model;
                EXPECT_TRUE(copy.Apply(seat, action).has_value()) << "seat " << seat << " action " << static_cast<int>(action.kind) << " " << ToStd(ToString(action.tile));
            }
        }
    }

    /// Every canonical action a seat could try, listed or not: a discard of each playable kind with and without the declaration, the
    /// win, both kongs of each kind, a claim of each kind (a chow with every possible first tile, and with none), the pass.
    inline const Vector<HandAction>& EveryCanonicalAction() {
        static const Vector<HandAction> candidates = [] {
            Vector<HandAction> list;
            list.push_back(HandAction::MakeDeclareWin());
            list.push_back(HandAction::MakePass());
            list.push_back(HandAction::MakeClaim(ClaimKind::Chow));
            list.push_back(HandAction::MakeClaim(ClaimKind::Pung));
            list.push_back(HandAction::MakeClaim(ClaimKind::Kong));
            list.push_back(HandAction::MakeClaim(ClaimKind::Mahjong));
            for (uint8_t id = 0; id < kKindCount; ++id) {
                const Tile tile{id};
                list.push_back(HandAction::MakeDiscard(tile));
                list.push_back(HandAction::MakeDiscard(tile, true));
                list.push_back(HandAction::MakeConcealedKong(tile));
                list.push_back(HandAction::MakeUpgradeKong(tile));
                list.push_back(HandAction::MakeClaim(ClaimKind::Chow, tile));
            }
            return list;
        }();
        return candidates;
    }

    /// `Apply` accepts a canonical action of `seat` exactly when `LegalActions(seat)` lists it (each tried on a copy). The failure
    /// names the first action that disagrees.
    inline ::testing::AssertionResult AcceptedExactlyWhenListed(const HandModel& model, Seat seat) {
        const Vector<HandAction> legal = model.LegalActions(seat);
        for (const HandAction& candidate : EveryCanonicalAction()) {
            HandModel copy = model;
            const bool accepted = copy.Apply(seat, candidate).has_value();
            const bool listed = Has(legal, candidate);
            if (accepted != listed) {
                return ::testing::AssertionFailure() << "seat " << seat << " action " << Name(candidate.kind) << " tile " << ToStd(ToString(candidate.tile)) << " declare " << candidate.declareCalling
                                                     << " claim " << Name(candidate.claim) << " chowFirst " << ToStd(ToString(candidate.chowFirst))
                                                     << (accepted ? " is accepted but not listed" : " is listed but refused");
            }
        }
        return ::testing::AssertionSuccess();
    }

    /// `AcceptedExactlyWhenListed` for every seat.
    inline void ExpectAcceptedExactlyWhenListed(const HandModel& model) {
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_TRUE(AcceptedExactlyWhenListed(model, seat));
        }
    }

    /// Swaps a concealed tile of `seat` with a tile of the live wall of another kind, so that what the other seats see of `state`
    /// stays. A failure when there is no such pair.
    [[nodiscard]] inline ::testing::AssertionResult SwapHiddenTile(HandState& state, Seat seat) {
        PlayerHand& hand = state.hands[static_cast<size_t>(seat)];
        for (const Tile hidden : hand.concealed) {
            for (Tile& live : state.live) {
                if (hidden == live) {
                    continue;
                }
                if (!hand.RemoveConcealed(hidden)) {
                    return ::testing::AssertionFailure() << "seat " << seat << " cannot give up " << ToStd(ToString(hidden));
                }
                hand.AddConcealed(live);
                live = hidden;
                return ::testing::AssertionSuccess();
            }
        }
        return ::testing::AssertionFailure() << "seat " << seat << " has no tile to swap with the live wall";
    }

    // ----- playing a hand with random legal actions -----

    /// Begins `model` as the hand of `seed`: flowers on odd seeds, East at a seat that follows the seed, the east round, the wall
    /// dealt by `rng`. A failure when `Begin` refuses.
    [[nodiscard]] inline ::testing::AssertionResult BeginSeededHand(HandModel& model, uint32_t seed, MahjongRng& rng) {
        MahjongSettings settings;
        settings.flowers = seed % 2 == 1;
        const Seat east = static_cast<Seat>((seed / 2) % kSeatCount);
        if (!model.Begin(settings, MakeWall(rng, settings, east), MakeSeatWinds(east), Wind::East).has_value()) {
            return ::testing::AssertionFailure() << "seed " << seed << ": Begin refused the seat winds";
        }
        return ::testing::AssertionSuccess();
    }

    /// Which player draws the hand: one that takes every win and declares whenever it can, or one that never wins.
    CORE_ENUM(Mode, uint8_t, SeekWin, NeverWin)

    /// The seat that acts next: the one to discard, or a random one of the seats a window still waits for (`kNoSeat` when none).
    inline Seat NextActor(const HandModel& model, MahjongRng& rng) {
        if (model.GetPhase() == Phase::Discard) {
            return model.CurrentSeat();
        }
        const Vector<Seat> pending = model.PendingClaimSeats();
        return pending.empty() ? kNoSeat : pending[rng.Below(static_cast<uint32_t>(pending.size()))];
    }

    /// Whether the action ends the hand with a win for its seat.
    inline bool WinsTheHand(const HandAction& action) {
        return action.kind == ActionKind::DeclareWin || (action.kind == ActionKind::Claim && action.claim == ClaimKind::Mahjong);
    }

    /// A random one of `actions`. An empty list fails the case and answers a pass.
    inline HandAction PickRandom(const Vector<HandAction>& actions, MahjongRng& rng) {
        if (actions.empty()) {
            ADD_FAILURE() << "there is no action to choose from";
            return HandAction::MakePass();
        }
        return actions[rng.Below(static_cast<uint32_t>(actions.size()))];
    }

    /// The action a player of `mode` takes; from an empty list, the failure and the pass of `PickRandom`.
    inline HandAction Choose(const Vector<HandAction>& actions, Mode mode, MahjongRng& rng) {
        if (mode == Mode::SeekWin && !actions.empty()) {
            return Arena::ChooseSeekWin(actions, rng);
        }
        Vector<HandAction> wanted;
        for (const HandAction& action : actions) {
            if (!WinsTheHand(action)) {
                wanted.push_back(action);
            }
        }
        return PickRandom(wanted.empty() ? actions : wanted, rng);
    }

    /// The hand in progress of `match` is played with random legal actions until it is finished.
    inline void PlayHand(Match& match, Mode mode, MahjongRng& rng) {
        HandModel& hand = match.Hand();
        for (int step = 0; hand.GetPhase() != Phase::Finished; ++step) {
            ASSERT_LT(step, kHandStepLimit) << "the hand does not end";
            const Seat actor = NextActor(hand, rng);
            ASSERT_NE(actor, kNoSeat);
            const Vector<HandAction> actions = hand.LegalActions(actor);
            ASSERT_FALSE(actions.empty());
            ASSERT_TRUE(hand.Apply(actor, Choose(actions, mode, rng)).has_value());
        }
    }

}  // namespace BECore::Mahjong::Tests
