#include <Mahjong/Table/HandBoardView.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>

/// The view the item board is given of the viewer's hand: its keys, its faces and its states, with no scene.
namespace BECore::Mahjong::Tests {

    namespace {

        BoardView ViewOf(const Vector<Tile>& concealed, bool faceUp, const Vector<HandTileMarks>& marks = {}, const TileBackSet& backs = kTileBackSets[0]) {
            BoardView view;
            WriteHandBoardView({.concealed = {concealed.data(), concealed.size()}, .marks = {marks.data(), marks.size()}, .faceUp = faceUp, .backs = &backs}, view);
            return view;
        }

        const BoardViewItem* ItemOf(const BoardView& view, uint32_t key) {
            for (const BoardViewItem& item : view.items) {
                if (item.key == key) {
                    return &item;
                }
            }
            return nullptr;
        }

    }  // namespace

    TEST(HandBoardViewTest, ATileKeepsItsKeyThroughADiscardAndTheCopiesOfATileHaveKeysOfTheirOwn) {
        const Vector<Tile> before{T("1p"), T("5p"), T("5p"), T("9s")};
        const Vector<Tile> after{T("1p"), T("5p"), T("9s")};
        const BoardView was = ViewOf(before, true);
        const BoardView now = ViewOf(after, true);

        ASSERT_EQ(was.items.size(), 4u);
        Set<uint32_t> keys;
        for (const BoardViewItem& item : was.items) {
            EXPECT_NE(item.key, 0u);
            EXPECT_TRUE(keys.insert(item.key).second) << "a key twice";
        }
        for (const BoardViewItem& item : now.items) {
            const BoardViewItem* former = ItemOf(was, item.key);
            ASSERT_NE(former, nullptr) << "a discard adds no key";
            EXPECT_EQ(former->face, item.face);
        }
        EXPECT_EQ(now.items[2].key, was.items[3].key) << "the tile that shifts is the same item";
        EXPECT_EQ(now.items[2].index, 2);
    }

    TEST(HandBoardViewTest, ARedFiveHasItsOwnFaceAndTheKeyOfACopyOfTheFive) {
        const BoardView view = ViewOf({T("5p"), T("0p"), T("0s"), T("0m")}, true);
        ASSERT_EQ(view.items.size(), 4u);
        EXPECT_EQ(view.items[0].face, "5p"_intern);
        EXPECT_EQ(view.items[1].face, "0p"_intern);
        EXPECT_EQ(view.items[2].face, "0s"_intern);
        EXPECT_EQ(view.items[3].face, "0m"_intern);
        EXPECT_EQ(view.items[1].key, view.items[0].key + 1);
    }

    TEST(HandBoardViewTest, AFaceDownHandNamesNoTile) {
        const BoardView one = ViewOf({T("1p"), T("5p"), T("9s")}, false);
        const BoardView other = ViewOf({T("Ew"), T("Rd"), T("Rd")}, false);
        ASSERT_EQ(one.items.size(), 3u);
        ASSERT_EQ(other.items.size(), 3u);
        const BoardView faces = ViewOf({T("1p"), T("5p"), T("9s")}, true);
        for (size_t i = 0; i < one.items.size(); ++i) {
            EXPECT_EQ(one.items[i].key, other.items[i].key);
            EXPECT_EQ(one.items[i].face, "Back"_intern);
            EXPECT_EQ(other.items[i].face, "Back"_intern);
            for (const BoardViewItem& up : faces.items) {
                EXPECT_NE(one.items[i].key, up.key) << "a back shares no key with a face";
            }
        }
        EXPECT_EQ(ViewOf({T("1p")}, false, {}, kTileBackSets[1]).items.front().face, "Back_navy"_intern);
    }

    TEST(HandBoardViewTest, TheMarksAreViewStatesAndTheRaisedTileStandsInAZoneOfItsOwn) {
        Vector<HandTileMarks> marks(3);
        marks[0].drawn = true;
        marks[0].wind = WindMark::Both;
        marks[2].raised = true;
        const BoardView view = ViewOf({T("1p"), T("5p"), T("9s")}, true, marks);

        ASSERT_EQ(view.items.size(), 3u);
        const BoardViewItem& first = view.items[0];
        EXPECT_EQ(first.zone, HandBoardZones::hand);
        ASSERT_EQ(first.states.size(), 2u);
        EXPECT_EQ(first.states[0], "drawn"_intern);
        EXPECT_EQ(first.states[1], "windBoth"_intern);
        EXPECT_TRUE(view.items[1].states.empty());
        EXPECT_EQ(view.items[2].zone, HandBoardZones::raised);
        EXPECT_EQ(view.items[2].index, 0);
    }

    TEST(HandBoardViewTest, AnUnchangedHandIsNotWrittenAgain) {
        const Vector<Tile> concealed{T("1p"), T("5p")};
        const HandBoardInput input{.concealed = {concealed.data(), concealed.size()}, .faceUp = true};
        BoardView view;
        EXPECT_TRUE(WriteHandBoardView(input, view));
        EXPECT_FALSE(WriteHandBoardView(input, view));
    }

}  // namespace BECore::Mahjong::Tests
