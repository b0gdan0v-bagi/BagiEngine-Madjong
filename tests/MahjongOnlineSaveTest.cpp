#include <BECore/GameManager/CoreManager.h>
#include <BECore/Reflection/DataAccessor.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <gtest/gtest.h>
#include <tests/MahjongGameOnlineTestSupport.h>
#include <tests/StringsTestSupport.h>

namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr const char* kFolderPrefix = "BagiMahjongOnlineSaveTest";
        constexpr const char* kOnlineFile = "online.save";

        class MahjongOnlineSaveTest : public MahjongGameOnlineFixture {
        protected:
            void SetUp() override {
                EXPECT_TRUE(LoadShippedStrings(CoreManager::GetUIStrings()).empty());
                folder = TestTempDirectory(kFolderPrefix);
                RemoveDirectory(folder);
                SetMatchSaveDirectory(folder);
            }

            void TearDown() override {
                SetMatchSaveDirectory(Path());
                RemoveDirectory(folder);
                CoreManager::GetUIStrings().Clear();
            }

            /// The state of the slot as the next game would read it, or the problem.
            std::expected<OnlineValues, SaveProblem> Slot() const {
                MatchSaveStore store(CoreManager::GetFileSystem());
                EXPECT_TRUE(store.Open(folder));
                return store.LoadOnline();
            }

            void WriteSlot(const MahjongOnlineSave& save) const {
                MatchSaveStore store(CoreManager::GetFileSystem());
                ASSERT_TRUE(store.Open(folder));
                ASSERT_TRUE(store.SaveOnline(save));
            }

            Path folder;
        };

        RoomSession SomeSession() {
            RoomSession session;
            session.url = kUrl;
            session.room = "K7M4Q";
            session.token = "00112233445566778899aabbccddeeff";
            return session;
        }

    }  // namespace

    TEST_F(MahjongOnlineSaveTest, TheGameStartsWithTheStoredNameAndSession) {
        WriteSlot(MakeOnlineSave("Анна", SomeSession()));
        IntrusivePtr<MahjongGame> game = StartedGame();
        EXPECT_EQ(game->StoredOnline().name, "Анна");
        EXPECT_TRUE(game->StoredOnline().session.IsValid());
        EXPECT_TRUE(game->StoredOnline().session.url == kUrl);
        EXPECT_TRUE(game->StoredOnline().session.room == "K7M4Q");
        EXPECT_TRUE(game->StoredOnline().session.token == SomeSession().token);  // compared, never printed
        EXPECT_EQ(game->FindOnline(), nullptr) << "reading the slot makes no client";
    }

    TEST_F(MahjongOnlineSaveTest, ASlotThatCannotBeUsedAppliesNothingAndStaysOnDisk) {
        RoomSession badToken = SomeSession();
        badToken.token = "short";
        WriteSlot(MakeOnlineSave("Ann", badToken));
        IntrusivePtr<MahjongGame> game = StartedGame();
        EXPECT_TRUE(game->StoredOnline().name.empty()) << "not even the name of a broken slot applies";
        EXPECT_FALSE(game->StoredOnline().session.IsValid());
        EXPECT_TRUE(game->IsSetupOpen()) << "the game plays on";
        game->FlushSave();
        EXPECT_TRUE(PathExists(folder / kOnlineFile)) << "the file stays until a choice replaces it";
        const std::expected<OnlineValues, SaveProblem> broken = Slot();
        ASSERT_FALSE(broken.has_value());
        EXPECT_EQ(broken.error().kind, SaveProblemKind::Broken);
    }

    TEST_F(MahjongOnlineSaveTest, ARoomIsKeptWhenTheClientKeepsItAndForgottenWhenItDoesNot) {
        IntrusivePtr<MahjongGame> game = StartedGame();
        game->SetOnlineName("Ann");
        game->FlushSave();
        ASSERT_TRUE(Slot().has_value());
        EXPECT_EQ(Slot()->name, "Ann");
        EXPECT_FALSE(Slot()->session.IsValid());

        ASSERT_TRUE(game->GetOnline().Host(kUrl, "Ann", OnlineRoomOptions{kShortMatchHands, kMinLevel}));
        ASSERT_TRUE(Pump(*game, [&] { return InStage(*game, OnlineStage::Lobby); }));
        game->FlushSave();
        const std::expected<OnlineValues, SaveProblem> kept = Slot();
        ASSERT_TRUE(kept.has_value());
        EXPECT_EQ(kept->name, "Ann");
        EXPECT_TRUE(kept->session.IsValid());
        EXPECT_TRUE(kept->session.room == game->GetOnline().Room());
        EXPECT_TRUE(kept->session.token == game->GetOnline().SessionToKeep().token);
        EXPECT_TRUE(game->StoredOnline().session.token == kept->session.token) << "the game follows the client";

        ASSERT_TRUE(game->GetOnline().Leave());
        ASSERT_TRUE(Pump(*game, [&] { return !game->GetOnline().SessionToKeep().IsValid(); }));
        game->FlushSave();
        const std::expected<OnlineValues, SaveProblem> forgotten = Slot();
        ASSERT_TRUE(forgotten.has_value());
        EXPECT_EQ(forgotten->name, "Ann") << "the name stays";
        EXPECT_FALSE(forgotten->session.IsValid()) << "the token is gone from the file";
        EXPECT_FALSE(game->StoredOnline().session.IsValid());
    }

    TEST_F(MahjongOnlineSaveTest, TheSlotIsRemovedWhenThereIsNeitherNameNorSession) {
        IntrusivePtr<MahjongGame> game = StartedGame();
        game->SetOnlineName("Ann");
        game->FlushSave();
        ASSERT_TRUE(PathExists(folder / kOnlineFile));
        game->SetOnlineName("");
        game->FlushSave();
        EXPECT_FALSE(PathExists(folder / kOnlineFile));
    }

    TEST_F(MahjongOnlineSaveTest, ATurnTimeThatIsNotTheDefaultIsKeptAndKeepsTheSlotByItself) {
        {
            IntrusivePtr<MahjongGame> game = StartedGame();
            EXPECT_EQ(game->StoredOnline().turnLimitSeconds, kDefaultTurnLimitSeconds);
            game->SetOnlineTurnLimit(45);  // not offered
            game->FlushSave();
            EXPECT_FALSE(PathExists(folder / kOnlineFile));
            game->SetOnlineTurnLimit(0);
            game->FlushSave();
            const std::expected<OnlineValues, SaveProblem> kept = Slot();
            ASSERT_TRUE(kept.has_value());
            EXPECT_EQ(kept->turnLimitSeconds, 0);
            EXPECT_TRUE(kept->name.empty());
            game->Stop();
        }

        IntrusivePtr<MahjongGame> again = StartedGame();
        EXPECT_EQ(again->StoredOnline().turnLimitSeconds, 0);
        again->SetOnlineTurnLimit(kDefaultTurnLimitSeconds);
        again->FlushSave();
        EXPECT_FALSE(PathExists(folder / kOnlineFile)) << "the default is nothing to keep";
    }

    TEST_F(MahjongOnlineSaveTest, ASlotWithoutATurnTimeOrWithOneNobodyOffersReadsTheDefaultAndKeepsTheSession) {
        const MahjongOnlineSave kept = MakeOnlineSave("Ann", SomeSession(), 45);
        WriteSlot(kept);
        std::expected<OnlineValues, SaveProblem> loaded = Slot();
        ASSERT_TRUE(loaded.has_value());
        EXPECT_EQ(loaded->turnLimitSeconds, kDefaultTurnLimitSeconds);
        EXPECT_TRUE(loaded->session.token == SomeSession().token);

        // The slot as a build without the choice wrote it
        {
            SaveGameService service(CoreManager::GetFileSystem());
            ASSERT_TRUE(service.Initialize(folder));
            const FunctionRef<void(ISerializer&)> writeOlder = [&kept](ISerializer& serializer) {
                Ser::Save(serializer, kept.name, "name");
                Ser::Save(serializer, kept.session, "session");
            };
            ASSERT_TRUE(service.Save(kOnlineSlot, kMahjongSaveSchema, writeOlder).has_value());
        }
        loaded = Slot();
        ASSERT_TRUE(loaded.has_value());
        EXPECT_EQ(loaded->turnLimitSeconds, kDefaultTurnLimitSeconds);
        EXPECT_EQ(loaded->name, "Ann");
        EXPECT_TRUE(loaded->session.token == SomeSession().token);
    }

    TEST_F(MahjongOnlineSaveTest, TheSameFlushWritesNothingTwice) {
        IntrusivePtr<MahjongGame> game = StartedGame();
        game->FlushSave();
        EXPECT_FALSE(PathExists(folder / kOnlineFile)) << "nothing chosen, nothing written";
        game->SetOnlineName("Ann");
        game->FlushSave();
        ASSERT_TRUE(PathExists(folder / kOnlineFile));

        RemoveFileIfPresent(folder / kOnlineFile);
        game->FlushSave();
        EXPECT_FALSE(PathExists(folder / kOnlineFile)) << "the name did not move: no second write";
        game->SetOnlineName("Ann");
        game->FlushSave();
        EXPECT_FALSE(PathExists(folder / kOnlineFile)) << "the same name is no move";
        game->SetOnlineName("Bob");
        game->FlushSave();
        EXPECT_TRUE(PathExists(folder / kOnlineFile));

        const std::expected<OnlineValues, SaveProblem> loaded = Slot();
        ASSERT_TRUE(loaded.has_value());
        EXPECT_EQ(loaded->name, "Bob");
    }

    TEST_F(MahjongOnlineSaveTest, AStoredSessionBringsThePlayerBackAfterTheGameObjectIsMadeAgain) {
        String room;
        {
            IntrusivePtr<MahjongGame> game = StartedGame();
            ASSERT_TRUE(game->GetOnline().Host(kUrl, "Ann", OnlineRoomOptions{kShortMatchHands, kMinLevel}));
            ASSERT_TRUE(Pump(*game, [&] { return InStage(*game, OnlineStage::Lobby); }));
            room.assign(game->GetOnline().Room().c_str(), game->GetOnline().Room().size());
            ASSERT_TRUE(game->GetOnline().Start());  // a room in the lobby is gone with its last member; a started one holds the seat
            ASSERT_TRUE(Pump(*game, [&] { return InStage(*game, OnlineStage::Game); }));
            game->Stop();  // writes the slot, as closing the game does
        }
        links.links.clear();

        IntrusivePtr<MahjongGame> again = StartedGame();
        ASSERT_TRUE(again->StoredOnline().session.IsValid());
        EXPECT_TRUE(again->StoredOnline().session.room == room.c_str());
        ASSERT_TRUE(again->GetOnline().Resume(again->StoredOnline().session));
        EXPECT_TRUE(Pump(*again, [&] { return InStage(*again, OnlineStage::Game); })) << "the stored token is the one the room knows";
        EXPECT_TRUE(again->GetOnline().Room() == room.c_str());
        ExpectJudgedClean(world.Judge());
    }

}  // namespace BECore::Mahjong::Tests
