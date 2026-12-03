#include "OnlineTickets.h"

namespace BECore::Mahjong {

    namespace {

        class PageTickets final : public IOnlineTickets {
        public:
            bool HasPage() const override {
#if PLATFORM_WEB
                return true;
#else
                return false;
#endif
            }

            void Request() override {
                // A RoomPageTicket keeps its ticket until its next request and takes none while one is pending: every request gets its own
                _page.emplace();
                _page->Request();
            }

            RoomPageTicketStatus Poll() override {
                return _page ? _page->Poll() : RoomPageTicketStatus::None;
            }

            String Take() override {
                String ticket = _page ? _page->GetTicket() : String();
                _page.reset();
                return ticket;
            }

        private:
            Optional<RoomPageTicket> _page;
        };

    }  // namespace

    UniquePtr<IOnlineTickets> MakePageTickets() {
        return MakeUnique<PageTickets>();
    }

}  // namespace BECore::Mahjong
