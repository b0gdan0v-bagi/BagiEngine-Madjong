#include <BECore/Audio/AudioDecode.h>
#include <BECore/File/File.h>
#include <Common/TestFiles.h>
#include <Mahjong/Table/SoundCue.h>
#include <gtest/gtest.h>

/** The clips the cues name (`Table/SoundCue.h`), read from the source tree and decoded the way the engine does. */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr float kMaxPeak = 0.95f;
        constexpr double kMinSeconds = 0.02;
        constexpr double kMaxSeconds = 5.0;
        constexpr double kEndSeconds = 0.002;  // the stretch at the end that has to be near silence: a tone cut off there clicks
        constexpr float kEndLevel = 0.02f;

        Path GameRoot() {
            return Path(__FILE__).Parent().Parent();
        }

        Path FileOfCue(SoundCue cue) {
            return GameRoot() / ClipPath(cue).ToStringView();
        }

    }  // namespace

    TEST(SoundFilesTest, EveryCueHasAShortMonoClipThatSoundsNeverClipsAndEndsInSilence) {
        for (const SoundCue cue : EnumUtils<SoundCue>::Values()) {
            SCOPED_TRACE(EnumUtils<SoundCue>::ToString(cue).data());
            if (!::BECore::Tests::PathExists(FileOfCue(cue))) {
                ADD_FAILURE() << "no file " << String(ClipPath(cue).ToStringView()).c_str();
                continue;
            }
            const Vector<uint8_t> bytes = ::BECore::Tests::ReadFileBytes(FileOfCue(cue));
            const AudioDecodeResult decoded = DecodeAudio(Span<const uint8_t>(bytes.data(), bytes.size()));
            if (!decoded.has_value()) {
                ADD_FAILURE() << decoded.error().c_str();
                continue;
            }
            EXPECT_EQ(decoded->format.channels, 1);
            // A clip that plays at half speed has half the rate in its header (THIRD_PARTY_NOTICES.md)
            EXPECT_TRUE(decoded->format.sampleRate == 44100 || decoded->format.sampleRate == 22050) << decoded->format.sampleRate;

            const double rate = static_cast<double>(decoded->format.sampleRate);
            const double seconds = static_cast<double>(decoded->GetFrameCount()) / rate;
            EXPECT_GE(seconds, kMinSeconds);
            EXPECT_LE(seconds, kMaxSeconds);

            float peak = 0.0f;
            for (const float sample : decoded->samples) {
                peak = std::max(peak, std::abs(sample));
            }
            EXPECT_GT(peak, 0.0f) << "silent";
            EXPECT_LE(peak, kMaxPeak);

            float end = 0.0f;
            const size_t tail = std::min(decoded->samples.size(), static_cast<size_t>(kEndSeconds * rate));
            for (size_t index = decoded->samples.size() - tail; index < decoded->samples.size(); ++index) {
                end = std::max(end, std::abs(decoded->samples[index]));
            }
            EXPECT_LE(end, kEndLevel);
        }
    }

    TEST(SoundFilesTest, TheFolderHoldsNoClipThatNoCueNames) {
        Vector<Path> named;
        for (const SoundCue cue : EnumUtils<SoundCue>::Values()) {
            named.push_back(FileOfCue(cue).LexicallyNormal());
        }
        const Path folder = GameRoot() / "assets" / "sounds";
        const auto walked = WalkDirectory(folder.View(), WalkMode::Folder, [&](StringView name, FileKind kind) {
            if (kind == FileKind::File && Path(name).Extension().View() == ".wav") {
                EXPECT_NE(eastl::find(named.begin(), named.end(), (folder / name).LexicallyNormal()), named.end()) << Path(name).CStr();
            }
            return true;
        });
        EXPECT_TRUE(walked.has_value());
    }

}  // namespace BECore::Mahjong::Tests
