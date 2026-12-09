#include <BECore/Model/GltfImport.h>
#include <Common/TestFiles.h>
#include <CoreSDL/ImageFile.h>
#include <Mahjong/Table/TileAtlas.h>
#include <cmath>
#include <gtest/gtest.h>
#include <tests/AtlasTestSupport.h>

/**
 * The 3D art of Home, `assets/models/`, made by `tools/make_table_models.py` and read here from the source tree (a game's content is not
 * mounted in the test environment). This file holds the numbers of the model that the code and the budget rely on; the generator's
 * `--check` holds that the files are what it makes.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        // The primitives of the mesh follow the generator's MATERIALS
        constexpr size_t kFeltPrimitive = 0;
        constexpr size_t kBodyPrimitive = 2;
        constexpr size_t kBackPrimitive = 3;
        constexpr size_t kFacePrimitive = 4;
        constexpr size_t kMaterialCount = 5;
        constexpr size_t kVerticesOfATopFace = 4;
        constexpr size_t kMaxVertices = 60000;
        constexpr size_t kMaxFileBytes = 1'000'000;
        constexpr uint32_t kMaxImageSide = 1024;
        constexpr int kBackdropSide = 512;
        constexpr size_t kWallTiles = 136;
        constexpr float kTolerance = 1e-4f;
        constexpr int kVignetteStep = 100;
        constexpr int kLightMiddle = 200;

        constexpr size_t kPngIhdrOffset = 16;  // the signature (8), the chunk length (4) and its type (4)
        constexpr size_t kPngColorTypeOffset = kPngIhdrOffset + 9;
        constexpr uint8_t kColorTypeRgb = 2;

        Path ModelPath() {
            return GameRoot() / "assets" / "models" / "mahjong_table.glb";
        }

        uint32_t BigEndian(const Vector<uint8_t>& bytes, size_t offset) {
            return (static_cast<uint32_t>(bytes[offset]) << 24) | (static_cast<uint32_t>(bytes[offset + 1]) << 16) | (static_cast<uint32_t>(bytes[offset + 2]) << 8) |
                   static_cast<uint32_t>(bytes[offset + 3]);
        }

        struct PngHead {
            uint32_t width = 0;
            uint32_t height = 0;
            uint8_t colorType = 0;
        };

        /// The size and colour type from the header of a PNG, which is checked for its signature first; zlib is not linked into the tests.
        PngHead HeadOf(const Vector<uint8_t>& bytes) {
            constexpr uint8_t kSignature[] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
            if (bytes.size() < kPngColorTypeOffset + 1 || !std::equal(std::begin(kSignature), std::end(kSignature), bytes.begin())) {
                ADD_FAILURE() << "not a PNG";
                return {};
            }
            return {BigEndian(bytes, kPngIhdrOffset), BigEndian(bytes, kPngIhdrOffset + 4), bytes[kPngColorTypeOffset]};
        }

        class MahjongTableModelsTest : public ::testing::Test {
        protected:
            void SetUp() override {
                const Vector<uint8_t> bytes = BECore::Tests::ReadFileBytes(ModelPath());
                _fileSize = bytes.size();
                auto imported = ImportGlb(Span<const uint8_t>(bytes.data(), bytes.size()));
                ASSERT_TRUE(imported.has_value()) << imported.error().c_str();
                _model = std::move(*imported);
                ASSERT_EQ(_model.meshes.size(), 1u);
                ASSERT_EQ(_model.meshes[0].primitives.size(), kMaterialCount);
            }

            const ModelPrimitive& Primitive(size_t index) const {
                return _model.meshes[0].primitives[index];
            }

            ModelData _model;
            size_t _fileSize = 0;
        };

    }  // namespace

    TEST_F(MahjongTableModelsTest, TheModelImportsWithNoRefusalAndNoWarning) {
        EXPECT_TRUE(_model.warnings.empty()) << (_model.warnings.empty() ? "" : _model.warnings[0].c_str());
        EXPECT_EQ(_model.materials.size(), kMaterialCount);
    }

    TEST_F(MahjongTableModelsTest, EveryPrimitiveHasItsMaterialAndOutwardTriangles) {
        for (size_t index = 0; index < kMaterialCount; ++index) {
            const ModelPrimitive& primitive = Primitive(index);
            ASSERT_TRUE(primitive.material.has_value()) << index;
            EXPECT_EQ(*primitive.material, index);
            EXPECT_FALSE(primitive.mesh.vertices.empty()) << index;
            EXPECT_EQ(primitive.mesh.indices.size() % 3, 0u) << index;
            for (const uint32_t vertex : primitive.mesh.indices) {
                ASSERT_LT(vertex, primitive.mesh.vertices.size()) << index;
            }
            // Counter-clockwise triangles face along their normals; a clockwise one would be drawn inside out
            for (size_t first = 0; first + 2 < primitive.mesh.indices.size(); first += 3) {
                const Vertex3D& a = primitive.mesh.vertices[primitive.mesh.indices[first]];
                const Vertex3D& b = primitive.mesh.vertices[primitive.mesh.indices[first + 1]];
                const Vertex3D& c = primitive.mesh.vertices[primitive.mesh.indices[first + 2]];
                const Vec3 ab = b.position - a.position;
                const Vec3 ac = c.position - a.position;
                const Vec3 facing = Vec3(ab.y * ac.z - ab.z * ac.y, ab.z * ac.x - ab.x * ac.z, ab.x * ac.y - ab.y * ac.x);
                EXPECT_GT(facing.x * a.normal.x + facing.y * a.normal.y + facing.z * a.normal.z, 0.0f) << index << " triangle " << first / 3;
            }
            for (const Vertex3D& vertex : primitive.mesh.vertices) {
                EXPECT_NEAR(std::sqrt(vertex.normal.x * vertex.normal.x + vertex.normal.y * vertex.normal.y + vertex.normal.z * vertex.normal.z), 1.0f, kTolerance) << index;
            }
        }
    }

    TEST_F(MahjongTableModelsTest, OnlyTheFaceMaterialCarriesTheAtlasAndItIsAPngInsideTheLimit) {
        for (size_t index = 0; index < kMaterialCount; ++index) {
            EXPECT_EQ(_model.materials[index].baseColorImage.has_value(), index == kFacePrimitive) << index;
        }
        ASSERT_EQ(_model.images.size(), 1u);
        EXPECT_EQ(_model.images[0].format, ModelImageFormat::Png);
        const PngHead head = HeadOf(_model.images[0].bytes);
        EXPECT_LE(head.width, kMaxImageSide);
        EXPECT_LE(head.height, kMaxImageSide);
        // The faces are the atlas's cells: a picture of another size would shift every cell
        EXPECT_EQ(head.width, static_cast<uint32_t>(kAtlasWidth));
        EXPECT_EQ(head.height, static_cast<uint32_t>(kAtlasHeight));
    }

    TEST_F(MahjongTableModelsTest, TheModelStaysInsideItsBudget) {
        size_t vertices = 0;
        for (size_t index = 0; index < kMaterialCount; ++index) {
            vertices += Primitive(index).mesh.vertices.size();
        }
        EXPECT_LE(vertices, kMaxVertices);
        EXPECT_LE(_fileSize, kMaxFileBytes);
    }

    TEST_F(MahjongTableModelsTest, NoNodeMirrorsTheModel) {
        // A negative scale (or a matrix, whose determinant is not read here) would turn the rigid mesh inside out
        for (const ModelNode& node : _model.nodes) {
            EXPECT_FALSE(node.matrix.has_value());
            EXPECT_GT(node.rest.scale.x, 0.0f);
            EXPECT_GT(node.rest.scale.y, 0.0f);
            EXPECT_GT(node.rest.scale.z, 0.0f);
        }
    }

    TEST_F(MahjongTableModelsTest, TheTableIsCentredOnTheOriginAndItsFeltIsFlat) {
        const ModelBounds& bounds = _model.meshes[0].bounds;
        EXPECT_NEAR(bounds.min.x, -bounds.max.x, kTolerance);
        EXPECT_NEAR(bounds.min.z, -bounds.max.z, kTolerance);
        EXPECT_GT(bounds.max.y, 0.0f);
        const ModelPrimitive& felt = Primitive(kFeltPrimitive);
        for (const Vertex3D& vertex : felt.mesh.vertices) {
            EXPECT_EQ(vertex.position.y, felt.mesh.vertices[0].position.y);
            EXPECT_GT(vertex.normal.y, 0.99f);
        }
    }

    TEST_F(MahjongTableModelsTest, ThereAreTheWallAndTilesLyingFaceUp) {
        const size_t wallTiles = Primitive(kBackPrimitive).mesh.vertices.size() / kVerticesOfATopFace;
        const size_t faceUpTiles = Primitive(kFacePrimitive).mesh.vertices.size() / kVerticesOfATopFace;
        EXPECT_GE(wallTiles, kWallTiles);
        EXPECT_GE(faceUpTiles, 1u);
        EXPECT_GE(Primitive(kBodyPrimitive).mesh.vertices.size(), (wallTiles + faceUpTiles) * kVerticesOfATopFace);
    }

    TEST_F(MahjongTableModelsTest, EveryFaceUpTopShowsOneFaceCellOfTheAtlas) {
        const ModelPrimitive& face = Primitive(kFacePrimitive);
        ASSERT_EQ(face.mesh.vertices.size() % kVerticesOfATopFace, 0u);
        for (size_t first = 0; first < face.mesh.vertices.size(); first += kVerticesOfATopFace) {
            Optional<int> cell;
            for (size_t corner = 0; corner < kVerticesOfATopFace; ++corner) {
                const Vec2 uv = face.mesh.vertices[first + corner].uv;
                const float x = uv.x * static_cast<float>(kAtlasWidth);
                const float y = uv.y * static_cast<float>(kAtlasHeight);
                const int column = static_cast<int>(std::floor(x / static_cast<float>(kCellWidth)));
                const int row = static_cast<int>(std::floor(y / static_cast<float>(kCellHeight)));
                const int index = row * kAtlasColumns + column;
                const Rect rect = CellRect(index);
                // A margin of half a texel off the cell's edge, so the filter reads only this cell
                constexpr float kHalfTexel = 0.5f;
                EXPECT_GE(x, rect.x + kHalfTexel);
                EXPECT_LE(x, rect.x + rect.w - kHalfTexel);
                EXPECT_GE(y, rect.y + kHalfTexel);
                EXPECT_LE(y, rect.y + rect.h - kHalfTexel);
                EXPECT_GE(index, 0);
                EXPECT_LT(index, kTileIdCount) << "a face is a tile's cell, not the back or a stack";
                if (cell.has_value()) {
                    EXPECT_EQ(*cell, index) << "a quad spans two cells";
                }
                cell = index;
            }
        }
    }

    TEST(MahjongTableBackdropTest, TheBackdropIsAnRgbPictureWithNoAlpha) {
        const Vector<uint8_t> bytes = BECore::Tests::ReadFileBytes(GameRoot() / "assets" / "models" / "home_backdrop.png");
        const PngHead head = HeadOf(bytes);
        EXPECT_EQ(head.width, static_cast<uint32_t>(kBackdropSide));
        EXPECT_EQ(head.height, static_cast<uint32_t>(kBackdropSide));
        EXPECT_EQ(head.colorType, kColorTypeRgb);
    }

    TEST(MahjongTableBackdropTest, TheBackdropIsNeutralGreyWhiteInItsMiddleAndDarkerAtTheEdgeSoThatATintColoursIt) {
        const Vector<uint8_t> bytes = BECore::Tests::ReadFileBytes(GameRoot() / "assets" / "models" / "home_backdrop.png");
        const auto decoded = DecodePngImage(Span<const uint8_t>(bytes.data(), bytes.size()), kMaxImageSide);
        ASSERT_TRUE(decoded.has_value()) << decoded.error().c_str();
        const RgbaImage& image = *decoded;
        ASSERT_EQ(image.width, static_cast<uint32_t>(kBackdropSide));
        ASSERT_EQ(image.height, static_cast<uint32_t>(kBackdropSide));
        size_t coloured = 0;
        for (size_t at = 0; at < image.pixels.size(); at += kBytesPerPixel) {
            coloured += (image.pixels[at] != image.pixels[at + 1] || image.pixels[at] != image.pixels[at + 2]) ? 1 : 0;
        }
        EXPECT_EQ(coloured, 0u) << "a pixel with unequal channels would colour the tint";
        const auto grey = [&](uint32_t x, uint32_t y) { return static_cast<int>(image.pixels[(static_cast<size_t>(y) * image.width + x) * kBytesPerPixel]); };
        constexpr uint32_t kMiddle = kBackdropSide / 2;
        EXPECT_GT(grey(kMiddle, kMiddle), grey(0, 0) + kVignetteStep) << "a vignette: the middle is lighter than the corner";
        EXPECT_GT(grey(kMiddle, kMiddle), kLightMiddle) << "near white: the tint shows as it is";
    }

}  // namespace BECore::Mahjong::Tests
