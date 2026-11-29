#pragma once

#include <Mahjong/Table/HintCard.h>

namespace BECore {
    class UICanvasComponent;
}

namespace BECore::Mahjong {

    /**
     * The names a card of `Table/HintCard.h` is published under: `elements` starts the names of the nodes' elements (`CardHead`, `CardRow<i>`,
     * `CardSteps<i>`, `Card<i>Tile<k>`, `CoachCard`) and `vars` the `UIVars` (`Title`, `Now`, `Who<i>`, `Move<i>`, `Steps<i>`, `Useful<i>`,
     * `Foot<i>` follow it). Two cards share one publish, so a second screen with a card names its own elements and variables.
     */
    struct CardNames {
        StringView elements;
        StringView vars;
    };

    /// The card of the coach (node `HintsWhy`): `CardRow0`, `cardTitle` ...
    inline constexpr CardNames kCoachCardNames{"", "card"};
    /// The card of the hand review (node `Review`): `ReviewCardRow0`, `reviewCardTitle` ...
    inline constexpr CardNames kReviewCardNames{"Review", "reviewCard"};
    /// The card of an answered practice position (node `Practice`): `PracticeCardRow0`, `practiceCardTitle` ...
    inline constexpr CardNames kPracticeCardNames{"Practice", "practiceCard"};

    /**
     * @brief Publishes @p card into the variables and elements of @p canvas that @p names builds.
     *
     * Every variable is set (empty where the card has nothing) and every row, picture and footer element is shown or hidden, so nothing of
     * the card before stays. @p open shows or hides the element `<elements>CoachCard`, the card's container. Allocates (names are interned),
     * so a caller publishes only when the card moved.
     */
    void PublishHintCard(UICanvasComponent& canvas, const CardNames& names, const HintCard& card, bool open);

}  // namespace BECore::Mahjong
