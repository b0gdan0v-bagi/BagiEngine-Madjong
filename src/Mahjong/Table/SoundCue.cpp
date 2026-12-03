#include "SoundCue.h"

namespace BECore::Mahjong {

    namespace {

        struct CueEntry {
            StringView path;
            AudioBus bus;
            float volume;
        };

        // Indexed by `SoundCue`; a clip that sits louder or softer than its neighbours is trimmed here, not in the file. Every clip peaks at -3 dBFS, and half of that is
        // already loud beside the quiet of a table (the owner's ear)
        constexpr Array<CueEntry, 8> kCues{{
            {"assets/sounds/draw.wav", AudioBus::Sfx, 0.25f},
            {"assets/sounds/discard.wav", AudioBus::Sfx, 0.45f},
            {"assets/sounds/chow.wav", AudioBus::Sfx, 0.5f},
            {"assets/sounds/pung.wav", AudioBus::Sfx, 0.5f},
            {"assets/sounds/kong.wav", AudioBus::Sfx, 0.5f},
            {"assets/sounds/win.wav", AudioBus::Sfx, 0.5f},
            {"assets/sounds/drawn_hand.wav", AudioBus::Sfx, 0.4f},
            {"assets/sounds/click.wav", AudioBus::Ui, 0.2f},
        }};
        static_assert(kCues.size() == EnumUtils<SoundCue>::Count(), "a cue needs its row");

        const CueEntry& EntryOf(SoundCue cue) {
            return kCues[static_cast<size_t>(cue)];
        }

        SoundCue CueOfMove(MoveKind kind) {
            switch (kind) {
                case MoveKind::ClaimChow:
                    return SoundCue::Chow;
                case MoveKind::ClaimPung:
                    return SoundCue::Pung;
                case MoveKind::ClaimKong:
                case MoveKind::ConcealedKong:
                case MoveKind::UpgradeKong:
                    return SoundCue::Kong;
                case MoveKind::Discard:
                    break;
            }
            return SoundCue::Discard;
        }

    }  // namespace

    TableCues CuesOf(const TableChange& change) {
        TableCues cues;
        if (change.ended) {
            cues.main = change.won ? SoundCue::Win : SoundCue::DrawnHand;
            return cues;
        }
        // The cues of the moves stand in the order of their weight: Discard < Chow < Pung < Kong
        for (const HandMove& move : change.moves) {
            const SoundCue cue = CueOfMove(move.kind);
            const bool ofOthers = move.seat != change.viewer;
            if (!cues.main || cue > *cues.main) {
                cues.main = cue;
                cues.mainOfOthers = ofOthers;
            } else if (cue == *cues.main) {
                cues.mainOfOthers = cues.mainOfOthers && ofOthers;
            }
        }
        cues.draw = change.drew && cues.main != SoundCue::Kong;
        cues.drawOfOthers = cues.draw && change.current != change.viewer;
        return cues;
    }

    PoolString ClipPath(SoundCue cue) {
        static const Array<PoolString, kCues.size()> paths = [] {
            Array<PoolString, kCues.size()> interned;
            for (size_t index = 0; index < kCues.size(); ++index) {
                interned[index] = PoolString::Intern(kCues[index].path);
            }
            return interned;
        }();
        return paths[static_cast<size_t>(cue)];
    }

    AudioBus CueBus(SoundCue cue) {
        return EntryOf(cue).bus;
    }

    float CueVolume(SoundCue cue) {
        return EntryOf(cue).volume;
    }

}  // namespace BECore::Mahjong
