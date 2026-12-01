#include <Mahjong/Table/WindMarks.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>
#include <tests/ScoreTableTestSupport.h>

namespace BECore::Mahjong::Tests {

    TEST(WindMarksTest, TheTilesOfTheOwnWindAndOfTheRoundWindAreMarkedForEveryPairOfWinds) {
        for (int seat = 0; seat < kSeatCount; ++seat) {
            for (int round = 0; round < kSeatCount; ++round) {
                for (int wind = 0; wind < kSeatCount; ++wind) {
                    const WindMark want = wind == seat && wind == round ? WindMark::Both : wind == seat ? WindMark::Seat : wind == round ? WindMark::Round : WindMark::None;
                    EXPECT_EQ(WindMarkOf(Tile::FromWind(wind), static_cast<Wind>(seat), static_cast<Wind>(round), RuleSet{}), want) << "wind " << wind << ", seat " << seat << ", round " << round;
                }
            }
        }
    }

    TEST(WindMarksTest, AWindIsMarkedOnlyWhileTheRulesDoubleItsSet) {
        RuleSet noOwnWind;
        noOwnWind.doubles.ownWindSet = 0;
        RuleSet noRoundWind;
        noRoundWind.doubles.roundWindSet = 0;
        const Tile south = Tile::FromWind(static_cast<int>(Wind::South));
        const Tile east = Tile::FromWind(static_cast<int>(Wind::East));

        EXPECT_EQ(WindMarkOf(south, Wind::South, Wind::East, noOwnWind), WindMark::None) << "its pair points alone mark nothing";
        EXPECT_EQ(WindMarkOf(east, Wind::South, Wind::East, noOwnWind), WindMark::Round);
        EXPECT_EQ(WindMarkOf(east, Wind::South, Wind::East, noRoundWind), WindMark::None);
        EXPECT_EQ(WindMarkOf(south, Wind::South, Wind::East, noRoundWind), WindMark::Seat);
        EXPECT_EQ(WindMarkOf(east, Wind::East, Wind::East, noOwnWind), WindMark::Round);
        EXPECT_EQ(WindMarkOf(east, Wind::East, Wind::East, noRoundWind), WindMark::Seat);
    }

    TEST(WindMarksTest, TheMarksFollowTheRowsOfAPreset) {
        const RuleSet rules =
            ClassicWithTable(R"x(<setDoubles><line kind="OwnWindSet" when="set.kind != Chow &amp;&amp; (set.first.wind || set.first.dragon)" /><line kind="RoundWindSet" off="true" /></setDoubles>)x");
        const WindDoubles doubles = WindDoublesOf(rules, Wind::South, Wind::East);

        for (int wind = 0; wind < kSeatCount; ++wind) {
            EXPECT_EQ(WindMarkOf(Tile::FromWind(wind), doubles), WindMark::Seat) << wind;
            EXPECT_EQ(WindMarkOf(Tile::FromWind(wind), Wind::South, Wind::East, rules), WindMark::Seat) << wind;
        }
        EXPECT_EQ(WindMarkOf(T("Rd"), doubles), WindMark::None) << "the bars are of wind tiles";
    }

    TEST(WindMarksTest, NoOtherTileIsMarked) {
        for (uint8_t id = 0; id < kTileIdCount; ++id) {
            const Tile tile(id);
            if (!tile.IsWind()) {
                EXPECT_EQ(WindMarkOf(tile, Wind::East, Wind::East, RuleSet{}), WindMark::None) << "tile id " << static_cast<int>(id);
            }
        }
        EXPECT_EQ(WindMarkOf(Tile{}, Wind::East, Wind::East, RuleSet{}), WindMark::None);
    }

}  // namespace BECore::Mahjong::Tests
