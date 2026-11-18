#include <Mahjong/ToolsCommon/ReportText.h>
#include <gtest/gtest.h>

namespace BECore::Mahjong::Tests {

    TEST(ReportTextTest, EndLineStripsTheBlanksOfItsOwnLineOnly) {
        String text = "head   \nline one  ";
        const size_t start = text.size() - String("line one  ").size();
        Tools::EndLine(text, start);
        EXPECT_EQ(text, "head   \nline one\n");
    }

    TEST(ReportTextTest, EndLineOfABlankLineLeavesJustTheNewline) {
        String text = "a\n   ";
        Tools::EndLine(text, 2);
        EXPECT_EQ(text, "a\n\n");
    }

    TEST(ReportTextTest, ACellIsAlignedInItsWidthAndRightOnesAreGapped) {
        String text;
        Tools::AddLeft(text, "ab", 5);
        Tools::AddRight(text, "7", 4);
        Tools::AddRight(text, "toolong", 3);
        EXPECT_EQ(text, "ab        7  toolong");
    }

    TEST(ReportTextTest, APlainNumberHasTheFixedPrecisionOrTheGivenOne) {
        EXPECT_EQ(Tools::Plain(1.005 * 2.0), "2.01");
        EXPECT_EQ(Tools::Plain(-0.5), "-0.50");
        EXPECT_EQ(Tools::Plain(12.34567, 1), "12.3");
    }

    TEST(ReportTextTest, AnIntervalPrintsItsHalfOnlyWhenItHasOne) {
        Tools::MeanInterval withHalf;
        withHalf.n = 10;
        withHalf.mean = 1.5;
        withHalf.half = 0.25;
        withHalf.hasInterval = true;
        EXPECT_EQ(Tools::WithInterval(withHalf), "1.50 +- 0.25");

        Tools::MeanInterval single;
        single.n = 1;
        single.mean = 3.0;
        EXPECT_EQ(Tools::WithInterval(single), "3.00");
    }

    TEST(ReportTextTest, AnIntervalOfNoSamplesPrintsItsZeroMean) {
        EXPECT_EQ(Tools::WithInterval(Tools::MeanInterval{}), "0.00");
    }

    TEST(ReportTextTest, IntsBecomeDoublesInOrder) {
        const Vector<double> doubles = Tools::AsDoubles(Vector<int>{3, -1, 0});
        ASSERT_EQ(doubles.size(), 3U);
        EXPECT_EQ(doubles[0], 3.0);
        EXPECT_EQ(doubles[1], -1.0);
        EXPECT_EQ(doubles[2], 0.0);
        EXPECT_TRUE(Tools::AsDoubles(Vector<int>{}).empty());
    }

}  // namespace BECore::Mahjong::Tests
