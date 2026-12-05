#include "ComputerNetShipped.h"

#include <bit>

namespace BECore::Mahjong {

    Span<const uint8_t> ShippedNetBytes() {
        // The words hold the bytes of the file in their order on a little-endian machine only
        static_assert(std::endian::native == std::endian::little);
        return {reinterpret_cast<const uint8_t*>(kShippedNetWords), kShippedNetByteCount};
    }

    const ComputerNet* ShippedNet() {
        static const IntrusivePtr<const ComputerNet> net = [] {
            BE_PROFILE_SCOPE("ComputerNet::LoadShipped");
            std::expected<IntrusivePtr<const ComputerNet>, String> parsed = ComputerNet::Parse(ShippedNetBytes());
            if (!parsed.has_value()) {
                LOG_ERROR("ComputerNet: the shipped network: {}", parsed.error());
                return IntrusivePtr<const ComputerNet>();
            }
            return eastl::move(*parsed);
        }();
        return net.Get();
    }

}  // namespace BECore::Mahjong
