#pragma once

#include <BECore/Utils/EnumUtils.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/ComputerSearch.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/HandAim.h>
#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/Shanten.h>

namespace BECore::Mahjong {

    /// What `KeepValue` says of a tile: the higher, the more the seat wants to keep it when the hand is no nearer to a win either way.
    inline constexpr int kKeepWorthless = 0;  // an honour that is no value tile (`ValueTilesOf`)
    inline constexpr int kKeepTerminal = 1;
    inline constexpr int kKeepSimple = 2;
    inline constexpr int kKeepValueTile = 3;  // a value tile
    static_assert(kKeepValueTile - kKeepWorthless == kKeepSpread, "the span of KeepValue that the weighted rating assumes");

    /// The most kinds of terminals and honours a hand may hold for a seat that plays for a yaku to call the abort of nine terminals:
    /// with one more it is near enough to thirteen orphans to play for them.
    inline constexpr int kMaxAbortedOrphanKinds = 9;

    /**
     * @brief The knobs the choosers read at `view`: `profile`, but for a seat that plays for a yaku (`PlaysForYaku`) without what was
     *        tuned on classic points: no whole-hand plan, plan search, weights, own-draws value, data orders or kong of a waiting
     *        hand by points. The levels then differ by their skip knobs alone.
     */
    [[nodiscard]] LevelProfile ProfileUnderRules(const TableView& view, const LevelProfile& profile) noexcept;

    /// The copies of `tile` the seat cannot see (`kCopiesPerTile - view.visible`, never below 0); 0 for a tile that is not playable.
    [[nodiscard]] int UnseenCopies(const TableView& view, Tile tile) noexcept;

    /// The value tiles of the seat of `view` under its rules (`RuleQuestions.h`). A rating takes them as an argument where it is
    /// asked in a loop; without that argument it asks for them itself.
    [[nodiscard]] ValueTiles ValueTilesOf(const TableView& view) noexcept;

    /// The number of melds the seat has (the `meldCount` of the shanten functions).
    [[nodiscard]] int MeldCountOf(const TableView& view) noexcept;

    /// The first of `view.legal` of `kind`, or null.
    [[nodiscard]] const HandAction* FindAction(const TableView& view, ActionKind kind) noexcept;

    /// The first mahjong claim of `view.legal`, or null.
    [[nodiscard]] const HandAction* FindMahjong(const TableView& view) noexcept;

    /// The face of the kind of `kind` that the seat of `view` lets go first: the plain tile, its red five when it holds no plain copy.
    /// A kind the seat does not hold gives the plain tile. Whatever builds a tile from a count of kinds goes through it.
    [[nodiscard]] Tile HeldFace(const TableView& view, Tile kind) noexcept;

    /// Whether `action`, one of `view.legal`, is one no computer takes: it gives a red five away that another listed action of the
    /// same effect keeps (the discard of a red five beside that of a plain one of its kind) or keeps one the same claim could lay
    /// down. Never true under rules with no red five. A chooser skips such an action before its rng can see a tie with it.
    [[nodiscard]] bool WastesRedFive(const TableView& view, const HandAction& action) noexcept;

    /// One of non-empty `ties` by `rng` (the first when there is only one: no number is drawn).
    template <typename TList>
    const typename TList::value_type& PickOne(const TList& ties, MahjongRng& rng) {
        return ties.size() == 1 ? ties.front() : ties[rng.Below(static_cast<uint32_t>(ties.size()))];
    }

    /// Whether a roll of `percent` comes up. A knob that is off (`percent` not above 0) draws nothing, so it moves no stream; a knob
    /// that is on draws one number from `rng` and so shifts the later tie-breaks of that player.
    [[nodiscard]] inline bool Roll(MahjongRng& rng, int percent) {
        return percent > 0 && static_cast<int>(rng.Below(kPercentBase)) < percent;
    }

    /// How much the seat whose value tiles are `values` wants to keep `tile` (`kKeep...`); it only breaks ties, efficiency decides
    /// first.
    [[nodiscard]] int KeepValue(Tile tile, const ValueTiles& values) noexcept;

