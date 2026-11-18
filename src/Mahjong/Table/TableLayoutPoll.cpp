#include "TableLayoutPoll.h"

namespace BECore::Mahjong {

    namespace {

        constexpr uint64_t kFnvBasis = 14695981039346656037ull;
        constexpr uint64_t kFnvPrime = 1099511628211ull;
        /// Between two strings, so "ab" + "c" is not "a" + "bc"
        constexpr char kSeparator = '\0';

        void Mix(uint64_t& hash, const char* text) {
            for (; *text != '\0'; ++text) {
                hash = (hash ^ static_cast<uint8_t>(*text)) * kFnvPrime;
            }
            hash = (hash ^ static_cast<uint8_t>(kSeparator)) * kFnvPrime;
        }

        void MixNode(uint64_t& hash, const pugi::xml_node& node) {
            Mix(hash, node.name());
            Mix(hash, node.value());
            for (const pugi::xml_attribute& attribute : node.attributes()) {
                Mix(hash, attribute.name());
                Mix(hash, attribute.value());
            }
            for (const pugi::xml_node& child : node.children()) {
                MixNode(hash, child);
            }
            // The end of the children, so the same elements nested otherwise give another print
            Mix(hash, "");
        }

    }  // namespace

    uint64_t FingerprintOfXml(const pugi::xml_node& node) {
        uint64_t hash = kFnvBasis;
        MixNode(hash, node);
        return hash;
    }

    bool TableLayoutPoll::Due(double now, float interval) {
        // A clock that went back (`Time::Reset`) looks at once
        if (now >= _lastLook && now - _lastLook < interval) {
            return false;
        }
        _lastLook = now;
        return true;
    }

}  // namespace BECore::Mahjong
