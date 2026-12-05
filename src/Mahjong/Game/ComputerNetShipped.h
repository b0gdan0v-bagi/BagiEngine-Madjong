#pragma once

#include <Mahjong/Game/ComputerNet.h>

namespace BECore::Mahjong {

    /// The bytes of `data/level8-classic.bin` as 64-bit words, the last one filled up with zeros, and their number. Defined by the
    /// source that `tools/embed_file.py` writes into the build folder: ask `ShippedNetBytes`.
    extern const uint64_t kShippedNetWords[];
    extern const size_t kShippedNetByteCount;

    /// The network file that every program carries (`docs/bot-net.md`), so it needs no content root.
    [[nodiscard]] Span<const uint8_t> ShippedNetBytes();

    /// The network of `ShippedNetBytes`, parsed at the first ask and the same object ever after; any thread may ask. Null, after one
    /// error in the log, when the bytes do not parse.
    [[nodiscard]] const ComputerNet* ShippedNet();

}  // namespace BECore::Mahjong
