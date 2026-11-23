#include <Common/TempPath.h>
#include <Mahjong/Game/TableSession.h>
#include <Mahjong/MatchLogJson.h>
#include <Mahjong/Save/MatchSaveStore.h>
#include <gtest/gtest.h>

namespace BECore::Mahjong::Tests {

    namespace fs = std::filesystem;

    namespace {

        constexpr uint32_t kSeed = 9;
        constexpr const char* kFolderPrefix = "BagiMahjongSaveStoreTest";
        constexpr StringView kRoom = "K7M4Q";
        constexpr StringView kToken = "00112233445566778899aabbccddeeff";
        constexpr StringView kUrl = "ws://rooms.test:8080";
        constexpr SeatSetup kAllComputers{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer};

        /// The saved events of a short stretch of a match: the start, a whole hand of computers, its settlement and the first moves of the next.
        Vector<MatchLogEvent> PlayedEvents() {
            Match match;
            TableSession session(match);
            MatchRecorder recorder;
            session.SetLogSink(&recorder);
            MahjongSettings settings;
            settings.handsPerMatch = kShortMatchHands;
            EXPECT_TRUE(session.StartMatch(settings, kSeed, kAllComputers, ComputerLevel::Easy).has_value());
            session.RunComputers();
            EXPECT_TRUE(session.NextHand().has_value());
            for (int step = 0; step < 5; ++step) {
                EXPECT_TRUE(session.StepComputer().has_value());
            }
            return recorder.Events();
        }

        MahjongPrefsSave SomePrefs() {
            return MakePrefs("ru", false, SeatSetup{SeatKind::Person, SeatKind::Person, SeatKind::Computer, SeatKind::Computer}, kShortMatchHands, ComputerLevel::Easy);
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
                fs::remove_all(_base);
                fs::create_directories(_base);
                folder = _base / "saves";
                store = MakeUnique<MatchSaveStore>(_fileSystem);
            }

            void TearDown() override {
                store.reset();
                std::error_code error;
                fs::remove_all(_base, error);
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

            void PutBytes(const char* name, const String& bytes) const {
                fs::create_directories(folder);
                std::ofstream file(folder / name, std::ios::binary);
                file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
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
                std::ifstream file(folder / name, std::ios::binary);  //-NoStd: a test reads the bytes the store wrote
                std::stringstream bytes;
                bytes << file.rdbuf();
                return FromStdString(bytes.str());
            }

            fs::path folder;
            UniquePtr<MatchSaveStore> store;

        private:
            fs::path _base;
            FileSystem _fileSystem;
        };

    }  // namespace

    TEST_F(MatchSaveStoreTest, AMatchSurvivesTheRoundTrip) {
        const Vector<MatchLogEvent> events = PlayedEvents();
        ASSERT_TRUE(store->Open(folder));
        EXPECT_TRUE(store->IsOn());
        ASSERT_TRUE(store->SaveMatch(events));
        EXPECT_TRUE(fs::exists(folder / "match.save"));

        const auto loaded = store->LoadMatch();
        ASSERT_TRUE(loaded.has_value());
        ASSERT_EQ(loaded->size(), events.size());
        for (size_t index = 0; index < events.size(); ++index) {
            EXPECT_EQ((*loaded)[index].kind, events[index].kind) << index;
        }
        EXPECT_EQ(loaded->front().seed, kSeed);
        EXPECT_EQ(loaded->front().levels, UniformLevels(ComputerLevel::Easy));

        store->ClearMatch();
        EXPECT_FALSE(fs::exists(folder / "match.save"));
        const auto gone = store->LoadMatch();
        ASSERT_FALSE(gone.has_value());
        EXPECT_EQ(gone.error().kind, SaveProblemKind::Missing);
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
        EXPECT_TRUE(fs::exists(folder / "settings.save"));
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
        EXPECT_FALSE(store->Open(fs::path()));
        EXPECT_FALSE(store->IsOn());
        EXPECT_FALSE(store->SaveMatch(PlayedEvents()));
        EXPECT_FALSE(store->SavePrefs(SomePrefs()));
        store->ClearMatch();
        ASSERT_FALSE(store->LoadMatch().has_value());
        EXPECT_EQ(store->LoadMatch().error().kind, SaveProblemKind::Missing);
        ASSERT_FALSE(store->LoadPrefs().has_value());
        EXPECT_FALSE(fs::exists(folder));
    }

