#include <BECore/Reflection/DataAccessor.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/Game/TableSession.h>
#include <Mahjong/MatchLogJson.h>
#include <Mahjong/Save/MatchSaveStore.h>
#include <gtest/gtest.h>
#include <tests/SessionTestSupport.h>
#include <tests/TutorialTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint32_t kSeed = 9;
        constexpr const char* kFolderPrefix = "BagiMahjongSaveStoreTest";
        constexpr StringView kRoom = "K7M4Q";
        constexpr StringView kToken = "00112233445566778899aabbccddeeff";
        constexpr StringView kUrl = "ws://rooms.test:8080";

        /// The saved events of a short stretch of a match: the start, a whole hand of computers, its settlement and the first moves of the next.
        Vector<MatchLogEvent> PlayedEvents() {
            Match match;
            TableSession session(match);
            MatchRecorder recorder;
            session.SetLogSink(&recorder);
            MahjongSettings settings;
            settings.handsPerMatch = kShortMatchHands;
            EXPECT_TRUE(session.StartMatch(settings, kSeed, kAllComputers, ComputerLevel{1}).has_value());
            session.RunComputers();
            EXPECT_TRUE(session.NextHand().has_value());
            for (int step = 0; step < 5; ++step) {
                EXPECT_TRUE(session.StepComputer().has_value());
            }
            return recorder.Events();
        }

        MahjongPrefsSave SomePrefs() {
            return MakePrefs("ru", false, SeatSetup{SeatKind::Person, SeatKind::Person, SeatKind::Computer, SeatKind::Computer}, kShortMatchHands, ComputerLevel{1});
        }

        RoomSession SomeSession() {
            RoomSession session;
            session.url = kUrl;
            session.room = kRoom;
            session.token = kToken;
            return session;
        }

        class MatchSaveStoreTest : public ::testing::Test {
        protected:
            void SetUp() override {
                _base = BECore::Tests::TestTempDirectory(kFolderPrefix);
                BECore::Tests::MakeEmptyDirectory(_base);
                folder = _base / "saves";
                store = MakeUnique<MatchSaveStore>(_fileSystem);
            }

            void TearDown() override {
                store.reset();
                BECore::Tests::RemoveDirectory(_base);
            }

            /// A service on the same folder, to write what the store itself would not.
            void Put(const SaveSchema& schema, const MahjongMatchSave& state) {
                SaveGameService service(_fileSystem);
                ASSERT_TRUE(service.Initialize(folder));
                ASSERT_TRUE(service.Save(kMatchSlot, schema, state).has_value());
            }

            /// The online slot written as is by a service of its own (the store writes only what `MakeOnlineSave` made).
            void PutOnline(const MahjongOnlineSave& save) {
                SaveGameService service(_fileSystem);
                ASSERT_TRUE(service.Initialize(folder));
                ASSERT_TRUE(service.Save(kOnlineSlot, kMahjongSaveSchema, save).has_value());
            }

            /// A slot as a build before `uploadId` wrote it: the state holds the `log` member only.
            void PutWithoutUploadId(StringView slot, const String& log) {
                SaveGameService service(_fileSystem);
                ASSERT_TRUE(service.Initialize(folder));
                const auto writeOldState = [&log](ISerializer& serializer) { Ser::Save(serializer, log, "log"); };
                ASSERT_TRUE(service.Save(slot, kMahjongSaveSchema, writeOldState).has_value());
            }

            /// A prefs slot as a build of the given save version wrote it (`kMahjongSaveScaleVersion` is the first of the new levels).
            void PutPrefsOfVersion(StringView slot, uint32_t version, const MahjongPrefsSave& prefs) {
                SaveGameService service(_fileSystem);
                ASSERT_TRUE(service.Initialize(folder));
                ASSERT_TRUE(service.Save(slot, SaveSchema{kMahjongSaveGame, version, kMahjongSaveMinVersion}, prefs).has_value());
            }

            void PutBytes(const char* name, const String& bytes) const {
                BECore::Tests::WriteFile(folder / name, bytes);
            }

            /// The problem of loading the match slot: `Broken` with a sentence.
            void ExpectBroken() const {
                ExpectBrokenSaying("");
            }

            /// The same, and the sentence holds `part`.
            void ExpectBrokenSaying(const char* part) const {
                const auto loaded = store->LoadMatch();
                ASSERT_FALSE(loaded.has_value());
                EXPECT_EQ(loaded.error().kind, SaveProblemKind::Broken);
                EXPECT_FALSE(loaded.error().detail.empty());
                EXPECT_NE(loaded.error().detail.find(part), String::npos) << loaded.error().detail.c_str();
            }

            String ReadBytes(const char* name) const {
                return BECore::Tests::ReadFile(folder / name);
            }

            Path folder;
            UniquePtr<MatchSaveStore> store;

        private:
            Path _base;
            FileSystem _fileSystem;
        };

    }  // namespace

    TEST_F(MatchSaveStoreTest, AMatchSurvivesTheRoundTrip) {
        const Vector<MatchLogEvent> events = PlayedEvents();
        ASSERT_FALSE(events.empty());
        ASSERT_TRUE(store->Open(folder));
        EXPECT_TRUE(store->IsOn());
        ASSERT_TRUE(store->SaveMatch(events));
        EXPECT_TRUE(BECore::Tests::PathExists(folder / "match.save"));

        const auto loaded = store->LoadMatch();
        ASSERT_TRUE(loaded.has_value());
        ASSERT_EQ(loaded->size(), events.size());
        for (size_t index = 0; index < events.size(); ++index) {
            EXPECT_EQ((*loaded)[index].kind, events[index].kind) << index;
        }
        EXPECT_EQ(loaded->front().seed, kSeed);
        EXPECT_EQ(loaded->front().levels, UniformLevels(ComputerLevel{1}));

        store->ClearMatch();
        EXPECT_FALSE(BECore::Tests::PathExists(folder / "match.save"));
        const auto gone = store->LoadMatch();
        ASSERT_FALSE(gone.has_value());
        EXPECT_EQ(gone.error().kind, SaveProblemKind::Missing);
    }

    TEST_F(MatchSaveStoreTest, TheUploadIdRoundTripsInBothMatchSlots) {
        constexpr StringView kCheckpointId = "0123456789abcdef0123456789abcdef";
        constexpr StringView kLiveId = "fedcba9876543210fedcba9876543210";
        const Vector<MatchLogEvent> events = PlayedEvents();
        ASSERT_TRUE(store->Open(folder));
        ASSERT_TRUE(store->SaveMatch(events, kCheckpointId));
        ASSERT_TRUE(store->SaveLiveMatch(events, kLiveId));

        String checkpointId = "stale";
        const auto checkpoint = store->LoadMatch(&checkpointId);
        ASSERT_TRUE(checkpoint.has_value());
        EXPECT_EQ(*checkpoint, events);
        EXPECT_EQ(checkpointId, String(kCheckpointId));

        String liveId;
        const auto live = store->LoadLiveMatch(&liveId);
        ASSERT_TRUE(live.has_value());
        EXPECT_EQ(*live, events);
        EXPECT_EQ(liveId, String(kLiveId)) << "each slot has its own id";
    }

    TEST_F(MatchSaveStoreTest, TheStatsIdRoundTripsInBothMatchSlots) {
        constexpr StringView kUploadId = "00000000000000000000000000000001";
        constexpr StringView kCheckpointId = "0123456789abcdef0123456789abcdef";
        constexpr StringView kLiveId = "fedcba9876543210fedcba9876543210";
        const Vector<MatchLogEvent> events = PlayedEvents();
        ASSERT_TRUE(store->Open(folder));
        ASSERT_TRUE(store->SaveMatch(events, kUploadId, kCheckpointId));
        ASSERT_TRUE(store->SaveLiveMatch(events, {}, kLiveId));

        String uploadId = "stale";
        String statsId = "stale";
        ASSERT_TRUE(store->LoadMatch(&uploadId, &statsId).has_value());
        EXPECT_EQ(uploadId, String(kUploadId));
        EXPECT_EQ(statsId, String(kCheckpointId));
        ASSERT_TRUE(store->LoadLiveMatch(&uploadId, &statsId).has_value());
        EXPECT_TRUE(uploadId.empty()) << "the two ids are of their own";
        EXPECT_EQ(statsId, String(kLiveId));
    }

    TEST_F(MatchSaveStoreTest, AMatchSavedWithNoIdOrByAnOlderBuildReadsAnEmptyId) {
        const Vector<MatchLogEvent> events = PlayedEvents();
        ASSERT_TRUE(store->Open(folder));
        ASSERT_TRUE(store->SaveMatch(events));
        ASSERT_TRUE(store->SaveLiveMatch(events, "0123456789abcdef0123456789abcdef"));
        ASSERT_TRUE(store->SaveLiveMatch(events));

        String id = "stale";
        ASSERT_TRUE(store->LoadMatch(&id).has_value());
        EXPECT_TRUE(id.empty());
        id = "stale";
        ASSERT_TRUE(store->LoadLiveMatch(&id).has_value());
        EXPECT_TRUE(id.empty()) << "a write without an id replaces the one before";

        const String text = MatchSaveText(events);
        PutWithoutUploadId(kMatchSlot, text);
        PutWithoutUploadId(kMatchLiveSlot, text);
        id = "stale";
        String statsId = "stale";
        auto match = store->LoadMatch(&id, &statsId);
        ASSERT_TRUE(match.has_value());
        EXPECT_EQ(*match, events);
        EXPECT_TRUE(id.empty());
        EXPECT_TRUE(statsId.empty());
        id = "stale";
        statsId = "stale";
        auto liveMatch = store->LoadLiveMatch(&id, &statsId);
        ASSERT_TRUE(liveMatch.has_value());
        EXPECT_EQ(*liveMatch, events);
        EXPECT_TRUE(id.empty());
        EXPECT_TRUE(statsId.empty());

        const auto withoutOut = store->LoadMatch();
        ASSERT_TRUE(withoutOut.has_value());
        EXPECT_EQ(*withoutOut, events);
    }

    TEST_F(MatchSaveStoreTest, AFailedLoadLeavesTheIdAlone) {
        ASSERT_TRUE(store->Open(folder));
        String id = "kept";
        EXPECT_FALSE(store->LoadMatch(&id).has_value());
        EXPECT_EQ(id, "kept");
        PutBytes("match.save", "garbage");
        EXPECT_FALSE(store->LoadMatch(&id).has_value());
        EXPECT_EQ(id, "kept");
    }

    TEST_F(MatchSaveStoreTest, ThePrefsSurviveTheRoundTripAndAreASlotOfTheirOwn) {
        ASSERT_TRUE(store->Open(folder));
        const auto missing = store->LoadPrefs();
        ASSERT_FALSE(missing.has_value());
        EXPECT_EQ(missing.error().kind, SaveProblemKind::Missing);

        ASSERT_TRUE(store->SavePrefs(SomePrefs()));
        const auto loaded = store->LoadPrefs();
        ASSERT_TRUE(loaded.has_value());
        EXPECT_EQ(*loaded, SomePrefs());
        EXPECT_FALSE(store->LoadMatch().has_value());  // the match slot is not the prefs slot
        EXPECT_TRUE(BECore::Tests::PathExists(folder / "settings.save"));
    }

    TEST_F(MatchSaveStoreTest, TheLevelsOfAPrefsSlotOfAnEarlierVersionAreConvertedOnceAndWrittenAsTheNewOnes) {
        ASSERT_TRUE(store->Open(folder));
        MahjongPrefsSave old = SomePrefs();
        old.level = "2";
        old.levels = "5,2,6,8";
        PutPrefsOfVersion(kPrefsSlot, kMahjongSaveScaleVersion - 1, old);

        const auto loaded = store->LoadPrefs();
        ASSERT_TRUE(loaded.has_value());
        EXPECT_EQ(loaded->levels, "7,2,7,8") << "old 5, 2, 6 and 8";
        EXPECT_EQ(loaded->level, "2");
        const auto values = ReadPrefs(*loaded);
        ASSERT_TRUE(values.has_value()) << values.error().c_str();
        EXPECT_EQ(values->levels, (SeatLevels{ComputerLevel{7}, ComputerLevel{2}, ComputerLevel{7}, ComputerLevel{8}}));

        // what the game writes next is the new text, and reading it back converts nothing a second time
        ASSERT_TRUE(store->SavePrefs(*loaded));
        const auto again = store->LoadPrefs();
        ASSERT_TRUE(again.has_value());
        EXPECT_EQ(*again, *loaded);
    }

    TEST_F(MatchSaveStoreTest, AnOldChoiceOfOneLevelAndTheNamesOfTheOldestFilesAreConvertedInBothPrefsSlots) {
        ASSERT_TRUE(store->Open(folder));
        for (const auto& [text, expected] : {Pair<const char*, const char*>{"3", "4"}, {"4", "5"}, {"5", "7"}, {"easy", "1"}, {"normal", "7"}, {"9", "8"}, {"10", "8"}}) {
            MahjongPrefsSave old = SomePrefs();
            old.level = text;
            PutPrefsOfVersion(kPrefsSlot, 1, old);
            PutPrefsOfVersion(kPrefsLiveSlot, 1, old);
            const auto loaded = store->LoadPrefs();
            ASSERT_TRUE(loaded.has_value()) << text;
            EXPECT_EQ(loaded->level, expected) << text;
            const auto live = store->LoadLivePrefs();
            ASSERT_TRUE(live.has_value()) << text;
            EXPECT_EQ(live->level, expected) << text;
            EXPECT_TRUE(loaded->levels.empty());
        }
    }

    TEST_F(MatchSaveStoreTest, APrefsSlotOfTheScaleIsNotConvertedAndAnUnreadableTextIsLeftToBeRefused) {
        ASSERT_TRUE(store->Open(folder));
        MahjongPrefsSave current = SomePrefs();
        current.level = "5";
        current.levels = "5,2,6,8";
        PutPrefsOfVersion(kPrefsSlot, kMahjongSaveScaleVersion, current);
        const auto loaded = store->LoadPrefs();
        ASSERT_TRUE(loaded.has_value());
        EXPECT_EQ(*loaded, current) << "levels of the scale stay as they are";

        MahjongPrefsSave broken = SomePrefs();
        broken.level = "hard";
        PutPrefsOfVersion(kPrefsSlot, 1, broken);
        const auto unread = store->LoadPrefs();
        ASSERT_TRUE(unread.has_value());
        EXPECT_EQ(unread->level, "hard");
        EXPECT_FALSE(ReadPrefs(*unread).has_value());
    }

    TEST_F(MatchSaveStoreTest, ASlotThatIsNotThereIsMissing) {
        ASSERT_TRUE(store->Open(folder));
        const auto loaded = store->LoadMatch();
        ASSERT_FALSE(loaded.has_value());
        EXPECT_EQ(loaded.error().kind, SaveProblemKind::Missing);
    }

    TEST_F(MatchSaveStoreTest, EveryWayAFileCanBeWrongIsBrokenWithASentence) {
        ASSERT_TRUE(store->Open(folder));
        PutBytes("match.save", "this is not a save file at all");
        ExpectBroken();

        MahjongMatchSave good;
        good.log = MatchSaveText(PlayedEvents());
        Put(SaveSchema{"Chess", kMahjongSaveVersion, kMahjongSaveMinVersion}, good);  // another game
        ExpectBroken();
        Put(SaveSchema{kMahjongSaveGame, kMahjongSaveVersion + 1, kMahjongSaveMinVersion}, good);  // a newer version
        ExpectBroken();

        MahjongMatchSave brokenText;
        brokenText.log = "{\"event\":\"start\"";  // the state is there, its text is not
        Put(kMahjongSaveSchema, brokenText);
        ExpectBroken();
        brokenText.log = "";
        Put(kMahjongSaveSchema, brokenText);
        ExpectBroken();

        // A crash while writing leaves the front of a good file, which is not the garbage above: a stream that ends early.
        Put(kMahjongSaveSchema, good);
        const String whole = ReadBytes("match.save");
        ASSERT_GT(whole.size(), 2u);
        for (const size_t kept : {whole.size() / 2, whole.size() - 1, size_t{1}}) {
            PutBytes("match.save", whole.substr(0, kept));
            ExpectBroken();
        }

        // Version 0 is below `kMahjongSaveMinVersion` (1); `Save` writes whatever schema it is given, so the file is a real one.
        Put(SaveSchema{kMahjongSaveGame, 0, 0}, good);
        ExpectBrokenSaying("version 0");

        // The log of a save is read as the lines of a match log: one nested past the limit is refused with its line number before
        // the parser sees it. A save holds the whole text, so the depth is the log's, not the file's.
        for (const size_t depth : {kMaxJsonNesting + 1, size_t{10000}}) {
            MahjongMatchSave deep;
            deep.log.append(depth, '[');
            deep.log.append(depth, ']');
            Put(kMahjongSaveSchema, deep);
            ExpectBrokenSaying("nested deeper");
        }

        PutBytes("settings.save", "garbage");
        const auto prefs = store->LoadPrefs();
        ASSERT_FALSE(prefs.has_value());
        EXPECT_EQ(prefs.error().kind, SaveProblemKind::Broken);

        Put(kMahjongSaveSchema, good);  // and a good file after all of that is read again
        EXPECT_TRUE(store->LoadMatch().has_value());
    }

    TEST_F(MatchSaveStoreTest, OnlyTheLiveSavesDoNotWaitForTheDisk) {
        ASSERT_TRUE(store->Open(folder));
        const Vector<MatchLogEvent> events = PlayedEvents();
        const auto syncsOf = [](const auto& save) {
            const uint64_t before = FileSyncCount();
            EXPECT_TRUE(save());
            return FileSyncCount() - before;
        };
        EXPECT_EQ(syncsOf([&] { return store->SaveLiveMatch(events); }), 0u);
        EXPECT_EQ(syncsOf([&] { return store->SaveLivePrefs(SomePrefs()); }), 0u);
        EXPECT_EQ(syncsOf([&] { return store->SaveMatch(events); }), 1u);
        EXPECT_EQ(syncsOf([&] { return store->SavePrefs(SomePrefs()); }), 1u);
        EXPECT_EQ(syncsOf([&] { return store->SaveOnline(MakeOnlineSave("Ann", SomeSession())); }), 1u);
    }

    TEST_F(MatchSaveStoreTest, TheLiveMatchIsASlotOfItsOwnAndClearingTheMatchRemovesBoth) {
        ASSERT_TRUE(store->Open(folder));
        const Vector<MatchLogEvent> events = PlayedEvents();
        const Vector<MatchLogEvent> start(events.begin(), events.begin() + 1);
        const auto missing = store->LoadLiveMatch();
        ASSERT_FALSE(missing.has_value());
        EXPECT_EQ(missing.error().kind, SaveProblemKind::Missing);

        ASSERT_TRUE(store->SaveLiveMatch(events));
        EXPECT_TRUE(BECore::Tests::PathExists(folder / "match-live.save"));
        EXPECT_FALSE(store->LoadMatch().has_value()) << "the live copy is not the match slot";
        ASSERT_TRUE(store->SaveMatch(start));
        EXPECT_TRUE(BECore::Tests::PathExists(folder / "match-live.save")) << "whether the live copy goes is the caller's decision";
        const auto live = store->LoadLiveMatch();
        ASSERT_TRUE(live.has_value());
        EXPECT_EQ(*live, events);
        const auto checkpoint = store->LoadMatch();
        ASSERT_TRUE(checkpoint.has_value());
        EXPECT_EQ(*checkpoint, start);

        store->ClearLiveMatch();
        EXPECT_FALSE(BECore::Tests::PathExists(folder / "match-live.save"));
        EXPECT_TRUE(BECore::Tests::PathExists(folder / "match.save"));

        ASSERT_TRUE(store->SaveLiveMatch(events));
        store->ClearMatch();
        EXPECT_FALSE(BECore::Tests::PathExists(folder / "match.save"));
        EXPECT_FALSE(BECore::Tests::PathExists(folder / "match-live.save"));

        PutBytes("match-live.save", "garbage");
        const auto broken = store->LoadLiveMatch();
        ASSERT_FALSE(broken.has_value());
        EXPECT_EQ(broken.error().kind, SaveProblemKind::Broken);
        EXPECT_FALSE(broken.error().detail.empty());
    }

    TEST_F(MatchSaveStoreTest, TheLivePrefsAreASlotOfTheirOwnThatASyncedSaveRemoves) {
        ASSERT_TRUE(store->Open(folder));
        const auto missing = store->LoadLivePrefs();
        ASSERT_FALSE(missing.has_value());
        EXPECT_EQ(missing.error().kind, SaveProblemKind::Missing);

        ASSERT_TRUE(store->SaveLivePrefs(SomePrefs()));
        EXPECT_TRUE(BECore::Tests::PathExists(folder / "settings-live.save"));
        EXPECT_FALSE(store->LoadPrefs().has_value()) << "the live copy is not the prefs slot";
        const auto live = store->LoadLivePrefs();
        ASSERT_TRUE(live.has_value());
        EXPECT_EQ(*live, SomePrefs());

        ASSERT_TRUE(store->SavePrefs(MahjongPrefsSave{}));
        EXPECT_FALSE(BECore::Tests::PathExists(folder / "settings-live.save"));

        PutBytes("settings-live.save", "garbage");
        const auto broken = store->LoadLivePrefs();
        ASSERT_FALSE(broken.has_value());
        EXPECT_EQ(broken.error().kind, SaveProblemKind::Broken);
    }

    TEST_F(MatchSaveStoreTest, ALeftoverTemporaryFileIsNotASave) {
        ASSERT_TRUE(store->Open(folder));
        PutBytes("match.save.tmp", "half a write");
        const auto loaded = store->LoadMatch();
        ASSERT_FALSE(loaded.has_value());
        EXPECT_EQ(loaded.error().kind, SaveProblemKind::Missing);
        EXPECT_TRUE(store->SaveMatch(PlayedEvents()));
        EXPECT_TRUE(store->LoadMatch().has_value());
    }

    TEST_F(MatchSaveStoreTest, WithAnEmptyFolderSavingIsOffAndEveryCallDoesNothing) {
        EXPECT_FALSE(store->Open(Path()));
        EXPECT_FALSE(store->IsOn());
        EXPECT_FALSE(store->SaveMatch(PlayedEvents()));
        EXPECT_FALSE(store->SavePrefs(SomePrefs()));
        EXPECT_FALSE(store->SaveLiveMatch(PlayedEvents()));
        EXPECT_FALSE(store->SaveLivePrefs(SomePrefs()));
        store->ClearMatch();
        store->ClearLiveMatch();
        const auto liveMatch = store->LoadLiveMatch();
        ASSERT_FALSE(liveMatch.has_value());
        EXPECT_EQ(liveMatch.error().kind, SaveProblemKind::Missing);
        const auto livePrefs = store->LoadLivePrefs();
        ASSERT_FALSE(livePrefs.has_value());
        EXPECT_EQ(livePrefs.error().kind, SaveProblemKind::Missing);
        const auto match = store->LoadMatch();
        ASSERT_FALSE(match.has_value());
        EXPECT_EQ(match.error().kind, SaveProblemKind::Missing);
        ASSERT_FALSE(store->LoadPrefs().has_value());
        EXPECT_FALSE(BECore::Tests::PathExists(folder));
    }

    TEST_F(MatchSaveStoreTest, AFolderThatIsAFileSwitchesSavingOffWithoutFailing) {
        BECore::Tests::WriteFile(folder, "in the way");
        EXPECT_FALSE(store->Open(folder));
        EXPECT_FALSE(store->Open(folder));  // asked again: still off, nothing thrown
        EXPECT_FALSE(store->IsOn());
        EXPECT_FALSE(store->SaveMatch(PlayedEvents()));
        EXPECT_FALSE(store->LoadMatch().has_value());
        EXPECT_TRUE(store->Open(folder.Parent() / "other"));  // another folder works
        EXPECT_TRUE(store->SaveMatch(PlayedEvents()));
    }

    TEST_F(MatchSaveStoreTest, TheOnlineSlotKeepsTheNameAndTheSessionAndIsASlotOfItsOwn) {
        ASSERT_TRUE(store->Open(folder));
        const auto missing = store->LoadOnline();
        ASSERT_FALSE(missing.has_value());
        EXPECT_EQ(missing.error().kind, SaveProblemKind::Missing);

        ASSERT_TRUE(store->SaveOnline(MakeOnlineSave("Ann", SomeSession())));
        EXPECT_TRUE(BECore::Tests::PathExists(folder / "online.save"));
        const auto loaded = store->LoadOnline();
        ASSERT_TRUE(loaded.has_value());
        EXPECT_EQ(loaded->name, "Ann");
        EXPECT_TRUE(loaded->session.url == kUrl);
        EXPECT_TRUE(loaded->session.room == kRoom);
        EXPECT_TRUE(loaded->session.token == kToken);  // compared, never printed: it is a secret
        EXPECT_FALSE(store->LoadMatch().has_value());
        EXPECT_FALSE(store->LoadPrefs().has_value());

        ASSERT_TRUE(store->SaveOnline(MakeOnlineSave("Анна", RoomSession{})));  // a name alone: no room is kept
        const auto nameOnly = store->LoadOnline();
        ASSERT_TRUE(nameOnly.has_value());
        EXPECT_EQ(nameOnly->name, "Анна");
        EXPECT_FALSE(nameOnly->session.IsValid());

        store->ClearOnline();
        EXPECT_FALSE(BECore::Tests::PathExists(folder / "online.save"));
        const auto cleared = store->LoadOnline();
        ASSERT_FALSE(cleared.has_value());
        EXPECT_EQ(cleared.error().kind, SaveProblemKind::Missing);
    }

    TEST_F(MatchSaveStoreTest, AnOnlineSlotThatIsNotARoomAndATokenIsBrokenAndNeverNamesTheToken) {
        ASSERT_TRUE(store->Open(folder));
        const auto expectBroken = [&](const MahjongOnlineSave& save) {
            PutOnline(save);
            const auto loaded = store->LoadOnline();
            ASSERT_FALSE(loaded.has_value());
            EXPECT_EQ(loaded.error().kind, SaveProblemKind::Broken);
            EXPECT_FALSE(loaded.error().detail.empty());
            EXPECT_EQ(loaded.error().detail.find(kToken.data()), String::npos);
        };

        MahjongOnlineSave save = MakeOnlineSave("Ann", SomeSession());
        const String good = save.session;

        save.session = "{\"url\":\"ws://x\"";  // not JSON
        expectBroken(save);
        save.session = "[1, 2]";  // JSON, not a session
        expectBroken(save);

        constexpr size_t kDeepSession = 10000;  // far past `kMaxJsonNesting`; refused by its depth before it is parsed
        save.session.clear();
        save.session.append(kDeepSession, '[');
        expectBroken(save);
        const auto deep = store->LoadOnline();
        ASSERT_FALSE(deep.has_value());
        EXPECT_NE(deep.error().detail.find("nested too deep"), String::npos) << deep.error().detail.c_str();

        RoomSession badToken = SomeSession();
        badToken.token = "TOKEN";  // not of the form a room hands out
        save = MakeOnlineSave("Ann", badToken);
        expectBroken(save);

        RoomSession badRoom = SomeSession();
        badRoom.room = "NOT A CODE";
        save = MakeOnlineSave("Ann", badRoom);
        expectBroken(save);

        save.session = good;
        save.name = "\n";  // a name no room accepts
        expectBroken(save);

        save.name = "Ann";
        PutOnline(save);
        EXPECT_TRUE(store->LoadOnline().has_value());  // and a good one after all of that is read again

        PutBytes("online.save", "garbage");
        const auto garbage = store->LoadOnline();
        ASSERT_FALSE(garbage.has_value());
        EXPECT_EQ(garbage.error().kind, SaveProblemKind::Broken);
    }

    TEST_F(MatchSaveStoreTest, WithSavingOffTheOnlineSlotDoesNothing) {
        EXPECT_FALSE(store->Open(Path()));
        EXPECT_FALSE(store->SaveOnline(MakeOnlineSave("Ann", SomeSession())));
        store->ClearOnline();
        const auto off = store->LoadOnline();
        ASSERT_FALSE(off.has_value());
        EXPECT_EQ(off.error().kind, SaveProblemKind::Missing);
    }

    TEST_F(MatchSaveStoreTest, TheTutorialSlotKeepsTheProgressAndIsASlotOfItsOwn) {
        ASSERT_TRUE(store->Open(folder));
        const auto missing = store->LoadTutorial();
        ASSERT_FALSE(missing.has_value());
        EXPECT_EQ(missing.error().kind, SaveProblemKind::Missing);

        MahjongTutorialSave save;
        TutorialRecorderRun run(save.progress);
        ASSERT_TRUE(run.runner.Start(TutorialStepNames::offer).has_value());
        ASSERT_TRUE(run.runner.Skip());
        ASSERT_TRUE(run.runner.Start(TutorialStepNames::firstHand).has_value());
        run.runner.Stop();
        ASSERT_TRUE(store->SaveTutorial(save));

        const auto loaded = store->LoadTutorial();
        ASSERT_TRUE(loaded.has_value()) << loaded.error().detail.c_str();
        const TutorialRecord* offer = loaded->progress.Find(TutorialStepNames::offer);
        const TutorialRecord* hand = loaded->progress.Find(TutorialStepNames::firstHand);
        ASSERT_TRUE(offer != nullptr && hand != nullptr);
        EXPECT_EQ(offer->state, TutorialRecordState::Skipped);
        EXPECT_EQ(hand->state, TutorialRecordState::InProgress);
        EXPECT_EQ(hand->step, save.progress.Find(TutorialStepNames::firstHand)->step);
        EXPECT_FALSE(store->LoadPrefs().has_value()) << "no other slot is written";
        EXPECT_FALSE(store->LoadMatch().has_value());

        PutBytes("tutorial.save", "not a save");
        const auto broken = store->LoadTutorial();
        ASSERT_FALSE(broken.has_value());
        EXPECT_EQ(broken.error().kind, SaveProblemKind::Broken);

        FileSystem fileSystem;
        MatchSaveStore off{fileSystem};
        EXPECT_FALSE(off.SaveTutorial(save));
        EXPECT_FALSE(off.LoadTutorial().has_value());
    }

    TEST(MatchSaveDirectoryTest, TheDefaultFolderIsSavesOrTheEnvironmentAndThePersistentOneInTheBrowser) {
        EXPECT_EQ(DefaultMatchSaveDirectory(false, nullptr), Path("saves"));
        EXPECT_EQ(DefaultMatchSaveDirectory(false, "elsewhere"), Path("elsewhere"));
        EXPECT_TRUE(DefaultMatchSaveDirectory(false, "").Empty()) << "an empty value switches saving off";
        const Path persistent(kWebSaveDirectory);
        EXPECT_EQ(DefaultMatchSaveDirectory(true, nullptr), persistent);
        EXPECT_EQ(DefaultMatchSaveDirectory(true, "elsewhere"), persistent) << "the browser has no environment, whatever it says";
        EXPECT_EQ(DefaultMatchSaveDirectory(true, ""), persistent);
    }

    TEST(MatchSaveDirectoryTest, TheProcessWideFolderCanBeChangedAndSwitchedOff) {
        const Path before = MatchSaveDirectory();
        SetMatchSaveDirectory("somewhere");
        EXPECT_EQ(MatchSaveDirectory(), Path("somewhere"));
        SetMatchSaveDirectory(Path());
        EXPECT_TRUE(MatchSaveDirectory().Empty());
        SetMatchSaveDirectory(before);
    }

    TEST(MatchSaveStorageTest, OnlyAStorageThatIsNotRememberedForgetsTheSaves) {
        EXPECT_TRUE(SaveStorageRemembers(SaveStorageState::NotApplicable));
        EXPECT_TRUE(SaveStorageRemembers(SaveStorageState::Persistent));
        EXPECT_FALSE(SaveStorageRemembers(SaveStorageState::NotRemembered));
    }

    TEST(MatchSaveStorageTest, TheStorageStateIsTheEnginesUnlessATestPlaysOne) {
        EXPECT_EQ(MatchSaveStorage(), SaveStorageState::NotApplicable) << "a desktop build keeps its own folder";
        SetMatchSaveStorage(SaveStorageState::NotRemembered);
        EXPECT_EQ(MatchSaveStorage(), SaveStorageState::NotRemembered);
        SetMatchSaveStorage(SaveStorageState::Persistent);
        EXPECT_EQ(MatchSaveStorage(), SaveStorageState::Persistent);
        SetMatchSaveStorage(std::nullopt);
        EXPECT_EQ(MatchSaveStorage(), SaveStorageState::NotApplicable);
    }

}  // namespace BECore::Mahjong::Tests
