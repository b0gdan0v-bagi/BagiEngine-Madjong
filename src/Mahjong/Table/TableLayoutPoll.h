#pragma once

#include <pugixml.hpp>

namespace BECore::Mahjong {

    /**
     * A fingerprint of the element and everything under it (names, attribute names and values, text), equal for equal documents and
     * different for an edit of any of them with the odds of a 64-bit hash. It walks the tree and allocates nothing.
     */
    [[nodiscard]] uint64_t FingerprintOfXml(const pugi::xml_node& node);

    /**
     * What the table has seen of `config/TableLayout.xml`, so a look at the file costs nothing when nothing moved: when to look again,
     * which stamp of the file is already loaded and which document was offered last. Plain data on a clock the caller gives; it owns no
     * file and no config.
     */
    class TableLayoutPoll {
    public:
        /// The modification time of the file in nanoseconds since the Unix epoch (`FileInfo::modifyTimeNs`); only compared for equality.
        using Stamp = int64_t;

        /// True at most once per `interval` seconds of the clock (`now` is its total time), and a clock that went back is due at once.
        /// A true answer starts the next interval.
        [[nodiscard]] bool Due(double now, float interval);

        /// The first look of the clock: the next `Due` waits one interval from `now`.
        void Begin(double now) noexcept {
            _lastLook = now;
        }

        /// Whether the file has a stamp that is not the loaded one; the file that cannot be asked (none) is never new.
        [[nodiscard]] bool StampIsNew(const Optional<Stamp>& stamp) const noexcept {
            return stamp.has_value() && (!_stamp || *_stamp != *stamp);
        }

        /// The stamp of the file as it is loaded now (none when it has none).
        void KeepStamp(const Optional<Stamp>& stamp) noexcept {
            _stamp = stamp;
        }

        /// Whether the document is not the one offered last (`FingerprintOfXml`), also when none was offered yet.
        [[nodiscard]] bool DocumentMoved(uint64_t print) const noexcept {
            return !_print || *_print != print;
        }

        void KeepPrint(uint64_t print) noexcept {
            _print = print;
        }

    private:
        Optional<Stamp> _stamp;
        Optional<uint64_t> _print;
        double _lastLook = 0.0;
    };

}  // namespace BECore::Mahjong