    TEST_F(MatchSaveStoreTest, AFolderThatIsAFileSwitchesSavingOffWithoutFailing) {
        fs::create_directories(folder.parent_path());
        std::ofstream(folder) << "in the way";
        EXPECT_FALSE(store->Open(folder));
        EXPECT_FALSE(store->Open(folder));  // asked again: still off, nothing thrown
        EXPECT_FALSE(store->IsOn());
        EXPECT_FALSE(store->SaveMatch(PlayedEvents()));
        EXPECT_FALSE(store->LoadMatch().has_value());
        EXPECT_TRUE(store->Open(folder.parent_path() / "other"));  // another folder works
        EXPECT_TRUE(store->SaveMatch(PlayedEvents()));
    }

    TEST_F(MatchSaveStoreTest, TheOnlineSlotKeepsTheNameAndTheSessionAndIsASlotOfItsOwn) {
        ASSERT_TRUE(store->Open(folder));
        const auto missing = store->LoadOnline();
        ASSERT_FALSE(missing.has_value());
        EXPECT_EQ(missing.error().kind, SaveProblemKind::Missing);

        ASSERT_TRUE(store->SaveOnline(MakeOnlineSave("Ann", SomeSession())));
        EXPECT_TRUE(fs::exists(folder / "online.save"));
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
        EXPECT_FALSE(fs::exists(folder / "online.save"));
        EXPECT_EQ(store->LoadOnline().error().kind, SaveProblemKind::Missing);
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
        ASSERT_FALSE(store->LoadOnline().has_value());
        EXPECT_EQ(store->LoadOnline().error().kind, SaveProblemKind::Broken);
    }

    TEST_F(MatchSaveStoreTest, WithSavingOffTheOnlineSlotDoesNothing) {
        EXPECT_FALSE(store->Open(fs::path()));
        EXPECT_FALSE(store->SaveOnline(MakeOnlineSave("Ann", SomeSession())));
        store->ClearOnline();
        ASSERT_FALSE(store->LoadOnline().has_value());
        EXPECT_EQ(store->LoadOnline().error().kind, SaveProblemKind::Missing);
    }

    TEST(MatchSaveDirectoryTest, TheDefaultFolderIsSavesOrTheEnvironmentAndThePersistentOneInTheBrowser) {
        EXPECT_EQ(DefaultMatchSaveDirectory(false, nullptr), fs::path("saves"));
        EXPECT_EQ(DefaultMatchSaveDirectory(false, "elsewhere"), fs::path("elsewhere"));
        EXPECT_TRUE(DefaultMatchSaveDirectory(false, "").empty()) << "an empty value switches saving off";
        const fs::path persistent(kWebSaveDirectory.begin(), kWebSaveDirectory.end());
        EXPECT_EQ(DefaultMatchSaveDirectory(true, nullptr), persistent);
        EXPECT_EQ(DefaultMatchSaveDirectory(true, "elsewhere"), persistent) << "the browser has no environment, whatever it says";
        EXPECT_EQ(DefaultMatchSaveDirectory(true, ""), persistent);
    }

    TEST(MatchSaveDirectoryTest, TheProcessWideFolderCanBeChangedAndSwitchedOff) {
        const fs::path before = MatchSaveDirectory();
        SetMatchSaveDirectory("somewhere");
        EXPECT_EQ(MatchSaveDirectory(), fs::path("somewhere"));
        SetMatchSaveDirectory(fs::path());
        EXPECT_TRUE(MatchSaveDirectory().empty());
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
