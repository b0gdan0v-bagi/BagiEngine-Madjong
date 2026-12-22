#include "MahjongUploadComponent.h"

#include <BECore/GameManager/CoreManager.h>
#include <BECore/Scene/Scene.h>
#include <BECore/Time/FrameDemand.h>
#include <BECore/Time/Time.h>
#include <BECore/UI/UICanvasComponent.h>
#include <BECore/UI/UIVars.h>
#include <Events/InputEvents.h>
#include <Generated/MahjongUploadComponent.gen.hpp>
#include <Mahjong/BuildInfo.h>
#include <Mahjong/Components/ComponentHelpers.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/Platform.h>
#include <Mahjong/UploadPrefs.h>

namespace BECore::Mahjong {

    namespace {

        /// The names this file asks for: nodes and elements of the scene files, UI variables, theme tokens, config names.
        struct Ids {
            static constexpr auto uploadChoice = "uploadChoice"_intern;
            static constexpr auto uploadNickname = "uploadNickname"_intern;
            static constexpr auto nicknameField = "NicknameField"_intern;
        };

        constexpr StringView kAcceptAction = "MahjongUploadAccept";
        constexpr StringView kDeclineAction = "MahjongUploadDecline";
        constexpr StringView kSetUploadAction = "MahjongSetUpload";
        constexpr StringView kOnValue = "on";
        constexpr StringView kOffValue = "off";
        // The node of the question (`config/nodes/MahjongConsent.xml`)
        constexpr StringView kConsentNode = "Consent";
        // The page `Options` (`config/nodes/MahjongOptions.xml`): the rows this component shows and the plate they grow
        constexpr StringView kOptionsNode = "Options";
        constexpr StringView kOptionsPlate = "Plate";
        constexpr StringView kOptionsRows[] = {"UploadRow", "NicknameRow", "NicknameNote"};

    }  // namespace

    MahjongUploadComponent* MahjongUploadComponent::s_active = nullptr;

    MahjongUploadComponent::Overrides& MahjongUploadComponent::TestOverrides() noexcept {
        static Overrides overrides;
        return overrides;
    }

    MahjongUploadComponent::~MahjongUploadComponent() {
        if (_running) {
            // The scene goes after `Stop()` gave the running match up: post what is queued now. The game may outlive the component, so it
            // must not keep a pointer to the sink
            _sink.Flush();
            if (MahjongGame* game = MahjongGame::GetActive(); game != nullptr) {
                game->GetUpload().SetSink(nullptr);
            }
        }
        if (s_active == this) {
            s_active = nullptr;
        }
    }

    void MahjongUploadComponent::OnAttached() {
        s_active = this;
        SubscribeInScene<InputEvents::ActionEvent, &MahjongUploadComponent::OnAction>(this);
    }

    bool MahjongUploadComponent::TakeOver(MahjongGame& game) {
        const Overrides& overrides = TestOverrides();
        _poster = overrides.poster != nullptr ? overrides.poster : &_enginePoster;
        if (!_poster->Available()) {
            return false;
        }
        _folder = overrides.folder.has_value() ? *overrides.folder : UploadPrefsFolder();
        _remembered = overrides.remembered.has_value() ? *overrides.remembered : game.SavesAreRemembered();
        game.GetUploadPrefs() = LoadUploadPrefs(_folder);
        // In this order, so that no match can begin recorded before the choice is applied
        _sink.SetPoster(_poster);
        game.GetUpload().SetSink(&_sink);
        Apply(game);
        // Only now: the take-over of a saved match reads the consent, the sink and the poster, which are all set above
        game.ResumeUpload();
        ShowOptionsRows();
        return true;
    }

    void MahjongUploadComponent::Apply(MahjongGame& game) {
        const UploadPrefs& prefs = game.GetUploadPrefs();
        game.GetUpload().SetConsent(prefs.consent, _remembered);
        // A nickname goes into a log only while the consent is `Granted`: a local file never carries a name that was not sent
        const StringView nickname = prefs.consent == UploadConsent::Granted ? StringView(prefs.nickname) : StringView();
        game.GetLocalSession().SetLogOrigin(MakeMatchOrigin(kBrowserBuild, nickname));
    }

    void MahjongUploadComponent::Choose(UploadConsent consent) {
        MahjongGame* game = MahjongGame::GetActive();
        if (!_running || game == nullptr) {
            return;
        }
        game->GetUploadPrefs().consent = consent;
        // A failed write (no folder) leaves the choice for this visit only
        StoreUploadPrefs(_folder, game->GetUploadPrefs());
        Apply(*game);
        PublishConsentScreen(consent == UploadConsent::Unasked);
    }

    void MahjongUploadComponent::SetNickname(StringView nickname) {
        MahjongGame* game = MahjongGame::GetActive();
        if (!_running || game == nullptr) {
            return;
        }
        game->GetUploadPrefs().nickname.assign(nickname.data(), nickname.size());
        StoreUploadPrefs(_folder, game->GetUploadPrefs());
        Apply(*game);
    }

