#include "MahjongDebugPanel.h"

#if BE_WITH_EDITOR

#include <BECore/Config/ConfigManager.h>
#include <EASTL/algorithm.h>
#include <Mahjong/MahjongGame.h>
#include <Widgets/ImGuiTheme.h>
#include <imgui.h>
#include <imgui_internal.h>

namespace BECore::Mahjong {

    namespace {

        /// What the asset binds the model's view under
        constexpr StringView kModelSource = "match";
        /// The problems of a bad file that are listed; the rest are counted
        constexpr size_t kBannerIssues = 3;
        constexpr const char* kBannerId = "banner";

        bool IsPanelModel(StringView name) {
            return name == StringView(MahjongDebugPanelModel::GetStaticTypeName());
        }

    }  // namespace

    MahjongDebugPanel::MahjongDebugPanel(MahjongGame& game, const ConfigManager& configs) : _game(game), _configs(configs) {
        _source = _sources.Register(kModelSource, [this] { return _model.GetObject(); });
        Subscribe<ConfigEvents::ConfigChangedEvent, &MahjongDebugPanel::OnConfigChanged>(this);
        Subscribe<ConfigEvents::ConfigReloadFailedEvent, &MahjongDebugPanel::OnReloadFailed>(this);
    }

    void MahjongDebugPanel::Draw() {
        ApplyPendingChanges();
        _model.Update();
        SizeNewWindow();
        DrawBanner();
        if (!_interpreter.IsPrepared()) {
            return;
        }
        _interpreter.Draw(_sources, _result);
        // After the walk: a cheat changes the lists it read
        if (_result.clicked) {
            _model.RunCommand(_result.command, _result.argument);
        }
    }

    void MahjongDebugPanel::ApplyPendingChanges() {
        if (_loadPending) {
            _loadPending = false;
            Load();
        }
        // After the load, which clears the news of a failure
        if (_failurePending) {
            _failurePending = false;
            _asset.ApplyReloadFailure(_failure);
        }
    }

    void MahjongDebugPanel::Load() {
        _model.SetGame(&_game);
        const FunctionRef<bool(StringView)> knownCommand(IsMahjongDebugCommand);
        const FunctionRef<bool(StringView)> knownModel(IsPanelModel);
        PanelValidationContext context;
        context.isKnownCommand = knownCommand;
        context.isKnownModel = knownModel;
        _asset.Load(_configs, kMahjongDebugPanelAsset, context);
        if (_asset.Version() != _preparedVersion) {
            _preparedVersion = _asset.Version();
            _interpreter.Prepare(_asset.Current());
        }
    }

    void MahjongDebugPanel::SizeNewWindow() {
        if (_sized) {
            return;
        }
        _sized = true;
        const PanelAsset* asset = _asset.Current().Get();
        // The size a person gave the window, kept by the ImGui settings, stays
        if (asset != nullptr && asset->width > 0.0f && asset->height > 0.0f && ImGui::FindWindowSettingsByWindow(ImGui::GetCurrentWindow()) == nullptr) {
            ImGui::SetWindowSize(ImVec2(asset->width, asset->height));
        }
    }

    void MahjongDebugPanel::DrawBanner() const {
        const Vector<PanelIssue>& issues = _asset.Issues();
        const String& failure = _asset.Failure();
        if (issues.empty() && failure.empty()) {
            return;
        }
        ImGui::PushID(kBannerId);
        ImGui::PushStyleColor(ImGuiCol_Text, GetImGuiPalette().error);
        if (!failure.empty()) {
            ImGui::TextWrapped("Could not reload: %s", failure.c_str());
        }
        const size_t shown = eastl::min(issues.size(), kBannerIssues);
        for (size_t i = 0; i < shown; ++i) {
            ImGui::TextWrapped("%s: %s", issues[i].where.c_str(), issues[i].message.c_str());
        }
        if (issues.size() > shown) {
            ImGui::Text("and %zu more", issues.size() - shown);
        }
        ImGui::PopStyleColor();
        ImGui::PopID();
        ImGui::Separator();
    }

    void MahjongDebugPanel::OnConfigChanged(const ConfigEvents::ConfigChangedEvent& event) {
        if (event.name.ToStringView() == kMahjongDebugPanelAsset) {
            _loadPending = true;
            _failurePending = false;  // a change after a failure is the newer news
        }
    }

    void MahjongDebugPanel::OnReloadFailed(const ConfigEvents::ConfigReloadFailedEvent& event) {
        if (event.name.ToStringView() == kMahjongDebugPanelAsset) {
            _failure = event.reason;
            _failurePending = true;
        }
    }

}  // namespace BECore::Mahjong

#endif  // BE_WITH_EDITOR