    /// `KeepValue` for the seat of `view`: one that plays for a yaku keeps a dora of an open indicator and a red five as a value tile.
    [[nodiscard]] int KeepValue(const TableView& view, Tile tile, const ValueTiles& values, bool playsForYaku) noexcept;

    /// The unseen copies of the kinds that lower `aim.Distance(counts, meldCount)` (`Improving`) for a hand of `3n + 1` tiles. At
    /// distance 0 these are the unseen copies of the winning tiles of the shapes the aim looks at.
    ///
    /// Here and in the ratings below the distance a hand is rated by (`shanten`) is `aim`'s: `Shanten` for the default aim.
    [[nodiscard]] int AcceptanceOf(const TableView& view, const TileCounts& counts, int meldCount, const HandAim& aim = {});

    /// The unseen copies of the tiles that complete a hand of `3n + 1` tiles (`WinningTiles`, so seven pairs and thirteen orphans
    /// count too); nullopt when no tile does. `meldTiles`: `CountMeldTiles` of the seat's melds.
    [[nodiscard]] Optional<int> UnseenWinningCopies(const TableView& view, const TileCounts& counts, int meldCount, const TileCounts& meldTiles);

    /// A discard that leaves the hand waiting: the tile, the unseen copies of the tiles it waits on, its `KeepValue` and its danger
    /// (the number of the `Danger` grade; 0 unless the reading is asked for and an opponent has declared). `furiten`: the wait left wins
    /// by a self-draw alone (`IsWaitInFuriten`; false for a seat that does not play for a yaku).
    struct WaitingDiscard {
        Tile tile;
        int copies = 0;
        int keep = 0;
        int danger = 0;
        bool furiten = false;
    };

    /// Above the unseen copies of any wait.
    inline constexpr int kFirmWaitRank = kKindCount * kCopiesPerTile + 1;

    /// What the chooser ranks a waiting discard by, the higher the better: a wait with an unseen copy that is not in furiten above any
    /// other, then the unseen copies.
    [[nodiscard]] constexpr int WaitRank(const WaitingDiscard& discard) noexcept {
        return discard.copies > 0 && !discard.furiten ? kFirmWaitRank + discard.copies : discard.copies;
    }

    /// The listed discards with `declareCalling == declaring` that leave a waiting hand (steps 2 and 4 of the turn, and the candidates of
    /// the search), in the order of `view.legal`. With `readDanger` each carries the danger of its tile (`LevelProfile::readDanger`).
    /// A discard `WastesRedFive` names is not listed.
    /// With `waitsReachMinimum` (`LevelProfile::waitsReachMinimum`) a wait is only the tiles whose win the rules accept
    /// (`WinningTilesReaching`, `WaitReach.h`) and `copies` counts those: a discard that leaves a dead wait is not listed. Without it,
    /// and wherever no minimum is asked, the wait is the shape's. Every caller of the chooser passes the knob of its profile.
    /// With `playsForYaku` (`PlaysForYaku`) the wait is judged as the discard leaves the hand, declared or not, and in furiten or not
    /// (`WaitTerms`, `WaitReach.h`).
    [[nodiscard]] Vector<WaitingDiscard> WaitingDiscards(const TableView& view, bool declaring, bool readDanger = false, bool waitsReachMinimum = false, bool playsForYaku = false);

    /// How good the best discard of a hand of `3n + 2` tiles is: the tile, the shanten and the acceptance of the `3n + 1` tiles left.
    struct DiscardRating {
        Tile tile;
        int shanten = 0;
        int acceptance = 0;
    };

    /// One discard of a hand of `3n + 2` tiles as `BestDiscard` rates it: the tile (`HeldFace` of its kind), the shanten and the
    /// acceptance of the `3n + 1` tiles left, its `KeepValue` and its danger (the number of the `Danger` grade; 0 unless `readDanger` and an opponent has declared).
    struct DiscardOption {
        Tile tile;
        int shanten = 0;
        int acceptance = 0;
        int keep = 0;
        int danger = 0;
    };