    void MahjongUploadComponent::ShowOptionsRows() {
        Scene& scene = GetScene();
        for (const StringView row : kOptionsRows) {
            UICanvasComponent::SetElementVisibleByName(scene, PoolString::Intern(row), true);
        }
        const IntrusivePtr<UICanvasComponent> options = FindCanvasOf(scene, PoolString::Intern(kOptionsNode));
        UIElement* plate = options ? options->GetRoot().FindByName(PoolString::Intern(kOptionsPlate)) : nullptr;
        if (plate == nullptr || !plate->style.rect.maxHeight) {
            return;
        }
        // The file authors the plate without these rows, so each adds its height and the gap before it
        float height = plate->style.rect.maxHeight->value;
        for (const StringView name : kOptionsRows) {
            const UIElement* row = plate->FindByName(PoolString::Intern(name));
            if (row != nullptr && row->style.rect.maxHeight) {
                height += row->style.rect.maxHeight->value + plate->style.stack.spacing;
            }
        }
        plate->style.rect.maxHeight = UILength::Px(height);
        options->Invalidate();
    }

    void MahjongUploadComponent::PublishOptionsRows(const MahjongGame& game) {
        const UploadPrefs& prefs = game.GetUploadPrefs();
        const bool nicknameMoved = !_rowsPublished || _publishedNickname != prefs.nickname;
        if (!nicknameMoved && _publishedConsent == prefs.consent) {
            return;
        }
        _rowsPublished = true;
        _publishedConsent = prefs.consent;
        UIVars& vars = CoreManager::GetUIVars();
        switch (prefs.consent) {
            case UploadConsent::Granted:
                vars.Set(Ids::uploadChoice, kOnValue);
                break;
            case UploadConsent::Declined:
                vars.Set(Ids::uploadChoice, kOffValue);
                break;
            case UploadConsent::Unasked:
                vars.Set(Ids::uploadChoice, StringView());
                break;
        }
        // Only a moved nickname: the variable may hold what is being typed
        if (nicknameMoved) {
            _publishedNickname = prefs.nickname;
            if (!_nickname.Replace(prefs.nickname)) {
                _nickname.Clear();
            }
            _nicknameEdited = false;
            vars.Set(Ids::uploadNickname, StringView(_nickname.Text()));
        }
    }

    void MahjongUploadComponent::SyncNickname(const MahjongGame& game) {
        if (!_rowsPublished) {
            return;  // what an earlier scene left in the variable is not typing
        }
        UIVars& vars = CoreManager::GetUIVars();
        if (const StringView value = vars.Get(Ids::uploadNickname); value != StringView(_nickname.Text())) {
            if (_nickname.Replace(value)) {
                _nicknameEdited = true;
            } else {
                vars.Set(Ids::uploadNickname, StringView(_nickname.Text()));
            }
        }
        // A page closed from under the field has left it too
        if (_nicknameEdited && !(game.IsOptionsOpen() && IsNicknameFocused())) {
            _nicknameEdited = false;
            SetNickname(_nickname.Text());
        }
    }

    bool MahjongUploadComponent::IsNicknameFocused() {
        const IntrusivePtr<UICanvasComponent> options = FindCanvasOf(GetScene(), PoolString::Intern(kOptionsNode));
        const UIElement* focused = options != nullptr ? options->GetTextFocus() : nullptr;
        return focused != nullptr && focused->name == Ids::nicknameField;
    }

    void MahjongUploadComponent::PublishConsentScreen(bool shown) {
        if (shown == _consentShown) {
            return;
        }
        _consentShown = shown;
        UICanvasComponent::SetVisibleByName(GetScene(), PoolString::Intern(kConsentNode), shown);
    }

    void MahjongUploadComponent::OnDraw() {
        if (_started && !_running) {
            return;
        }
        MahjongGame* game = MahjongGame::GetActive();
        if (game == nullptr) {
            return;
        }
        if (!_started) {
            _started = true;
            _running = TakeOver(*game);
            if (!_running) {
                return;
            }
        }
        PublishConsentScreen(game->GetUploadPrefs().consent == UploadConsent::Unasked);
        SyncNickname(*game);  // first, so that what was typed is not overwritten by what the prefs held
        PublishOptionsRows(*game);
        // Game time and no sum of frames: a loop on demand sleeps through the back-off
        _sink.Pump(CoreManager::GetTime().GetTotalTime());
        if (const Optional<double> next = _sink.NextPostTime()) {
            CoreManager::GetFrameDemand().WakeAtGameTime(*next);
        }
    }

    void MahjongUploadComponent::OnAction(const InputEvents::ActionEvent& event) {
        if (!_running) {
            return;
        }
        const StringView action = event.action.ToStringView();
        if (action == kSetUploadAction) {
            // A click when the page is not up, or under the question, is stale
            const MahjongGame* game = MahjongGame::GetActive();
            if (game == nullptr || !game->IsOptionsOpen() || _consentShown) {
                return;
            }
            if (const StringView value = event.value.ToStringView(); value == kOnValue || value == kOffValue) {
                Choose(value == kOnValue ? UploadConsent::Granted : UploadConsent::Declined);
            }
            return;
        }
        if (!_consentShown) {
            return;
        }
        if (action == kAcceptAction) {
            Choose(UploadConsent::Granted);
        } else if (action == kDeclineAction) {
            Choose(UploadConsent::Declined);
        }
    }

}  // namespace BECore::Mahjong
