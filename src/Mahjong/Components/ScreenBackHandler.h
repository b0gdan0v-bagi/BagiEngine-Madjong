#pragma once

#include <BECore/GameManager/CoreManager.h>
#include <BECore/Lifecycle/AppLifecycle.h>

namespace BECore::Mahjong {

    /**
     * @brief One handler of the system Back (`AppLifecycle`) that is on the stack only while its owner wants the press: a Back nobody takes
     *        quits the app, so the owner wants it only while it shows something Back closes. The destructor takes it off.
     */
    class ScreenBackHandler {
    public:
        ScreenBackHandler() = default;
        ScreenBackHandler(const ScreenBackHandler&) = delete;
        ScreenBackHandler& operator=(const ScreenBackHandler&) = delete;

        ~ScreenBackHandler() {
            Remove();
        }

        /// Adds @p handler when @p wanted and none is held, removes the held one when not @p wanted; else nothing happens (the one held keeps
        /// its place on the stack and @p handler is dropped).
        template <typename Handler>
        void Sync(bool wanted, Handler handler) {
            if (!wanted) {
                Remove();
            } else if (_id == 0) {
                _id = CoreManager::GetLifecycle().AddBackHandler(std::move(handler));
            }
        }

    private:
        void Remove() {
            if (_id != 0) {
                CoreManager::GetLifecycle().RemoveBackHandler(_id);
                _id = 0;
            }
        }

        uint32_t _id = 0;  // 0: none held
    };

}  // namespace BECore::Mahjong
