#pragma once

// The includes below are kept on purpose so that this header stands alone: do not strip them.
#include <BECore/Config/XmlConfig.h>
#include <BECore/Config/XmlNode.h>
#include <BECore/Math/Rect.h>
#include <BECore/Types/Types.h>
#include <Common/TestFiles.h>
#include <algorithm>
#include <gtest/gtest.h>

/// The art of an atlas, read from the source tree: a game's content is not mounted in the test environment.
namespace BECore::Mahjong::Tests {

    inline Path GameRoot() {
        return Path(__FILE__).Parent().Parent();
    }

    /// The file is a PNG of `width` x `height` pixels, 8-bit RGBA, not interlaced, by its header only: zlib is not linked into the tests.
    inline void ExpectRgbaPngOfSize(const Path& path, int width, int height) {
        constexpr size_t kPngSignatureSize = 8;
        constexpr size_t kIhdrTypeOffset = kPngSignatureSize + 4;  // the chunk type follows the 4 bytes of the chunk length
        constexpr size_t kIhdrDataOffset = kPngSignatureSize + 8;  // after the signature, the chunk length and the chunk type
        constexpr size_t kIhdrSize = 13;
        constexpr size_t kIhdrHeightOffset = 4;  // within the chunk data: width (4), height (4), depth, colour type, ...
        constexpr size_t kIhdrDepthOffset = 8;
        constexpr size_t kIhdrColorTypeOffset = 9;
        constexpr size_t kIhdrInterlaceOffset = 12;
        constexpr uint8_t kBitDepth = 8;
        constexpr uint8_t kColorTypeRgba = 6;
        constexpr uint8_t kNoInterlace = 0;
        constexpr uint8_t kPngSignature[kPngSignatureSize] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
        constexpr uint8_t kIhdrType[] = {'I', 'H', 'D', 'R'};

        const Vector<uint8_t> bytes = BECore::Tests::ReadFileBytes(path);
        if (bytes.size() < kIhdrDataOffset + kIhdrSize) {
            ADD_FAILURE() << path.CStr() << " is " << bytes.size() << " bytes, shorter than the head of a PNG";
            return;
        }
        const auto readBigEndian = [&bytes](size_t offset) {
            return (static_cast<uint32_t>(bytes[offset]) << 24) | (static_cast<uint32_t>(bytes[offset + 1]) << 16) | (static_cast<uint32_t>(bytes[offset + 2]) << 8) |
                   static_cast<uint32_t>(bytes[offset + 3]);
        };
        EXPECT_TRUE(std::equal(std::begin(kPngSignature), std::end(kPngSignature), bytes.begin())) << path.CStr();
        EXPECT_TRUE(std::equal(std::begin(kIhdrType), std::end(kIhdrType), bytes.begin() + kIhdrTypeOffset)) << path.CStr();
        EXPECT_EQ(readBigEndian(kIhdrDataOffset), static_cast<uint32_t>(width)) << path.CStr();
        EXPECT_EQ(readBigEndian(kIhdrDataOffset + kIhdrHeightOffset), static_cast<uint32_t>(height)) << path.CStr();
        EXPECT_EQ(bytes[kIhdrDataOffset + kIhdrDepthOffset], kBitDepth) << path.CStr();
        EXPECT_EQ(bytes[kIhdrDataOffset + kIhdrColorTypeOffset], kColorTypeRgba) << path.CStr();
        EXPECT_EQ(bytes[kIhdrDataOffset + kIhdrInterlaceOffset], kNoInterlace) << path.CStr();
    }

    /// A sprite of `config/TextureLibrary.xml`; a side its `srcRect` does not give is -1.
    struct LibrarySprite {
        String name;
        String texturePath;
        Rect rect;
    };

    /// The sprites of `config/TextureLibrary.xml` whose name starts with `prefix`, in the order of the file. Needs the core services. A file or a sprite that does not read
    /// fails the test and ends the list there.
    inline Vector<LibrarySprite> ReadLibrarySprites(StringView prefix) {
        Vector<LibrarySprite> found;
        const Path xmlPath = GameRoot() / "config" / "TextureLibrary.xml";
        const XmlConfig config = XmlConfig::Create();
        if (!config.LoadFromFile(xmlPath)) {
            ADD_FAILURE() << "could not load " << xmlPath.CStr();
            return found;
        }
        // The shape TextureLibrary::Initialize reads: the document element has the child "sprites", whatever its own name
        const XmlNode sprites = config.GetRoot().GetChild("sprites");
        if (!static_cast<bool>(sprites)) {
            ADD_FAILURE() << "no sprites in " << xmlPath.CStr();
            return found;
        }
        for (const XmlNode node : sprites.Children()) {
            if (node.Name() != StringView("sprite")) {
                continue;
            }
            LibrarySprite sprite;
            sprite.name = String(node.GetAttribute("name").value_or(""));
            if (sprite.name.compare(0, prefix.size(), prefix.data()) != 0) {
                continue;
            }
            sprite.texturePath = String(node.GetAttribute("texturePath").value_or(""));
            const XmlNode source = node.GetChild("srcRect");
            if (!static_cast<bool>(source)) {
                ADD_FAILURE() << "no srcRect in " << sprite.name.c_str();
                return found;
            }
            sprite.rect = Rect(source.ParseAttribute<float>("x").value_or(-1.0f), source.ParseAttribute<float>("y").value_or(-1.0f), source.ParseAttribute<float>("w").value_or(-1.0f),
                               source.ParseAttribute<float>("h").value_or(-1.0f));
            found.push_back(sprite);
        }
        return found;
    }

}  // namespace BECore::Mahjong::Tests
