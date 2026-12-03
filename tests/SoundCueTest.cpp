#include <Mahjong/Save/MatchSave.h>
#include <Mahjong/Table/SoundCue.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>

/** What sounds for a change of the table (`Table/SoundCue.h`), the table of the clips and the player's level (`Table/SoundLevel.h`). */
namespace BECore::Mahjong::Tests {

    namespace {

        HandMove MoveOf(MoveKind kind) {
            HandMove move;
            move.kind = kind;
            return move;
        }

        TableCues CuesOfMoves(std::initializer_list<MoveKind> kinds, bool drew = false) {
            Vector<HandMove> moves;
            for (const MoveKind kind : kinds) {
                moves.push_back(MoveOf(kind));
            }
            TableChange change;
            change.moves = Span<const HandMove>(moves.data(), moves.size());
            change.drew = drew;
            return CuesOf(change);
        }

    }  // namespace

    TEST(SoundCueTest, NothingNewIsSilent) {
        const TableCues cues = CuesOf(TableChange{});
        EXPECT_FALSE(cues.main.has_value());
        EXPECT_FALSE(cues.draw);
    }

    TEST(SoundCueTest, EveryKindOfMoveHasItsCue) {
        EXPECT_EQ(CuesOfMoves({MoveKind::Discard}).main, SoundCue::Discard);
        EXPECT_EQ(CuesOfMoves({MoveKind::ClaimChow}).main, SoundCue::Chow);
        EXPECT_EQ(CuesOfMoves({MoveKind::ClaimPung}).main, SoundCue::Pung);
        for (const MoveKind kong : {MoveKind::ClaimKong, MoveKind::ConcealedKong, MoveKind::UpgradeKong}) {
            EXPECT_EQ(CuesOfMoves({kong}).main, SoundCue::Kong) << EnumUtils<MoveKind>::ToString(kong).data();
        }
    }

    TEST(SoundCueTest, OfSeveralMovesTheClaimSoundsWhateverTheOrder) {
        EXPECT_EQ(CuesOfMoves({MoveKind::ClaimPung, MoveKind::Discard}).main, SoundCue::Pung);
        EXPECT_EQ(CuesOfMoves({MoveKind::Discard, MoveKind::ClaimChow}).main, SoundCue::Chow);
        EXPECT_EQ(CuesOfMoves({MoveKind::ClaimKong, MoveKind::Discard, MoveKind::ClaimPung}).main, SoundCue::Kong);
    }

    TEST(SoundCueTest, ADrawSoundsAloneAndBesideADiscardButNotBesideAKong) {
        const TableCues alone = CuesOfMoves({}, true);
        EXPECT_FALSE(alone.main.has_value());
        EXPECT_TRUE(alone.draw);
        EXPECT_TRUE(CuesOfMoves({MoveKind::Discard}, true).draw);
        EXPECT_FALSE(CuesOfMoves({MoveKind::ConcealedKong}, true).draw) << "the replacement tile is part of the kong";
    }

    TEST(SoundCueTest, AMoveOrADrawOfAnotherSeatIsMarkedAndTheEndIsEverybodys) {
        constexpr Seat kViewer = 2;
        constexpr Seat kOther = 1;
        HandMove move = MoveOf(MoveKind::Discard);
        TableChange change;
        change.moves = Span<const HandMove>(&move, 1);
        change.drew = true;
        change.viewer = kViewer;
        for (const Seat seat : {kViewer, kOther}) {
            move.seat = seat;
            change.current = seat == kViewer ? kOther : kViewer;
            const TableCues cues = CuesOf(change);
            EXPECT_EQ(cues.mainOfOthers, seat == kOther);
            EXPECT_EQ(cues.drawOfOthers, seat == kViewer);
        }
        Array<HandMove, 2> both{MoveOf(MoveKind::Discard), MoveOf(MoveKind::Discard)};
        both[0].seat = kViewer;
        both[1].seat = kOther;
        change.moves = Span<const HandMove>(both.data(), both.size());
        EXPECT_FALSE(CuesOf(change).mainOfOthers) << "one sound for both: the player's own";
        change.ended = true;
        EXPECT_FALSE(CuesOf(change).mainOfOthers);
    }

    TEST(SoundCueTest, TheEndOfTheHandIsTheOnlyCueOfItsStep) {
        const HandMove discard = MoveOf(MoveKind::Discard);
        TableChange change;
        change.moves = Span<const HandMove>(&discard, 1);
        change.drew = true;
        change.ended = true;
        change.won = true;
        EXPECT_EQ(CuesOf(change).main, SoundCue::Win);
        EXPECT_FALSE(CuesOf(change).draw);
        change.won = false;
        EXPECT_EQ(CuesOf(change).main, SoundCue::DrawnHand);
    }

    TEST(SoundCueTest, EveryCueHasAClipOfItsOwnAndOnlyTheButtonIsOnTheUiBus) {
        Vector<PoolString> paths;
        for (const SoundCue cue : EnumUtils<SoundCue>::Values()) {
            SCOPED_TRACE(EnumUtils<SoundCue>::ToString(cue).data());
            const PoolString path = ClipPath(cue);
            EXPECT_EQ(eastl::find(paths.begin(), paths.end(), path), paths.end());
            paths.push_back(path);
            EXPECT_EQ(CueBus(cue), cue == SoundCue::Click ? AudioBus::Ui : AudioBus::Sfx);
            EXPECT_GT(CueVolume(cue), 0.0f);
            EXPECT_LE(CueVolume(cue), 1.0f);
        }
    }

    TEST(SoundCueTest, TheLevelIdsRoundTripAndAnyOtherTextIsNoLevel) {
        for (const SoundLevel level : EnumUtils<SoundLevel>::Values()) {
            EXPECT_EQ(TryParseSoundLevel(SoundLevelText(level)), level);
        }
        for (const StringView text : {StringView(), StringView("Off"), StringView("full "), StringView("1")}) {
            EXPECT_FALSE(TryParseSoundLevel(text).has_value()) << text.data();
        }
        EXPECT_LT(VolumeOf(SoundLevel::Quiet), VolumeOf(SoundLevel::Full));
    }

    TEST(SoundCueTest, ThePrefsHoldTheLevelAnOldFileReadsTheDefaultAndAnUnknownTextIsRefused) {
        const auto prefsAt = [](SoundLevel level) {
            return MakePrefs("en", true, kDefaultSeatSetup, kFullMatchHands, kDefaultLevel, kDefaultAnimationSpeed, false, kDefaultTheme, kClassicRulesName, level);
        };
        for (const SoundLevel level : EnumUtils<SoundLevel>::Values()) {
            const auto values = ReadPrefs(prefsAt(level));
            ASSERT_TRUE(values.has_value());
            EXPECT_EQ(values->sound, level);
        }
        EXPECT_FALSE(prefsAt(SoundLevel::Off) == prefsAt(SoundLevel::Full)) << "a changed level is written";

        MahjongPrefsSave prefs;  // a copy written before the sound has none
        ASSERT_TRUE(ReadPrefs(prefs).has_value());
        EXPECT_EQ(ReadPrefs(prefs)->sound, kDefaultSoundLevel);
        prefs.sound = "warp";
        EXPECT_FALSE(ReadPrefs(prefs).has_value());
    }

}  // namespace BECore::Mahjong::Tests
