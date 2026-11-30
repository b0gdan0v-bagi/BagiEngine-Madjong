#pragma once

#if BE_WITH_EDITOR

#include <BECore/Widgets/PanelAssets/PanelAssetHolder.h>
#include <BECore/Widgets/PanelAssets/PanelDataSources.h>
#include <Events/ConfigEvents.h>
#include <Events/SubscriptionHolder.h>
#include <Mahjong/Editor/MahjongDebugPanelModel.h>
#include <Widgets/PanelAssets/PanelInterpreter.h>

namespace BECore {
    class ConfigManager;
}

namespace BECore::Mahjong {

    class MahjongGame;

    /// The name of the panel's asset, `config/panels/<name>.xml`.
    inline constexpr StringView kMahjongDebugPanelAsset = "MahjongDebugPanel";

    /**
     * @brief The debug panel of the editor: its asset drawn over a `MahjongDebugPanelModel` into the window the editor has begun
     *        (`Editor/CLAUDE.md`).
     *
     * The first `Draw` reads the asset. A change of the file is applied at the next one, and a bad file keeps the last good asset under
     * its problems. A click runs the model's command. Main thread only, inside an ImGui frame.
     */
    class MahjongDebugPanel : public SubscriptionHolder {
    public:
        /// Both have to outlive the panel.
        MahjongDebugPanel(MahjongGame& game, const ConfigManager& configs);

        /// Draws the content alone: no `Begin`, the ImGui stacks left as found. A window no layout knows yet takes the asset's size.
        void Draw();

        [[nodiscard]] const PanelAssetHolder& GetAsset() const {
            return _asset;
        }

    private:
        void ApplyPendingChanges();
        void Load();
        /// The editor begins a game's panel at a size too small for these controls, and a `SetWindowSize` conditional on the first use is
        /// spent by that, so the first draw asks the ImGui settings itself.
        void SizeNewWindow();
        void DrawBanner() const;
        void OnConfigChanged(const ConfigEvents::ConfigChangedEvent& event);
        void OnReloadFailed(const ConfigEvents::ConfigReloadFailedEvent& event);

        MahjongGame& _game;
        const ConfigManager& _configs;
        MahjongDebugPanelModel _model;
        PanelDataSources _sources;
        PanelSourceHandle _source;  // after _sources, which it unregisters from
        PanelAssetHolder _asset;
        PanelInterpreter _interpreter;
        PanelDrawResult _result;
        uint32_t _preparedVersion = 0;
        bool _loadPending = true;
        bool _failurePending = false;
        bool _sized = false;
        String _failure;
    };

}  // namespace BECore::Mahjong

#endif  // BE_WITH_EDITOR
