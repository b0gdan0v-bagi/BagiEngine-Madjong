#include <Mahjong/Table/TableLayoutPoll.h>
#include <gtest/gtest.h>
#include <tests/ShippedTableLayout.h>

namespace BECore::Mahjong::Tests {

    namespace {

        constexpr float kInterval = 0.5f;
        constexpr double kHalfInterval = 0.25;

        uint64_t PrintOf(const char* xml) {
            pugi::xml_document document;
            EXPECT_TRUE(document.load_string(xml)) << xml;
            return FingerprintOfXml(document.first_child());
        }

        TableLayoutPoll::Stamp StampAt(int ticks) {
            return TableLayoutPoll::Stamp(TableLayoutPoll::Stamp::duration(ticks));
        }

    }  // namespace

    TEST(TableLayoutPollTest, ALookIsDueOncePerIntervalOfTheClockItIsGiven) {
        TableLayoutPoll poll;
        poll.Begin(10.0);
        EXPECT_FALSE(poll.Due(10.0 + kHalfInterval, kInterval));
        EXPECT_TRUE(poll.Due(10.0 + kInterval, kInterval));
        EXPECT_FALSE(poll.Due(10.0 + kInterval + kHalfInterval, kInterval)) << "a look starts the next interval";
        EXPECT_TRUE(poll.Due(10.0 + 2.0 * kInterval, kInterval));
    }

    TEST(TableLayoutPollTest, AClockThatWentBackLooksAtOnce) {
        TableLayoutPoll poll;
        poll.Begin(100.0);
        EXPECT_TRUE(poll.Due(0.0, kInterval));
        EXPECT_FALSE(poll.Due(kHalfInterval, kInterval));
    }

    TEST(TableLayoutPollTest, AStampIsNewUntilItIsKeptAndANewOneIsNewAgain) {
        TableLayoutPoll poll;
        EXPECT_TRUE(poll.StampIsNew(StampAt(1)));
        poll.KeepStamp(StampAt(1));
        EXPECT_FALSE(poll.StampIsNew(StampAt(1)));
        EXPECT_TRUE(poll.StampIsNew(StampAt(2)));
    }

    TEST(TableLayoutPollTest, AFileThatCannotBeAskedIsNeverNew) {
        TableLayoutPoll poll;
        EXPECT_FALSE(poll.StampIsNew(std::nullopt));
        poll.KeepStamp(StampAt(1));
        EXPECT_FALSE(poll.StampIsNew(std::nullopt));
    }

    TEST(TableLayoutPollTest, ADocumentIsMovedUntilItIsKeptAndAnEditMovesItAgain) {
        const uint64_t before = PrintOf("<TableLayout><Shape name=\"Landscape\" x=\"0.1\"/></TableLayout>");
        const uint64_t edited = PrintOf("<TableLayout><Shape name=\"Landscape\" x=\"0.2\"/></TableLayout>");
        TableLayoutPoll poll;
        EXPECT_TRUE(poll.DocumentMoved(before)) << "none was offered yet";
        poll.KeepPrint(before);
        EXPECT_FALSE(poll.DocumentMoved(before));
        EXPECT_TRUE(poll.DocumentMoved(edited));
    }

    TEST(TableLayoutPollTest, TheFingerprintSeesEveryPartOfTheDocument) {
        const uint64_t base = PrintOf("<A a=\"1\"><B b=\"2\">text</B></A>");
        EXPECT_EQ(PrintOf("<A a=\"1\"><B b=\"2\">text</B></A>"), base);
        EXPECT_NE(PrintOf("<A a=\"1\"><B b=\"3\">text</B></A>"), base) << "an attribute value";
        EXPECT_NE(PrintOf("<A a=\"1\"><B c=\"2\">text</B></A>"), base) << "an attribute name";
        EXPECT_NE(PrintOf("<A a=\"1\"><B b=\"2\">other</B></A>"), base) << "the text";
        EXPECT_NE(PrintOf("<A a=\"1\"><C b=\"2\">text</C></A>"), base) << "an element name";
        EXPECT_NE(PrintOf("<A a=\"1\"><B b=\"2\">text</B><B/></A>"), base) << "an element added";
        EXPECT_NE(PrintOf("<A a=\"1\"><B b=\"2\"/>text</A>"), base) << "the same parts nested otherwise";
    }

    TEST(TableLayoutPollTest, TheShippedFileReadTwiceIsTheSameDocumentAndTheFileHasAStamp) {
        pugi::xml_document first;
        pugi::xml_document second;
        ASSERT_TRUE(LoadShippedTableLayoutDocument(first));
        ASSERT_TRUE(LoadShippedTableLayoutDocument(second));
        EXPECT_EQ(FingerprintOfXml(first.document_element()), FingerprintOfXml(second.document_element()));

        std::error_code error;
        std::filesystem::last_write_time(ShippedTableLayoutFile(), error);
        EXPECT_FALSE(error);
        std::filesystem::last_write_time(ShippedTableLayoutFile().parent_path() / "NoSuchTableLayout.xml", error);
        EXPECT_TRUE(error) << "a file that cannot be asked is an error code, never a throw";
    }

}  // namespace BECore::Mahjong::Tests
