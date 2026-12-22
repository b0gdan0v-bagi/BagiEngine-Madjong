#pragma once

#include <BECore/File/Path.h>
#include <BECore/Scene/IComponent.h>
#include <Mahjong/Online/TextEntry.h>
#include <Mahjong/WebUploadSink.h>

namespace BECore {

    namespace InputEvents {
        struct ActionEvent;
    }

}  // namespace BECore

namespace BECore::Mahjong {

    class MahjongGame;

    /**
     * @brief The glue of the tester upload (`docs/tester-match-logs.md`): the node `Consent` (`config/nodes/MahjongConsent.xml`) carries this component
     *        and the question it shows; the upload is the tester's choice. It owns the `WebUploadSink` and the page's post call (`EngineWebPoster`).
     *
     * **Only where the page can post** (`IWebPoster::Available()`): everywhere else the component does nothing at all, no screen, no file, and the
     * game's `GetUpload()` is untouched, so the desktop is as it was.
     *
     * **The first frame** reads the tester's choice from `UploadPrefsFolder()` and then, in this order, gives the uploader its sink and its consent and
     * the session its origin, so no match can begin recorded before the choice is applied. **Privacy:** nothing leaves unless the consent is `Granted`,
     * and a nickname is in a log only then.
     *
     * **The rows of `Options`** are hidden in `config/nodes/MahjongOptions.xml` and shown here once the component runs, so the desktop page is the one
     * it was. Their actions are honoured only while `Options` is up and the question is not.
     *
     * **The nickname** is the engine's text field over the variable `uploadNickname`. What it may hold stays `TextEntry`'s, since a field has no byte
     * limit: a refused value is written back. It is kept (`SetNickname`) once the field loses the text focus, not at each key, which would write the
     * file and flush the page's storage every time.
     *
     * **The question** is up exactly while the consent is `Unasked`; where the choice is not remembered (`MahjongGame::SavesAreRemembered()`) the next
     * visit asks again by itself. A frame in which nothing moved allocates nothing. The sink is flushed when the component goes (the scene is torn
     * down after `Stop()` gave the running match up), so the `Abandoned` piece is posted at once.
     */
    class MahjongUploadComponent : public IComponent {
        BE_CLASS(MahjongUploadComponent)
    public:
        /// What a test replaces (a field left empty is the real thing); set before the scene is made and cleared after.
        struct Overrides {
            IWebPoster* poster = nullptr;  ///< not owned
            Optional<Path> folder;         ///< the folder of `upload.txt` (empty path: nowhere)
            Optional<bool> remembered;     ///< `MahjongGame::SavesAreRemembered()`
        };
        [[nodiscard]] static Overrides& TestOverrides() noexcept;

        MahjongUploadComponent() = default;
        ~MahjongUploadComponent() override;

        void OnAttached() override;
        void OnDraw() override;

        static MahjongUploadComponent* GetActive() noexcept {
            return s_active;
        }

        /// Whether the page can post and the component has taken over the game's upload (known after the first frame)
        [[nodiscard]] bool IsRunning() const noexcept {
            return _running;
        }
        /// Whether the first frame has read the tester's choice, or found that the page cannot post: from then on `IsConsentShown()`
        /// says whether a question is pending
        [[nodiscard]] bool HasReadChoice() const noexcept {
            return _started;
        }
        /// Whether the question is up
        [[nodiscard]] bool IsConsentShown() const noexcept {
            return _consentShown;
        }
        [[nodiscard]] const WebUploadSink& Sink() const noexcept {
            return _sink;
        }

        /// Sets the consent, keeps the choice in the file and applies it to the uploader and the origin at once. Nothing when not running.
        void Choose(UploadConsent consent);

        /// Sets the nickname (one the `Name` kind of `TextEntry` takes), keeps it in the file and, while the consent is `Granted`, in the origin of the
        /// next match. Nothing when not running.
        void SetNickname(StringView nickname);

    private:
        void OnAction(const InputEvents::ActionEvent& event);
        /// Reads the choice and gives it to the game; false when the page cannot post (then nothing more is done, ever). Called once per
        /// component, at its first frame with an active game: a game made again (a new scene) has a component of its own that does it again,
        /// and the destructor takes the sink back from the game.
        bool TakeOver(MahjongGame& game);
        /// The consent and the nickname of the prefs into the uploader and the session's origin
        void Apply(MahjongGame& game);
        void PublishConsentScreen(bool shown);
        /// Shows the rows of `Options` and grows its plate by them (once)
        void ShowOptionsRows();
        /// The variables of the rows, when the consent or the nickname of the prefs moved
        void PublishOptionsRows(const MahjongGame& game);
        /// What the nickname field's variable holds into `_nickname`, and into the prefs once the field was left
        void SyncNickname(const MahjongGame& game);
        [[nodiscard]] bool IsNicknameFocused();

        EngineWebPoster _enginePoster;
        WebUploadSink _sink;
        IWebPoster* _poster = nullptr;
        Path _folder;
        bool _remembered = false;
        bool _started = false;  ///< `TakeOver` was tried (once)
        bool _running = false;  ///< it succeeded
        bool _consentShown = false;
        // What the rows of `Options` show now
        bool _rowsPublished = false;
        UploadConsent _publishedConsent = UploadConsent::Unasked;
        String _publishedNickname;
        TextEntry _nickname{TextEntry::Kind::Name};  // what the variable `uploadNickname` holds
        bool _nicknameEdited = false;                // typed and not kept yet

        static MahjongUploadComponent* s_active;
    };

}  // namespace BECore::Mahjong