    /**
     * @brief The best discard of the concealed tiles `counts` with `meldCount` melds (hand of `3n + 2` tiles).
     *
     * Of every kind held but those `view.barredDiscards` names (every chooser below skips them), the discards that leave the lowest `Shanten` are candidates; among them the highest `AcceptanceOf`;
     * among those the lowest danger (only with `readDanger`: `DiscardDanger.h`; a tie-break, so shanten and acceptance are never given up); among those the lowest `KeepValue`; the rest of the ties go
     * to `rng`. `view` gives the unseen copies and the winds. Used for the own turn and, with the hand after a claim (`readDanger` off), for the claims. An empty `counts` gives an invalid tile.
     */
    [[nodiscard]] DiscardRating BestDiscard(const TileCounts& counts, int meldCount, const TableView& view, MahjongRng& rng, bool readDanger = false, const HandAim& aim = {});

    /// The shanten and the acceptance `BestDiscard` finds, with no rng: `tile` is the first of the tied discards (the lowest danger when
    /// `readDanger`, then the lowest `KeepValue`, then the lowest id). For comparing hands.
    [[nodiscard]] DiscardRating BestDiscardRating(const TileCounts& counts, int meldCount, const TableView& view, bool readDanger = false, const HandAim& aim = {});
    [[nodiscard]] DiscardRating BestDiscardRating(const TileCounts& counts, int meldCount, const TableView& view, const ValueTiles& values, bool readDanger = false, const HandAim& aim = {});

    /// Every kind held and not barred (`view.barredDiscards`), rated as `BestDiscard` rates it and sorted in its order: the lowest shanten, the highest acceptance, the lowest
    /// danger (all 0 without `readDanger`), the lowest `KeepValue`, then the lowest tile id. The first entry is `BestDiscardRating`; the
    /// entries equal to it in all four numbers are the candidates `BestDiscard` picks from. Unlike `BestDiscard` it computes the
    /// acceptance of every kind.
    [[nodiscard]] Vector<DiscardOption> RateDiscards(const TileCounts& counts, int meldCount, const TableView& view, bool readDanger = false, const HandAim& aim = {});
    [[nodiscard]] Vector<DiscardOption> RateDiscards(const TileCounts& counts, int meldCount, const TableView& view, const ValueTiles& values, bool readDanger = false, const HandAim& aim = {});

    /// What `KongIsNoWorse` compares for a listed kong `action` (`ConcealedKong` or `UpgradeKong`) of the hand `counts`: the shanten and the
    /// acceptance of the hand without the kong (the four tiles, or the fourth one, out, a meld more); `tile` invalid.
    [[nodiscard]] DiscardRating RateKong(const TableView& view, const TileCounts& counts, const HandAction& action, const HandAim& aim = {});

    /// The hand a kong of the turn is compared with: the best discard of the hand as it is, or, for a locked hand (`IsHandLocked`),
    /// its one discard, the drawn tile. `tile` as `BestDiscardRating` gives it.
    [[nodiscard]] DiscardRating RatingBesideKong(const TableView& view, const TileCounts& counts, const HandAim& aim = {});

    /// Step 3's test: whether the hand without the kong of `action` is no worse than `current`, the hand as it is: a lower shanten, or
    /// the same one (at shanten 0 only with no lower acceptance). The coach judges a person's kong by it.
    /// With an aim that plays for a yaku it is also false for a kong that ends a wait: where a discard leaves a wait that has a tile
    /// to come and whose win the rules accept, the hand with the kong laid has to have such a wait too.
    [[nodiscard]] bool KongIsNoWorse(const TableView& view, const TileCounts& counts, const HandAction& action, const DiscardRating& current, const HandAim& aim = {});

    /// Whether a seat that plays for a yaku, `distance` from a ready hand as its aim measures it, gives the hand up: it has not
    /// declared, an opponent has, and `distance` is at least `LevelProfile::foldShanten` (never with that knob at 0). A hand that waits
    /// is at no distance: whoever asks has looked for the wait first.
    [[nodiscard]] bool GivesUpTheHand(const TableView& view, const LevelProfile& profile, const HandAim& aim, int distance) noexcept;

