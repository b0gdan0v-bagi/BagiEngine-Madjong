#include "ActionButtons.h"

#include <Mahjong/Game/RuleQuestions.h>

namespace BECore::Mahjong {

    namespace {

        constexpr const char* kChowHint = "hint.ClaimChow";
        constexpr const char* kConcealedKongHint = "hint.ConcealedKong";

        constexpr Array<ButtonSpec, kButtonCount> kSpecs{{
            {"Win", "MahjongWin", "", "button.Win", "hint.Win", 0},
            {"Mahjong", "MahjongClaimMahjong", "", "button.ClaimMahjong", "hint.ClaimMahjong", 1},
            {"Pung", "MahjongClaimPung", "", "button.ClaimPung", "hint.ClaimPung", 1},
            {"Kong", "MahjongClaimKong", "", "button.ClaimKong", "hint.ClaimKong", 1},
            {"Chow0", "MahjongClaimChow", "0", "button.ClaimChow0", kChowHint, kMaxButtonTiles},
            {"Chow1", "MahjongClaimChow", "1", "button.ClaimChow1", kChowHint, kMaxButtonTiles},
            {"Chow2", "MahjongClaimChow", "2", "button.ClaimChow2", kChowHint, kMaxButtonTiles},
            {"Pass", "MahjongPass", "", "button.Pass", "hint.Pass", 0},
            {"ConcealedKong0", "MahjongConcealedKong", "0", "button.ConcealedKong0", kConcealedKongHint, 1},
            {"ConcealedKong1", "MahjongConcealedKong", "1", "button.ConcealedKong1", kConcealedKongHint, 1},
            {"ConcealedKong2", "MahjongConcealedKong", "2", "button.ConcealedKong2", kConcealedKongHint, 1},
            {"UpgradeKong", "MahjongUpgradeKong", "", "button.UpgradeKong", "hint.UpgradeKong", 1},
            {"Declare", "MahjongDeclare", kDeclareOn.data(), "button.Declare", "hint.Declare", 0},
        }};

        static_assert(kChowButtons + static_cast<int>(ButtonKind::ClaimChow0) == static_cast<int>(ButtonKind::Pass));
        static_assert(kConcealedKongButtons + static_cast<int>(ButtonKind::ConcealedKong0) == static_cast<int>(ButtonKind::UpgradeKong));

        ButtonState& Show(ActionButtons& buttons, ButtonKind kind, const HandAction& action, const RuleSet& rules) {
            ButtonState& button = buttons[kind];
            button.shown = true;
            button.action = action;
            button.hintKey = HintKey(kind, rules);
            return button;
        }

        /// Adds a tile to picture on the button, up to the `maxTiles` of its kind; an invalid tile ("not known") is not added.
        void AddTile(ButtonState& button, ButtonKind kind, Tile tile) {
            if (tile.IsValid() && button.tileCount < SpecOf(kind).maxTiles) {
                button.tiles[static_cast<size_t>(button.tileCount++)] = tile;
            }
        }

        ButtonKind Offset(ButtonKind first, int index) noexcept {
            return static_cast<ButtonKind>(static_cast<int>(first) + index);
        }

    }  // namespace

    const ButtonSpec& SpecOf(ButtonKind kind) noexcept {
        return kSpecs[static_cast<size_t>(kind)];
    }

    Optional<ButtonKind> ButtonOf(StringView action, StringView value) noexcept {
        for (size_t i = 0; i < kSpecs.size(); ++i) {
            if (action == kSpecs[i].action && value == kSpecs[i].value) {
                return static_cast<ButtonKind>(i);
            }
        }
        // The toggle emits the state it asks for, so the button also answers to the other value
        if (action == SpecOf(ButtonKind::Declare).action && value == kDeclareOff) {
            return ButtonKind::Declare;
        }
        return std::nullopt;
    }

    StringView HintKey(ButtonKind kind, const RuleSet& rules) noexcept {
        if (kind == ButtonKind::Declare && IsCallingOptional(rules)) {
            return "hint.Declare.optional";
        }
        return SpecOf(kind).hintKey;
    }

    String WordOf(const UIStrings& strings, ButtonKind kind) {
        return Tr(strings, SpecOf(kind).wordKey);
    }

