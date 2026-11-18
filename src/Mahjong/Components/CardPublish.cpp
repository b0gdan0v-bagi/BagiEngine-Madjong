#include "CardPublish.h"

#include <BECore/GameManager/CoreManager.h>
#include <BECore/UI/UICanvasComponent.h>
#include <BECore/UI/UIImageComponent.h>
#include <BECore/UI/UITextComponent.h>
#include <Mahjong/Components/ColorTokens.h>
#include <Mahjong/Table/TileAtlas.h>
#include <Mahjong/Table/UiPalette.h>

namespace BECore::Mahjong {

    namespace {

        /// The names this file asks for: theme tokens.
        struct Ids {
            static constexpr auto surfaceRaised = "surfaceRaised"_intern;
            static constexpr auto danger = "danger"_intern;
        };

        PoolString ElementName(const CardNames& names, StringView name) {
            return PoolString::Intern(Format("{}{}", names.elements, name));
        }

        PoolString IndexedElementName(const CardNames& names, StringView name, int index) {
            return PoolString::Intern(Format("{}{}{}", names.elements, name, index));
        }

        PoolString TileElementName(const CardNames& names, int row, int tile) {
            return PoolString::Intern(Format("{}Card{}Tile{}", names.elements, row, tile));
        }

        PoolString VarName(const CardNames& names, StringView name) {
            return PoolString::Intern(Format("{}{}", names.vars, name));
        }

        PoolString IndexedVarName(const CardNames& names, StringView name, int index) {
            return PoolString::Intern(Format("{}{}{}", names.vars, name, index));
        }

        /// The fill of a row of the card: the computer's choice raised, the person's own move in the colour of a pass, the others none.
        void SetRowFill(UIElement& row, CardRowKind kind) {
            switch (kind) {
                case CardRowKind::Best:
                    SetColorToken(row, row.color, Ids::surfaceRaised);
                    return;
                case CardRowKind::Yours:
                    SetColorToken(row, row.color, Ids::danger);
                    return;
                case CardRowKind::Other:
                    break;
            }
            SetPlainColor(row.color, Color{0, 0, 0, 0});
        }

        /// The colour of the steps of a row: the marks of the table when the move gets closer or farther, the text of the theme otherwise.
        void SetTrendColor(UIElement& steps, UITextComponent& label, CardTrend trend) {
            switch (trend) {
                case CardTrend::Closer:
                    SetPlainColor(label.textColor, kSafeMark);
                    return;
                case CardTrend::Farther:
                    SetPlainColor(label.textColor, kRiskyMark);
                    return;
                case CardTrend::Same:
                case CardTrend::None:
                    break;
            }
            SetColorToken(steps, label.textColor, ColorTokenIds::text);
        }

    }  // namespace

    void PublishHintCard(UICanvasComponent& canvas, const CardNames& names, const HintCard& card, bool open) {
        UIVars& vars = CoreManager::GetUIVars();
        // Every variable is set, empty where the card has nothing, so nothing of the last card stays once it is down
        vars.Set(VarName(names, "Title"), StringView(card.title));
        vars.Set(VarName(names, "Now"), StringView(card.now));
        UIElement& root = canvas.GetRoot();
        for (size_t i = 0; i < kMaxCardRows; ++i) {
            const int at = static_cast<int>(i);
            const CardRow* row = i < card.rows.size() ? &card.rows[i] : nullptr;
            vars.Set(IndexedVarName(names, "Who", at), row != nullptr ? StringView(row->who) : StringView());
            vars.Set(IndexedVarName(names, "Move", at), row != nullptr ? StringView(row->move) : StringView());
            vars.Set(IndexedVarName(names, "Steps", at), row != nullptr ? StringView(row->steps) : StringView());
            vars.Set(IndexedVarName(names, "Useful", at), row != nullptr ? StringView(row->useful) : StringView());
            const PoolString rowName = IndexedElementName(names, "CardRow", at);
            if (UIElement* element = root.FindByName(rowName)) {
                SetRowFill(*element, row != nullptr ? row->kind : CardRowKind::Other);
            }
            if (UIElement* steps = root.FindByName(IndexedElementName(names, "CardSteps", at)); UITextComponent* label = steps != nullptr ? steps->GetComponent<UITextComponent>() : nullptr) {
                SetTrendColor(*steps, *label, row != nullptr ? row->trend : CardTrend::None);
            }
            for (size_t k = 0; k < kMaxCardTiles; ++k) {
                const PoolString name = TileElementName(names, at, static_cast<int>(k));
                const bool shown = row != nullptr && row->tiles[k].IsValid();
                if (UIElement* element = root.FindByName(name); UIImageComponent* image = element != nullptr ? element->GetComponent<UIImageComponent>() : nullptr) {
                    image->sprite = shown ? PoolString::Intern(SpriteName(row->tiles[k])) : PoolString();
                }
                canvas.SetElementVisible(name, shown);
            }
            canvas.SetElementVisible(rowName, row != nullptr);
        }
        for (size_t i = 0; i < kMaxCardFooter; ++i) {
            vars.Set(IndexedVarName(names, "Foot", static_cast<int>(i)), i < card.footer.size() ? StringView(card.footer[i]) : StringView());
        }
        canvas.SetElementVisible(ElementName(names, "CardHead"), !card.rows.empty());
        canvas.SetElementVisible(ElementName(names, "CoachCard"), open);
    }

}  // namespace BECore::Mahjong