    /// The discards of the seat of `view` as one that gives the hand up ranks them, each with its danger: the lowest danger, the lowest
    /// distance, the highest acceptance, the lowest `KeepValue`, then the lowest tile id. The entries equal to the first in all four
    /// are the candidates.
    [[nodiscard]] Vector<DiscardOption> RateFoldDiscards(const TableView& view, const HandAim& aim);

    /// The rule of the turn that decided (the numbers of the list in `ChooseTurnAction`).
    CORE_ENUM(TurnStep, uint8_t,
              DeclareWin,   // 1
              Declare,      // 2: the calling hand is declared with the discard
              Kong,         // 3
              KeepWaiting,  // 4: a hand that is declared, or wins without it, keeps its wait
              Discard,      // 5: `BestDiscard` (also what a handoff placeholder says)
              Abort,        // after 1, a seat that plays for a yaku: the abort of nine terminals (`kMaxAbortedOrphanKinds`)
              Fold          // before 2, a seat that plays for a yaku: the hand is given up (`GivesUpTheHand`), no declaration and no kong
    )

    /// The chosen action and the rule that chose it.
    struct TurnDecision {
        HandAction action;
        TurnStep step = TurnStep::Discard;
    };

    /// `ChooseTurnAction` with the rule that decided; the same draws of `rng` in the same order. A search that replaces the choice reports
    /// the step of its kind of action.
    [[nodiscard]] TurnDecision DecideTurn(const TableView& view, MahjongRng& rng, const LevelProfile& profile = kNormalProfile, SearchHandoff* handoff = nullptr);

    /**
     * @brief The action of a seat that has to discard (`Phase::Discard`, `view.currentSeat == view.seat`, `view.legal` not empty).
     *
     * A locked hand (`IsHandLocked`) with no win listed takes a concealed kong that is no worse, else its one discard, with no
     * search, plan or rng. Otherwise the first rule that applies wins (`TurnStep`; the rules in order: `Game/CLAUDE.md`,
     * "Computer player"). With
     * `profile.searchWorlds` above 0 the search (`ComputerSearch.h`) runs after step 1 and may replace the choice of steps 2 to 5.
     * With `profile.weighted` step 5 is the weighted chooser (`ComputerWeights.h`). With `profile.rating` the discard of steps 2,
     * 4 and 5 is chosen by its orders (`BotRating.h`) wherever the step would have ranked by the order of `BestDiscard` or of the
     * unseen winning copies. Step 2 is taken only where declaring pays (`DeclarationPays`; else skipped, with no
     * `skipDeclarationPercent` roll), and where `view.rules` let an undeclared hand win (`MayWinUndeclared`) step 4 keeps its wait
     * too, so a kong of step 3 comes before it. Always an element of `view.legal`. A seat that does not play for a yaku does
     * not aim at seven pairs or thirteen orphans (`Shanten` does not look at them), but steps 1, 2 and 4 take them whenever the
     * model lists them.
     *
     * A seat that plays for a yaku and gives the hand up (`GivesUpTheHand`) makes the discard of `RateFoldDiscards` and nothing of
     * steps 2 to 5. A seat that plays for a yaku (`PlaysForYaku`, `docs/bot-riichi.md`) does not ask `DeclarationPays` in step 2: it declares the
     * best listed declaring discard whose wait has an unseen copy, while at least `kSeatCount` tiles are left to draw.
     *
     * While a whole-hand plan is active (`ActiveHandPlan`, `ComputerPlans.h`) no search runs, step 3 takes only a kong the plan
     * allows and step 5 is `ChoosePlanDiscard` (no skip, own-draws or weighted choice). The steps reported stay these.
     *
     * With a `handoff`, a decision that is a search is not played: the run (begun, so the one draw is made) goes into `handoff->run`
     * and `Pass` comes back as a placeholder. Any other decision is answered as without a handoff and leaves `handoff->run` empty.
     */
    [[nodiscard]] HandAction ChooseTurnAction(const TableView& view, MahjongRng& rng, const LevelProfile& profile = kNormalProfile, SearchHandoff* handoff = nullptr);

}  // namespace BECore::Mahjong
