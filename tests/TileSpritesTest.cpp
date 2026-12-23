#include <Mahjong/Table/TileAtlas.h>
#include <gtest/gtest.h>
#include <tests/AtlasTestSupport.h>
#include <tests/RectTestSupport.h>
#include <tests/ShippedThemes.h>
#include <tests/UiStyleTestSupport.h>

// Read from the source tree (a game's content is not mounted in the test environment); the PNG by its header only: zlib is not linked into the tests, the pixels are checked by `python3
// tools/make_tiles.py --check` (which also holds that no two cells, so no two backs, are the same picture).
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr StringView kTileSpritePrefix = "Tile_";

    }  // namespace

    class TileSpritesTest : public ::testing::Test {
    protected:
        void SetUp() override {
            _sprites = ReadLibrarySprites(kTileSpritePrefix);
            ASSERT_FALSE(HasFailure());
        }

        Vector<LibrarySprite> _sprites;
    };

    TEST_F(TileSpritesTest, ThePngIsAnRgbaPictureOfTheAtlasSize) {
        ExpectRgbaPngOfSize(GameRoot() / kAtlasPath, kAtlasWidth, kAtlasHeight);
    }

    TEST_F(TileSpritesTest, TheLibraryHoldsOneSpritePerTileAndTheBack) {
        ASSERT_EQ(_sprites.size(), static_cast<size_t>(kDrawnCells));
        for (const LibrarySprite& sprite : _sprites) {
            EXPECT_EQ(sprite.texturePath, String(kAtlasPath)) << sprite.name.c_str();
        }
    }

    TEST_F(TileSpritesTest, EverySpriteIsWhereTheArithmeticSaysAndInTheSameOrderAsTheIds) {
        ASSERT_EQ(_sprites.size(), static_cast<size_t>(kDrawnCells));
        for (uint8_t id = 0; id < kTileIdCount; ++id) {
            const Tile tile{id};
            const LibrarySprite& sprite = _sprites[id];
            EXPECT_EQ(sprite.name, SpriteName(tile)) << static_cast<int>(id);
            const Rect expected = SourceRect(tile);
            EXPECT_EQ(sprite.rect.x, expected.x) << sprite.name.c_str();
            EXPECT_EQ(sprite.rect.y, expected.y) << sprite.name.c_str();
            EXPECT_EQ(sprite.rect.w, expected.w) << sprite.name.c_str();
            EXPECT_EQ(sprite.rect.h, expected.h) << sprite.name.c_str();
        }
        const LibrarySprite& back = _sprites[kBackCell];
        const Rect expectedBack = BackRect();
        EXPECT_EQ(back.name, String(kBackSpriteName));
        EXPECT_EQ(back.rect.x, expectedBack.x);
        EXPECT_EQ(back.rect.y, expectedBack.y);
        EXPECT_EQ(back.rect.w, expectedBack.w);
        EXPECT_EQ(back.rect.h, expectedBack.h);
    }

    TEST_F(TileSpritesTest, EveryRedFiveHasASpriteOfItsOwnAfterTheSetsAndTheCellsOfANextOneStayFree) {
        ASSERT_EQ(_sprites.size(), static_cast<size_t>(kDrawnCells));
        const Array<Tile, kSuitCount> reds = {Tile::RedFive(TileSuit::Dots), Tile::RedFive(TileSuit::Bamboo), Tile::RedFive(TileSuit::Characters)};
        for (size_t suit = 0; suit < reds.size(); ++suit) {
            const LibrarySprite& sprite = _sprites[_sprites.size() - reds.size() + suit];
            EXPECT_EQ(sprite.name, SpriteName(reds[suit])) << suit;
            EXPECT_TRUE(SameRect(sprite.rect, SourceRect(reds[suit]))) << sprite.name.c_str();
            EXPECT_TRUE(SameRect(sprite.rect, CellRect(kRedFiveCell + static_cast<int>(suit)))) << sprite.name.c_str();
        }
        EXPECT_GE(kRedFiveCell, kTileIdCount + 2 * kTileBackSetCount + 2) << "a theme added next needs a pair of cells";
    }

    TEST_F(TileSpritesTest, EverySetHasItsBackAndItsStackWhereTheArithmeticSaysAndTheClassicOnesAreTheFirstCells) {
        ASSERT_EQ(_sprites.size(), static_cast<size_t>(kDrawnCells));
        EXPECT_EQ(kTileBackSets[0].backCell, kTileIdCount);
        EXPECT_EQ(kTileBackSets[0].stackCell, kTileIdCount + 1);
        EXPECT_EQ(String(kTileBackSets[0].theme), String("classic"));
        for (const TileBackSet& set : kTileBackSets) {
            const LibrarySprite* back = nullptr;
            const LibrarySprite* stack = nullptr;
            for (const LibrarySprite& sprite : _sprites) {
                back = sprite.name == BackSpriteName(set) ? &sprite : back;
                stack = sprite.name == StackSpriteName(set) ? &sprite : stack;
            }
            ASSERT_NE(back, nullptr) << set.theme;
            ASSERT_NE(stack, nullptr) << set.theme;
            EXPECT_TRUE(SameRect(back->rect, BackRect(set))) << set.theme;
            EXPECT_TRUE(SameRect(stack->rect, StackRect(set))) << set.theme;
            EXPECT_TRUE(SameRect(BackRect(set), CellRect(set.backCell))) << set.theme;
            EXPECT_EQ(set.stackCell, set.backCell + 1) << set.theme;
        }
        EXPECT_EQ(BackSpriteName(kTileBackSets[0]), String("Tile_Back"));
        EXPECT_EQ(StackSpriteName(kTileBackSets[0]), String("Tile_Stack"));
        EXPECT_EQ(BackSpriteName(BackSetOf("navy")), String("Tile_Back_navy"));
        EXPECT_EQ(StackSpriteName(BackSetOf("navy")), String("Tile_Stack_navy"));
    }

    TEST_F(TileSpritesTest, EveryShippedThemeHasASetAndAnUnknownOneGetsTheClassicSet) {
        for (const char* id : kShippedThemeIds) {
            EXPECT_EQ(String(BackSetOf(id).theme), String(id)) << "a theme without a row of kTileBackSets draws the classic back";
        }
        for (const TileBackSet& set : kTileBackSets) {
            bool shipped = false;
            for (const char* id : kShippedThemeIds) {
                shipped = shipped || String(id) == String(set.theme);
            }
            EXPECT_TRUE(shipped) << set.theme << " has cells but no theme";
        }
        EXPECT_EQ(&BackSetOf("nope"), &kTileBackSets[0]);
        EXPECT_EQ(&BackSetOf(""), &kTileBackSets[0]);
    }

    TEST_F(TileSpritesTest, TheSetsDoNotShareACell) {
        for (int first = 0; first < kTileBackSetCount; ++first) {
            for (int second = first + 1; second < kTileBackSetCount; ++second) {
                EXPECT_NE(kTileBackSets[first].backCell, kTileBackSets[second].backCell);
                EXPECT_NE(kTileBackSets[first].stackCell, kTileBackSets[second].stackCell);
                EXPECT_NE(kTileBackSets[first].backCell, kTileBackSets[second].stackCell);
                EXPECT_NE(kTileBackSets[first].stackCell, kTileBackSets[second].backCell);
            }
        }
    }

    TEST_F(TileSpritesTest, TheStackSpriteIsTheSquareOfTheCellAfterTheBack) {
        ASSERT_EQ(_sprites.size(), static_cast<size_t>(kDrawnCells));
        EXPECT_EQ(kStackCell, kBackCell + 1);
        const LibrarySprite& stack = _sprites[kStackCell];
        const Rect expected = StackRect();
        EXPECT_EQ(stack.name, String(kStackSpriteName));
        EXPECT_EQ(stack.rect.x, expected.x);
        EXPECT_EQ(stack.rect.y, expected.y);
        EXPECT_EQ(stack.rect.w, expected.w);
        EXPECT_EQ(stack.rect.h, expected.h);
        EXPECT_EQ(expected.x, CellRect(kStackCell).x);
        EXPECT_EQ(expected.y, CellRect(kStackCell).y);
        EXPECT_EQ(expected.w, static_cast<float>(kStackSize));
        EXPECT_EQ(expected.h, static_cast<float>(kStackSize));
    }

    TEST_F(TileSpritesTest, TheWhiteSquareIsWhereTheHeaderSaysAndApartFromEveryTileSprite) {
        const Vector<LibrarySprite> white = ReadLibrarySprites("Atlas_White");
        ASSERT_EQ(white.size(), 1u);
        EXPECT_EQ(white[0].texturePath, String(kAtlasPath));
        EXPECT_TRUE(SameRect(white[0].rect, WhiteRect()));
        EXPECT_TRUE(InView(WhiteRect(), static_cast<float>(kAtlasWidth), static_cast<float>(kAtlasHeight), 0.0f));
        for (const LibrarySprite& sprite : _sprites) {
            EXPECT_TRUE(Apart(WhiteRect(), sprite.rect)) << sprite.name.c_str();
        }
    }

    TEST_F(TileSpritesTest, SpriteNamesAreDistinctAndFollowTheNotation) {
        EXPECT_EQ(SpriteName(*TryParse("5p")), String("Tile_5p"));
        EXPECT_EQ(SpriteName(*TryParse("Ew")), String("Tile_Ew"));
        EXPECT_EQ(SpriteName(*TryParse("Rd")), String("Tile_Rd"));
        EXPECT_EQ(SpriteName(*TryParse("F1")), String("Tile_F1"));
        EXPECT_EQ(SpriteName(*TryParse("T4")), String("Tile_T4"));
        EXPECT_EQ(SpriteName(Tile{}), String(kBackSpriteName));
        EXPECT_EQ(SpriteName(Tile::RedFive(TileSuit::Dots)), String("Tile_0p"));
        EXPECT_EQ(SpriteName(Tile::RedFive(TileSuit::Bamboo)), String("Tile_0s"));
        EXPECT_EQ(SpriteName(Tile::RedFive(TileSuit::Characters)), String("Tile_0m"));
        for (size_t first = 0; first < _sprites.size(); ++first) {
            for (size_t second = first + 1; second < _sprites.size(); ++second) {
                EXPECT_NE(_sprites[first].name, _sprites[second].name);
            }
        }
    }

    TEST_F(TileSpritesTest, EveryRectLiesInsideTheImageAndNoTwoOverlap) {
        for (size_t first = 0; first < _sprites.size(); ++first) {
            const Rect& rect = _sprites[first].rect;
            EXPECT_GE(rect.x, 0.0f) << _sprites[first].name.c_str();
            EXPECT_GE(rect.y, 0.0f) << _sprites[first].name.c_str();
            EXPECT_GT(rect.w, 0.0f) << _sprites[first].name.c_str();
            EXPECT_GT(rect.h, 0.0f) << _sprites[first].name.c_str();
            EXPECT_LE(rect.x + rect.w, static_cast<float>(kAtlasWidth)) << _sprites[first].name.c_str();
            EXPECT_LE(rect.y + rect.h, static_cast<float>(kAtlasHeight)) << _sprites[first].name.c_str();
            for (size_t second = first + 1; second < _sprites.size(); ++second) {
                EXPECT_TRUE(Apart(rect, _sprites[second].rect)) << _sprites[first].name.c_str() << " and " << _sprites[second].name.c_str();
            }
        }
    }

    TEST_F(TileSpritesTest, TheGridHoldsEveryCellAndTheAtlasSizeIsTheGrid) {
        EXPECT_EQ(kAtlasWidth, kAtlasColumns * kCellWidth);
        EXPECT_EQ(kAtlasHeight, kAtlasRows * kCellHeight);
        EXPECT_EQ(kDrawnCells, kTileIdCount + 2 * kTileBackSetCount + kSuitCount);
        EXPECT_EQ(SourceRect(Tile{0}).x, 0.0f);
        EXPECT_EQ(SourceRect(Tile{0}).y, 0.0f);
        // The first cell of the second row and the last drawn one
        EXPECT_EQ(CellRect(kAtlasColumns).x, 0.0f);
        EXPECT_EQ(CellRect(kAtlasColumns).y, static_cast<float>(kCellHeight));
        EXPECT_EQ(BackRect().x, static_cast<float>(kBackCell % kAtlasColumns * kCellWidth));
        EXPECT_EQ(BackRect().y, static_cast<float>(kBackCell / kAtlasColumns * kCellHeight));
        // An invalid tile has no face: it is drawn as the back
        EXPECT_EQ(SourceRect(Tile{}).x, BackRect().x);
        EXPECT_EQ(SourceRect(Tile{}).y, BackRect().y);
    }

}  // namespace BECore::Mahjong::Tests