    String HintOf(const UIStrings& strings, ButtonKind kind, const RuleSet& rules) {
        return Tr(strings, HintKey(kind, rules));
    }

    ActionButtons MakeActionButtons(const Vector<HandAction>& legal, Optional<Tile> pendingTile, const RuleSet& rules) {
        const Tile pending = pendingTile.value_or(Tile{});
        ActionButtons buttons;
        int chows = 0;
        int concealedKongs = 0;
        for (const HandAction& action : legal) {
            switch (action.kind) {
                case ActionKind::Discard:
                    if (action.declareCalling) {
                        // The flag is set by the toggle: no action of its own, only the hint
                        buttons[ButtonKind::Declare].shown = true;
                        buttons[ButtonKind::Declare].hintKey = HintKey(ButtonKind::Declare, rules);
                    }
                    break;
                case ActionKind::DeclareWin:
                    Show(buttons, ButtonKind::Win, action, rules);
                    break;
                case ActionKind::ConcealedKong:
                    if (concealedKongs < kConcealedKongButtons) {
                        const ButtonKind kind = Offset(ButtonKind::ConcealedKong0, concealedKongs++);
                        AddTile(Show(buttons, kind, action, rules), kind, action.tile);
                    }
                    break;
                case ActionKind::UpgradeKong:
                    AddTile(Show(buttons, ButtonKind::UpgradeKong, action, rules), ButtonKind::UpgradeKong, action.tile);
                    break;
                case ActionKind::Pass:
                    Show(buttons, ButtonKind::Pass, action, rules);
                    break;
                // No button yet: the control API alone offers it.
                case ActionKind::AbortDraw:
                    break;
                case ActionKind::Claim:
                    switch (action.claim) {
                        case ClaimKind::Chow:
                            if (chows < kChowButtons) {
                                const ButtonKind kind = Offset(ButtonKind::ClaimChow0, chows++);
                                ButtonState& button = Show(buttons, kind, action, rules);
                                for (int k = 0; k < kMaxButtonTiles; ++k) {
                                    AddTile(button, kind, Tile::Suited(action.chowFirst.Suit(), action.chowFirst.Rank() + k));
                                }
                            }
                            break;
                        case ClaimKind::Pung:
                            AddTile(Show(buttons, ButtonKind::ClaimPung, action, rules), ButtonKind::ClaimPung, pending);
                            break;
                        case ClaimKind::Kong:
                            AddTile(Show(buttons, ButtonKind::ClaimKong, action, rules), ButtonKind::ClaimKong, pending);
                            break;
                        case ClaimKind::Mahjong:
                            AddTile(Show(buttons, ButtonKind::ClaimMahjong, action, rules), ButtonKind::ClaimMahjong, pending);
                            break;
                    }
                    break;
            }
        }
        return buttons;
    }

    ChowTakes ChowTilesTaken(const ActionButtons& buttons, Tile pending, Optional<ButtonKind> hovered) {
        ChowTakes takes;
        if (!pending.IsValid()) {
            return takes;
        }
        Optional<ButtonKind> chosen;
        if (hovered && *hovered >= ButtonKind::ClaimChow0 && *hovered <= ButtonKind::ClaimChow2 && buttons[*hovered].shown) {
            chosen = hovered;
        } else {
            for (int i = 0; i < kChowButtons; ++i) {
                const ButtonKind kind = static_cast<ButtonKind>(static_cast<int>(ButtonKind::ClaimChow0) + i);
                if (!buttons[kind].shown) {
                    continue;
                }
                if (chosen) {
                    return takes;  // several chows and none hovered: nothing to say which
                }
                chosen = kind;
            }
        }
        if (!chosen) {
            return takes;
        }
        const ButtonState& button = buttons[*chosen];
        bool skipped = false;
        for (int t = 0; t < button.tileCount; ++t) {
            const Tile tile = button.tiles[static_cast<size_t>(t)];
            if (!skipped && SameKind(tile, pending)) {
                skipped = true;
            } else if (takes.count < 2) {
                takes.tiles[static_cast<size_t>(takes.count++)] = tile;
            }
        }
        if (!skipped || takes.count != 2) {
            return ChowTakes{};
        }
        return takes;
    }

}  // namespace BECore::Mahjong
