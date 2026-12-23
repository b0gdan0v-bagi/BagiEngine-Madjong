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
            {"Pung1", "MahjongClaimPung", "1", "button.ClaimPung1", "hint.ClaimPung", 1},
            {"Kong", "MahjongClaimKong", "", "button.ClaimKong", "hint.ClaimKong", 1},
            {"Chow0", "MahjongClaimChow", "0", "button.ClaimChow0", kChowHint, kMaxButtonTiles},
            {"Chow1", "MahjongClaimChow", "1", "button.ClaimChow1", kChowHint, kMaxButtonTiles},
            {"Chow2", "MahjongClaimChow", "2", "button.ClaimChow2", kChowHint, kMaxButtonTiles},
            {"Chow3", "MahjongClaimChow", "3", "button.ClaimChow3", kChowHint, kMaxButtonTiles},
            {"Chow4", "MahjongClaimChow", "4", "button.ClaimChow4", kChowHint, kMaxButtonTiles},
            {"Pass", "MahjongPass", "", "button.Pass", "hint.Pass", 0},
            {"ConcealedKong0", "MahjongConcealedKong", "0", "button.ConcealedKong0", kConcealedKongHint, 1},
            {"ConcealedKong1", "MahjongConcealedKong", "1", "button.ConcealedKong1", kConcealedKongHint, 1},
            {"ConcealedKong2", "MahjongConcealedKong", "2", "button.ConcealedKong2", kConcealedKongHint, 1},
            {"UpgradeKong", "MahjongUpgradeKong", "", "button.UpgradeKong", "hint.UpgradeKong", 1},
            {"UpgradeKong1", "MahjongUpgradeKong", "1", "button.UpgradeKong1", "hint.UpgradeKong", 1},
            {"UpgradeKong2", "MahjongUpgradeKong", "2", "button.UpgradeKong2", "hint.UpgradeKong", 1},
            {"AbortDraw", "MahjongAbortDraw", "", "button.AbortDraw", "hint.AbortDraw", 0},
            {"Declare", "MahjongDeclare", kDeclareOn.data(), "button.Declare", "hint.Declare", 0},
        }};

        static_assert(kPungButtons + static_cast<int>(ButtonKind::ClaimPung) == static_cast<int>(ButtonKind::ClaimKong));
        static_assert(kChowButtons + static_cast<int>(ButtonKind::ClaimChow0) == static_cast<int>(ButtonKind::Pass));
        static_assert(kConcealedKongButtons + static_cast<int>(ButtonKind::ConcealedKong0) == static_cast<int>(ButtonKind::UpgradeKong));
        static_assert(kUpgradeKongButtons + static_cast<int>(ButtonKind::UpgradeKong) == static_cast<int>(ButtonKind::AbortDraw));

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

        /// The tile pictured for a claim of `pending` by a pung or a kong: the red five of the hand where the claim lays it.
        Tile ClaimedFace(Tile pending, const HandAction& action) noexcept {
            return action.takesRed && pending.IsValid() ? Tile::RedFive(pending.Suit()) : pending;
        }

        /// The `index`-th tile of the chow `action`: the five is red where the claim takes the hand's red five or the discard is it.
        Tile ChowFace(const HandAction& action, Tile pending, int index) noexcept {
            const Tile tile = Tile::Suited(action.chowFirst.Suit(), action.chowFirst.Rank() + index);
            const bool red = tile.IsValid() && tile.Rank() == Tile::kRedRank && (action.takesRed || (pending.IsRed() && SameKind(tile, pending)));
            return red ? Tile::RedFive(tile.Suit()) : tile;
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

    StringView WordKey(ButtonKind kind, const RuleSet& rules) noexcept {
        if (kind == ButtonKind::Declare && CallingNameOf(rules) == CallingName::Riichi) {
            return "button.Declare.riichi";
        }
        return SpecOf(kind).wordKey;
    }

    StringView HintKey(ButtonKind kind, const RuleSet& rules) noexcept {
        if (kind == ButtonKind::Declare) {
            if (CallingNameOf(rules) == CallingName::Riichi) {
                return "hint.Declare.riichi";
            }
            if (IsCallingOptional(rules)) {
                return "hint.Declare.optional";
            }
        }
        return SpecOf(kind).hintKey;
    }

    String WordOf(const UIStrings& strings, ButtonKind kind) {
        return Tr(strings, SpecOf(kind).wordKey);
    }

    String WordOf(const UIStrings& strings, ButtonKind kind, const RuleSet& rules) {
        return Tr(strings, WordKey(kind, rules));
    }

    String HintOf(const UIStrings& strings, ButtonKind kind, const RuleSet& rules) {
        const String bet = Format("{}", rules.callingStake);
        return Tr(strings, HintKey(kind, rules), {{"bet", bet}});
    }

    ActionButtons MakeActionButtons(const Vector<HandAction>& legal, Optional<Tile> pendingTile, const RuleSet& rules) {
        const Tile pending = pendingTile.value_or(Tile{});
        ActionButtons buttons;
        int pungs = 0;
        int chows = 0;
        int concealedKongs = 0;
        int upgradeKongs = 0;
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
                    if (upgradeKongs < kUpgradeKongButtons) {
                        const ButtonKind kind = Offset(ButtonKind::UpgradeKong, upgradeKongs++);
                        AddTile(Show(buttons, kind, action, rules), kind, action.tile);
                    }
                    break;
                case ActionKind::Pass:
                    Show(buttons, ButtonKind::Pass, action, rules);
                    break;
                case ActionKind::AbortDraw:
                    Show(buttons, ButtonKind::AbortDraw, action, rules);
                    break;
                case ActionKind::Claim:
                    switch (action.claim) {
                        case ClaimKind::Chow:
                            if (chows < kChowButtons) {
                                const ButtonKind kind = Offset(ButtonKind::ClaimChow0, chows++);
                                ButtonState& button = Show(buttons, kind, action, rules);
                                for (int k = 0; k < kMaxButtonTiles; ++k) {
                                    AddTile(button, kind, ChowFace(action, pending, k));
                                }
                            }
                            break;
                        case ClaimKind::Pung:
                            if (pungs < kPungButtons) {
                                const ButtonKind kind = Offset(ButtonKind::ClaimPung, pungs++);
                                AddTile(Show(buttons, kind, action, rules), kind, ClaimedFace(pending, action));
                            }
                            break;
                        case ClaimKind::Kong:
                            AddTile(Show(buttons, ButtonKind::ClaimKong, action, rules), ButtonKind::ClaimKong, ClaimedFace(pending, action));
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
        if (hovered && *hovered >= ButtonKind::ClaimChow0 && *hovered <= ButtonKind::ClaimChow4 && buttons[*hovered].shown) {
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
