#include "RulesText.h"

#include <EASTL/algorithm.h>
#include <Mahjong/Game/Deal.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/Score.h>
#include <Mahjong/Game/ScoreReading.h>
#include <Mahjong/Game/TileSet.h>
#include <Mahjong/Game/Wall.h>
#include <Mahjong/Table/ActionButtons.h>
#include <Mahjong/Table/RulePresetWords.h>
#include <Mahjong/Table/RulesTextHan.h>
#include <Mahjong/Table/ScoreText.h>

namespace BECore::Mahjong {

    namespace {

        /// The dealt tiles and East's first draw.
        inline constexpr int kEastOpeningTiles = kDealtTiles + 1;

        // No setting changes this rule: if the code does, the build fails here, then the words of the page are the fix.
        static_assert(kEastRepeatCountsAsHand, "the page of the match says that an East repeat counts as a hand");

        /// A row of tiles from the notation of `Tile.h`.
        Vector<Tile> Row(StringView notation) {
            const auto tiles = ParseTiles(notation);
            ASSERT(tiles.has_value(), "RulesText: an example row is not in the notation of Tile.h");
            return tiles.value_or(Vector<Tile>{});
        }

        /// What the page texts put in (`{dealt}`, `{winPoints}`, `{pung}`, ...), from the settings of the match, the named constants and
        /// the string table, so no text holds a number of its own. Not copyable: the views of `_args` point into `_values`.
        class RulesArgs {
        public:
            RulesArgs(const UIStrings& strings, const MahjongSettings& settings) : _strings(strings) {
                Number("tiles", static_cast<long long>(settings.flowers ? kTileSetSizeWithBonus : kTileSetSize));
                Number("bonus", kBonusCount);
                Number("flowers", kFlowerCount);
                Number("seasons", kSeasonCount);
                Number("ranks", kRanksPerSuit);
                Number("copies", kCopiesPerTile);
                Number("dealt", kDealtTiles);
                Number("winning", kWinningHandTiles);
                Number("eastDealt", kEastOpeningTiles);
                Number("pairs", kPairsInSevenPairs);
                Number("orphans", kOrphanKinds);
                Number("loose", static_cast<long long>(kLooseTiles));
                Number("deadWall", static_cast<long long>(kDeadWallTiles));

                // The points and the thresholds of the rules, the payments, the match.
                const RuleSet& rules = settings.rules;
                Number("winPoints", rules.points.win);
                Number("wallTilePoints", rules.points.winTileFromWall);
                Number("onlyTilePoints", rules.points.onlyWinningTile);
                Number("simplePung", rules.points.openSimplePung);
                Number("honourFactor", rules.points.honourFactor);
                Number("concealedFactor", rules.points.concealedFactor);
                Number("kongFactor", rules.points.kongFactor);
                Number("pairPoints", rules.points.pair);
                Number("rounding", rules.rounding);
                Number("limit", LimitCap(settings.limit, rules.rounding));
                Number("minimum", rules.play.minimumScore);
                if (ScoreUnitOf(rules) == ScoreUnit::Fan) {
                    Number("minimumFan", MinimumFanOf(rules, settings.limit));
                    Number("capFan", CapFanOf(rules, settings.limit));
                    if (const Optional<PaymentMultiples> multiples = PaymentMultiplesOf(rules, settings.limit)) {
                        Number("each", multiples->selfDraw);
                        Number("discarder", multiples->discarder);
                        Number("others", multiples->discardOthers);
                    }
                }
                Number("obviousCopies", rules.obviousCopies);
                Number("severalKongs", rules.severalKongsCount);
                Number("eastFactor", rules.eastPaymentFactor);
                Number("startScore", settings.startingScore);
                Number("fullHands", kFullMatchHands);
                Number("shortHands", kShortMatchHands);
                Number("rounds", kRoundsPerMatch);
                if (ScoreUnitOf(rules) == ScoreUnit::Han) {
                    Number("redFives", kSuitCount);
                    Number("seats", kSeatCount);
                    Number("others", kSeatCount - 1);
                    Number("reserve", static_cast<long long>(WallShapeOf(rules).reserve));
                    Number("indicatorWall", static_cast<long long>(WallShapeOf(rules).dead));
                    Number("maxKongs", kMostKongsOnTable);
                    Number("abortKinds", kTerminalKindsOfAnAbort);
                    Number("abortKongs", kKongsOfAnAbort);
                    Number("bet", rules.callingStake);
                    Number("honba", rules.honbaPayment);
                    // The giver of a tile pays the honba of every seat that would pay a self-draw
                    Number("honbaAll", static_cast<long long>(rules.honbaPayment) * (kSeatCount - 1));
                    Number("pool", rules.drawPool);
                    Number("target", rules.targetScore);
                    Number("matchHands", rules.handsPerMatch);
                    // The short match is half of the rules' own
                    Number("halfHands", rules.handsPerMatch / 2);
                    Add("bigDragons", ScoreKindName(strings, ScoreKind::BigThreeDragons));
                    Add("bigWinds", ScoreKindName(strings, ScoreKind::BigFourWinds));
                    Add("pinfu", ScoreKindName(strings, ScoreKind::Pinfu));
                    Number("fuStep", kFuStep);
                    // The dragons in the order the dora goes round them, from the white one
                    const Tile white = Row("Wd").front();
                    Add("dragon1", TileName(strings, white));
                    Add("dragon2", TileName(strings, DoraOf(white)));
                    Add("dragon3", TileName(strings, DoraOf(DoraOf(white))));
                    if (const Vector<LimitTier> tiers = LimitTiersOf(rules, settings.limit); !tiers.empty()) {
                        const LimitTier& first = tiers.front();
                        // The fewest fu with which the hands one and two han short of the first limit have it too
                        const auto leastFu = [&](int han) {
                            int fu = rules.points.win;
                            while (fu < kMaxRulePoints && TotalsOf(fu, han, settings.limit, rules).score < first.base) {
                                fu += kFuStep;
                            }
                            return fu;
                        };
                        Add("mangan", LimitTierName(strings, 0));
                        Number("lowHan", first.han - 1);
                        Number("lowFu", leastFu(first.han - 1));
                        Number("lowerHan", first.han - 2);
                        Number("lowerFu", leastFu(first.han - 2));
                    }
                }
                Add("east", WindName(strings, Wind::East));
                Add("south", WindName(strings, Wind::South));
                Add("west", WindName(strings, Wind::West));
                Add("north", WindName(strings, Wind::North));

                Add("dots", Tr(strings, "suit.Dots"));
                Add("bamboo", Tr(strings, "suit.Bamboo"));
                Add("characters", Tr(strings, "suit.Characters"));

                Add("preset", RulePresetName(strings, RulesNameOf(settings)));

                Add("mahjong", WordOf(strings, ButtonKind::ClaimMahjong));
                Add("pung", WordOf(strings, ButtonKind::ClaimPung));
                Add("kong", WordOf(strings, ButtonKind::ClaimKong));
                Add("concealedKong", WordOf(strings, ButtonKind::ConcealedKong0));
                Add("chow", WordOf(strings, ButtonKind::ClaimChow0));
                Add("pass", WordOf(strings, ButtonKind::Pass));
                Add("win", WordOf(strings, ButtonKind::Win));
                Add("upgrade", WordOf(strings, ButtonKind::UpgradeKong));
                Add("declare", WordOf(strings, ButtonKind::Declare, settings.rules));
                Add("nextHand", Tr(strings, "handover.next"));

                // Built after the last `Add`, so no growth of `_values` moves a string under a view.
                _args.reserve(_values.size());
                for (const auto& [name, value] : _values) {
                    _args.push_back({name, value});
                }
            }
            RulesArgs(const RulesArgs&) = delete;
            RulesArgs& operator=(const RulesArgs&) = delete;

            /// The text of `key` with every placeholder filled.
            [[nodiscard]] String Text(StringView key) const {
                return Tr(_strings, key, Span<const WordArg>(_args.data(), _args.size()));
            }

        private:
            void Add(StringView name, String value) {
                _values.push_back({name, eastl::move(value)});
            }
            void Number(StringView name, long long value) {
                Add(name, Format("{}", value));
            }

            const UIStrings& _strings;
            Vector<Pair<StringView, String>> _values;
            Vector<WordArg> _args;
        };

        using TileRows = Vector<Vector<Tile>>;

        /// Page 1: one suit in rank order, then the honours, then the red fives of a set that has them.
        TileRows TileRowsOfTiles(const MahjongSettings& settings) {
            Vector<Tile> suit;
            for (int rank = 1; rank <= kRanksPerSuit; ++rank) {
                suit.push_back(Tile::Suited(TileSuit::Dots, rank));
            }
            Vector<Tile> honours;
            for (int wind = 0; wind < kWindCount; ++wind) {
                honours.push_back(Tile::FromWind(wind));
            }
            for (int dragon = 0; dragon < kDragonCount; ++dragon) {
                honours.push_back(Tile::FromDragon(dragon));
            }
            TileRows rows{eastl::move(suit), eastl::move(honours)};
            if (settings.rules.redFives) {
                rows.push_back({Tile::RedFive(TileSuit::Dots), Tile::RedFive(TileSuit::Bamboo), Tile::RedFive(TileSuit::Characters)});
            }
            return rows;
        }

        /// Page 2: a whole winning hand (`kWinningHandTiles`).
        TileRows TileRowsOfSets(const MahjongSettings&) {
            return {Row("2p 3p 4p 5s 5s 5s 7m 8m 9m Rd Rd Rd 9p 9p")};
        }

        /// Page 5: the bonus tiles, the flowers then the seasons; no row on a table without them.
        TileRows TileRowsOfKongs(const MahjongSettings& settings) {
            if (!settings.flowers) {
                return {};
            }
            Vector<Tile> bonus;
            for (int index = 0; index < kFlowerCount; ++index) {
                bonus.push_back(Tile::FromFlower(index));
            }
            for (int index = 0; index < kSeasonCount; ++index) {
                bonus.push_back(Tile::FromSeason(index));
            }
            return {eastl::move(bonus)};
        }

        /// Page 6: a hand that waits (`kDealtTiles` tiles).
        TileRows TileRowsOfCalling(const MahjongSettings&) {
            return {Row("2p 3p 4p 5s 5s 5s 7m 8m 9m Ew Ew 6p 7p")};
        }

        using Items = Vector<String>;

        /// A line of the score as the score table prints it, with the numbers given by the caller.
        String ScoreItem(const UIStrings& strings, ScoreKind kind, Tile tile, int points, int doubles) {
            return ScoreLineText(strings, ScoreLine{kind, tile, points, doubles}, false);
        }

        /// A limit hand by name, as the score table prints the line that scored it.
        String LimitItem(const UIStrings& strings, ScoreKind kind) {
            return ScoreLineText(strings, ScoreLine{kind, Tile{}, 0, 0}, true);
        }

        /// The kinds of `first` to `last` that `isListed` keeps, each as `itemOf` words it, walked in enum order so a kind added between
        /// the two shows up by itself (the callers' switches assert in their `default`).
        template <typename IsListed, typename ItemOf>
        Items KindItems(ScoreKind first, ScoreKind last, IsListed isListed, ItemOf itemOf) {
            Items items;
            for (size_t kind = static_cast<size_t>(first); kind <= static_cast<size_t>(last); ++kind) {
                const auto scoreKind = static_cast<ScoreKind>(kind);
                if (isListed(scoreKind)) {
                    items.push_back(itemOf(scoreKind));
                }
            }
            return items;
        }

        /// The kinds of `first` to `last` that are worth a double, with its value.
        template <typename DoublesOf>
        Items DoublesItems(const UIStrings& strings, ScoreKind first, ScoreKind last, DoublesOf doublesOf) {
            return KindItems(first, last, [&](ScoreKind kind) { return doublesOf(kind) > 0; }, [&](ScoreKind kind) { return ScoreItem(strings, kind, Tile{}, 0, doublesOf(kind)); });
        }

        /// Page 8: worked examples of the points of a set, as the rows of the score table give them; a set worth nothing is not listed,
        /// as no score writes it. The tiles are examples, not rules: any simple, terminal and dragon would do.
        Items ItemsOfPoints(const UIStrings& strings, const MahjongSettings& settings) {
            const Tile simple = Tile::Suited(TileSuit::Dots, 5);
            const Tile terminal = Tile::Suited(TileSuit::Bamboo, kRanksPerSuit);
            const Tile dragon = Tile::FromDragon(0);
            const RuleSet& rules = settings.rules;
            Items items;
            const auto add = [&](const char* prefixKey, ScoreKind kind, Tile tile, int value) {
                if (value > 0) {
                    String line = ScoreItem(strings, kind, tile, value, 0);
                    items.push_back(prefixKey != nullptr ? Tr(strings, prefixKey, {{"line", line}}) : eastl::move(line));
                }
            };
            const auto addSet = [&](MeldKind kind, bool concealed, Tile tile) {
                const char* const prefixKey = concealed ? "rules.points.concealed" : "rules.points.open";
                add(prefixKey, kind == MeldKind::Kong ? ScoreKind::Kong : ScoreKind::Pung, tile, SetPointsOf(rules, kind, concealed, tile));
            };
            addSet(MeldKind::Pung, false, simple);
            addSet(MeldKind::Pung, false, terminal);
            addSet(MeldKind::Pung, true, simple);
            addSet(MeldKind::Kong, false, simple);
            addSet(MeldKind::Kong, true, dragon);
            add(nullptr, ScoreKind::Pair, dragon, rules.points.pair);
            if (settings.flowers) {
                add(nullptr, ScoreKind::Bonus, Tile{}, rules.points.bonus);
            }
            return items;
        }

        /// Page 9: the doubles every seat can have.
        Items ItemsOfDoubles(const UIStrings& strings, const MahjongSettings& settings) {
            const ScoreDoubles& doubles = settings.rules.doubles;
            return DoublesItems(strings, ScoreKind::DragonSet, ScoreKind::RoundBonus, [&](ScoreKind kind) {
                switch (kind) {
                    case ScoreKind::DragonSet:
                        return doubles.dragonSet;
                    case ScoreKind::OwnWindSet:
                        return doubles.ownWindSet;
                    case ScoreKind::RoundWindSet:
                        return doubles.roundWindSet;
                    case ScoreKind::OneSuitWithHonours:
                        return doubles.oneSuitWithHonours;
                    case ScoreKind::OneSuitNoHonours:
                        return doubles.oneSuitNoHonours;
                    case ScoreKind::OwnBonus:
                        return settings.flowers ? doubles.ownBonus : 0;
                    case ScoreKind::RoundBonus:
                        return settings.flowers ? doubles.roundBonus : 0;
                    default:
                        ASSERT(false, "RulesText: a kind between DragonSet and RoundBonus has no doubles here");
                        return 0;
                }
            });
        }

        /// Page 10: the doubles only the winner can have.
        Items ItemsOfWinnerDoubles(const UIStrings& strings, const MahjongSettings& settings) {
            const ScoreDoubles& doubles = settings.rules.doubles;
            const bool robbing = HasKongRobbing(settings.rules);
            return DoublesItems(strings, ScoreKind::OnlyPungs, ScoreKind::CallingFirstHand, [&](ScoreKind kind) {
                switch (kind) {
                    case ScoreKind::OnlyPungs:
                        return doubles.onlyPungs;
                    case ScoreKind::NoPoints:
                        return doubles.noPoints;
                    case ScoreKind::LooseTile:
                        return doubles.looseTile;
                    case ScoreKind::LastTile:
                        return doubles.lastTile;
                    case ScoreKind::RobbedKong:
                        return robbing ? doubles.robbedKong : 0;
                    case ScoreKind::LittleFourWinds:
                        return doubles.littleFourWinds;
                    case ScoreKind::LittleThreeDragons:
                        return doubles.littleThreeDragons;
                    case ScoreKind::TerminalsOrHonoursEverywhere:
                        return doubles.terminalsOrHonoursEverywhere;
                    case ScoreKind::FullyConcealed:
                        return doubles.fullyConcealed;
                    case ScoreKind::SeveralKongs:
                        return doubles.severalKongs;
                    case ScoreKind::ObviouslyLast:
                        return doubles.obviouslyLast;
                    case ScoreKind::CallingFirstHand:
                        return doubles.callingFirstHand;
                    default:
                        ASSERT(false, "RulesText: a kind between OnlyPungs and CallingFirstHand has no doubles here");
                        return 0;
                }
            });
        }

        /// Page 11: the limit hands that are on, by name.
        Items ItemsOfLimitHands(const UIStrings& strings, const MahjongSettings& settings) {
            const LimitHandRules& on = settings.rules.limitHands;
            return KindItems(
                ScoreKind::ConcealedPungsOneSuit, ScoreKind::LooseTileFiveDots, [&](ScoreKind kind) { return IsLimitHandOn(on, kind); }, [&](ScoreKind kind) { return LimitItem(strings, kind); });
        }

        /// A row of a table in fan as the page lists it: "Mixed one suit: 3 fan". A limit row is marked: its hand scores that line alone, which
        /// the page has to tell from a pattern that adds to the others.
        String FanItem(const UIStrings& strings, const FanRow& row) {
            const String item = ScoreLineText(strings, ScoreLine{row.kind, Tile{}, 0, row.fan}, false, ScoreUnit::Fan);
            return row.limit ? Tr(strings, "rules.fan.limitRow", {{"item", item}}) : item;
        }

        /// Fan page 1: the table from the minimum to the cap, one entry per fan; the last entry is "or more". A table longer than the page
        /// shows its top.
        Items ItemsOfFanTable(const UIStrings& strings, const MahjongSettings& settings) {
            const RuleSet& rules = settings.rules;
            const int cap = CapFanOf(rules, settings.limit);
            const int first = eastl::max({MinimumFanOf(rules, settings.limit), 1, cap - kRulesMaxItems + 1});
            Items items;
            for (int fan = first; fan <= cap; ++fan) {
                const String points = Format("{}", TotalsOf(0, fan, settings.limit, rules).score);
                items.push_back(Tr(strings, fan == cap ? "rules.fan.tableCap" : "rules.fan.table", {{"fan", Format("{}", fan)}, {"points", points}}));
            }
            return items;
        }

        /// Fan page 2: the rows of every group but the shape, in the table's order.
        Items ItemsOfFanRows(const UIStrings& strings, const MahjongSettings& settings) {
            Items items;
            for (const FanRow& row : FanRowsOf(settings.rules, settings.limit)) {
                if (row.group != ScoreGroup::Shape && items.size() < static_cast<size_t>(kRulesMaxItems)) {
                    items.push_back(FanItem(strings, row));
                }
            }
            return items;
        }

        /// The rows of the shape and the limit rows by fan, the rows of one fan in the table's order; `page` 0 is the first
        /// `kRulesMaxItems` of them, 1 the next.
        Items ItemsOfFanShapes(const UIStrings& strings, const MahjongSettings& settings, size_t page) {
            Vector<FanRow> sorted;
            for (const FanRow& row : FanRowsOf(settings.rules, settings.limit)) {
                if (row.group == ScoreGroup::Shape) {
                    const auto after = eastl::find_if(sorted.begin(), sorted.end(), [&row](const FanRow& other) { return other.fan > row.fan; });
                    sorted.insert(after, row);
                }
            }
            Items items;
            const size_t first = page * static_cast<size_t>(kRulesMaxItems);
            for (size_t i = first; i < sorted.size() && i < first + static_cast<size_t>(kRulesMaxItems); ++i) {
                items.push_back(FanItem(strings, sorted[i]));
            }
            return items;
        }
        Items ItemsOfFirstFanShapes(const UIStrings& strings, const MahjongSettings& settings) {
            return ItemsOfFanShapes(strings, settings, 0);
        }
        Items ItemsOfMoreFanShapes(const UIStrings& strings, const MahjongSettings& settings) {
            return ItemsOfFanShapes(strings, settings, 1);
        }

        bool CountsFan(const MahjongSettings& settings) {
            return ScoreUnitOf(settings.rules) == ScoreUnit::Fan;
        }
        bool HasNoRedFives(const MahjongSettings& settings) {
            return !settings.rules.redFives;
        }
        bool AsksNoMinimum(const MahjongSettings& settings) {
            return !AsksMinimum(settings.rules);
        }
        bool PaysByNoMultiple(const MahjongSettings& settings) {
            return !PaymentMultiplesOf(settings.rules, settings.limit).has_value();
        }
        bool LeavesOthersUnpaid(const MahjongSettings& settings) {
            const Optional<PaymentMultiples> multiples = PaymentMultiplesOf(settings.rules, settings.limit);
            return multiples.has_value() && multiples->discardOthers == 0;
        }

        bool HasNoLimitHand(const MahjongSettings& settings) {
            for (size_t kind = static_cast<size_t>(ScoreKind::ConcealedPungsOneSuit); kind <= static_cast<size_t>(ScoreKind::LooseTileFiveDots); ++kind) {
                if (IsLimitHandOn(settings.rules.limitHands, static_cast<ScoreKind>(kind))) {
                    return false;
                }
            }
            return true;
        }

        bool NeedsNoCalling(const MahjongSettings& settings) {
            return IsCallingOptional(settings.rules);
        }
        bool HasNoChow(const MahjongSettings& settings) {
            return !HasChows(settings.rules);
        }
        bool HasNoRobbing(const MahjongSettings& settings) {
            return !HasKongRobbing(settings.rules);
        }
        bool CountsDrawnHand(const MahjongSettings& settings) {
            return !settings.replayDrawnHand;
        }
        bool HasFlowers(const MahjongSettings& settings) {
            return settings.flowers;
        }
        bool HasNoFlowers(const MahjongSettings& settings) {
            return !settings.flowers;
        }

        /// A title or a line of `kPages` that is not true under some settings: the first row of its key that applies puts `instead` in its
        /// place, a null one leaves the line out.
        struct LineVariant {
            const char* line;
            bool (*applies)(const MahjongSettings&);
            const char* instead;
        };

        const LineVariant kLineVariants[] = {
            {"rules.tiles.line1", &HasFlowers, "rules.tiles.line1.flowers"},
            {"rules.tiles.line4", &HasFlowers, "rules.tiles.line4.flowers"},
            {"rules.tiles.line5", [](const MahjongSettings& s) { return HasNoFlowers(s) || (s.rules.doubles.ownBonus == 0 && s.rules.doubles.roundBonus == 0); }, nullptr},
            {"rules.tiles.line5", [](const MahjongSettings& s) { return CountsFan(s) && s.rules.doubles.roundBonus == 0; }, "rules.tiles.line5.ownOnly.fan"},
            {"rules.tiles.line5", [](const MahjongSettings& s) { return CountsFan(s) && s.rules.doubles.ownBonus == 0; }, "rules.tiles.line5.roundOnly.fan"},
            {"rules.tiles.line5", &CountsFan, "rules.tiles.line5.fan"},
            {"rules.tiles.line5", [](const MahjongSettings& s) { return s.rules.doubles.roundBonus == 0; }, "rules.tiles.line5.ownOnly"},
            {"rules.tiles.line5", [](const MahjongSettings& s) { return s.rules.doubles.ownBonus == 0; }, "rules.tiles.line5.roundOnly"},
            {"rules.turn.line4", &HasNoChow, "rules.turn.line4.noChow"},
            {"rules.claims.line2", &HasNoChow, "rules.claims.line2.noChow"},
            {"rules.claims.line3", &NeedsNoCalling, "rules.claims.line3.noCalling"},
            {"rules.claims.line4", &HasNoChow, "rules.claims.line4.noChow"},
            {"rules.kongs.title", &HasFlowers, "rules.kongs.title.flowers"},
            {"rules.kongs.line5", &HasNoRobbing, "rules.kongs.line5.noRobbing"},
            {"rules.kongs.line5", &NeedsNoCalling, "rules.kongs.line5.noCalling"},
            {"rules.kongs.line6", &HasNoFlowers, nullptr},
            {"rules.calling.line3", &NeedsNoCalling, "rules.calling.line3.noCalling"},
            {"rules.calling.line4", [](const MahjongSettings& s) { return s.rules.doubles.callingFirstHand == 0; }, nullptr},
            {"rules.calling.marks", [](const MahjongSettings& s) { return !NeedsNoCalling(s); }, nullptr},
            {"rules.end.line2", [](const MahjongSettings& s) { return NeedsNoCalling(s) && HasNoRobbing(s); }, "rules.end.line2.noCallingNoRobbing"},
            {"rules.end.line2", &NeedsNoCalling, "rules.end.line2.noCalling"},
            {"rules.end.line2", &HasNoRobbing, "rules.end.line2.noRobbing"},
            {"rules.end.line3", &CountsDrawnHand, "rules.end.line3.counted"},
            {"rules.end.line4", &CountsFan, "rules.end.line4.fan"},
            {"rules.end.minimum", &AsksNoMinimum, nullptr},
            {"rules.end.minimum", &CountsFan, "rules.end.minimum.fan"},
            {"rules.fan.line2", &AsksNoMinimum, nullptr},
            {"rules.fan.pay.selfDraw", &PaysByNoMultiple, "rules.fan.pay.other"},
            {"rules.fan.pay.discard", &PaysByNoMultiple, nullptr},
            {"rules.fan.pay.discard", &LeavesOthersUnpaid, "rules.fan.pay.discardAlone"},
            {"rules.points.line4", &HasNoRobbing, "rules.points.line4.noRobbing"},
            {"rules.doubles.line3", [](const MahjongSettings& s) { return s.rules.doubles.oneSuitWithHonours == 0 && s.rules.doubles.oneSuitNoHonours == 0; }, "rules.doubles.line3.noOneSuit"},
            {"rules.winner.line2", [](const MahjongSettings& s) { return HasFlowers(s) && s.rules.points.bonus > 0; }, "rules.winner.line2.flowers"},
            {"rules.winner.line3", &HasFlowers, "rules.winner.line3.flowers"},
            {"rules.limit.line1", &HasNoLimitHand, "rules.limit.none"},
            {"rules.limit.line2", &HasNoLimitHand, nullptr},
            {"rules.limit.line2",
             [](const MahjongSettings& s) {
                 const LimitHandRules& on = s.rules.limitHands;
                 return !(on.concealedPungsOneSuit && on.honoursOnly && on.terminalsOnly && on.allGreen && on.bigThreeDragons && on.bigFourWinds && on.fourKongs);
             },
             "rules.limit.line2.some"},
            {"rules.limit.line3", &HasNoLimitHand, nullptr},
            {"rules.limit.line3",
             [](const MahjongSettings& s) {
                 const LimitHandRules& on = s.rules.limitHands;
                 return !(on.sevenPairsHonours && on.sevenPairsOneSuit && on.thirteenOrphans);
             },
             "rules.limit.line3.some"},
            {"rules.limit.line4", [](const MahjongSettings& s) { return !s.rules.limitHands.lastTileOneDot && !s.rules.limitHands.looseTileFiveDots; }, nullptr},
            {"rules.limit.line4", [](const MahjongSettings& s) { return !s.rules.limitHands.lastTileOneDot; }, "rules.limit.line4.looseOnly"},
            {"rules.limit.line4", [](const MahjongSettings& s) { return !s.rules.limitHands.looseTileFiveDots; }, "rules.limit.line4.lastOnly"},
            {"rules.payments.line3", [](const MahjongSettings& s) { return s.rules.eastPaymentFactor == 1; }, "rules.payments.line3.eastSame"},
            {"rules.match.line4", &CountsDrawnHand, "rules.match.line4.counted"},
            {"rules.match.preset", [](const MahjongSettings& s) { return s.rulesName.Empty(); }, nullptr},
            {"rules.han.tiles.red", &HasNoRedFives, nullptr},
        };

        /// The key whose text stands where `line` does under `settings`; null for no line (a title always has a text).
        const char* KeyUnder(const char* line, const MahjongSettings& settings) {
            for (const LineVariant& variant : kLineVariants) {
                if (StringView(variant.line) == line && variant.applies(settings)) {
                    return variant.instead;
                }
            }
            return line;
        }

        /// One page: the key of its title, the keys of its lines (a null one ends the list), the builders of its items and examples and
        /// that of the lines a list makes, which stand after those of the keys (null for none).
        struct PageSpec {
            const char* title;
            Array<const char*, kRulesMaxLines> lines;
            Items (*items)(const UIStrings&, const MahjongSettings&);
            TileRows (*tileRows)(const MahjongSettings&);
            Items (*listLines)(const UIStrings&, const MahjongSettings&) = nullptr;
        };

        // The keys are literals on purpose: the test of the strings finds them in the sources and holds every key of the file to a user.
        const PageSpec kPages[] = {
            {"rules.tiles.title", {"rules.tiles.line1", "rules.tiles.line2", "rules.tiles.line3", "rules.tiles.line4", "rules.tiles.line5", nullptr}, nullptr, &TileRowsOfTiles},
            {"rules.sets.title", {"rules.sets.line1", "rules.sets.line2", "rules.sets.line3", "rules.sets.line4", "rules.sets.line5", nullptr}, nullptr, &TileRowsOfSets},
            {"rules.turn.title", {"rules.turn.line1", "rules.turn.line2", "rules.turn.line3", "rules.turn.line4", nullptr, nullptr}, nullptr, nullptr},
            {"rules.claims.title", {"rules.claims.line1", "rules.claims.line2", "rules.claims.line3", "rules.claims.line4", "rules.claims.line5", nullptr}, nullptr, nullptr},
            {"rules.kongs.title", {"rules.kongs.line1", "rules.kongs.line2", "rules.kongs.line3", "rules.kongs.line4", "rules.kongs.line5", "rules.kongs.line6"}, nullptr, &TileRowsOfKongs},
            {"rules.calling.title",
             {"rules.calling.line1", "rules.calling.line2", "rules.calling.line3", "rules.calling.line4", "rules.calling.line5", "rules.calling.marks"},
             nullptr,
             &TileRowsOfCalling},
            {"rules.end.title", {"rules.end.line1", "rules.end.line2", "rules.end.line3", "rules.end.line4", "rules.end.minimum", nullptr}, nullptr, nullptr},
            {"rules.points.title", {"rules.points.line1", "rules.points.line2", "rules.points.line3", "rules.points.line4", nullptr, nullptr}, &ItemsOfPoints, nullptr},
            {"rules.doubles.title", {"rules.doubles.line1", "rules.doubles.line2", "rules.doubles.line3", "rules.doubles.line4", nullptr, nullptr}, &ItemsOfDoubles, nullptr},
            {"rules.winner.title", {"rules.winner.line1", "rules.winner.line2", "rules.winner.line3", "rules.winner.line4", nullptr, nullptr}, &ItemsOfWinnerDoubles, nullptr},
            {"rules.limit.title", {"rules.limit.line1", "rules.limit.line2", "rules.limit.line3", "rules.limit.line4", nullptr, nullptr}, &ItemsOfLimitHands, nullptr},
            {"rules.payments.title", {"rules.payments.line1", "rules.payments.line2", "rules.payments.line3", "rules.payments.line4", nullptr, nullptr}, nullptr, nullptr},
            {"rules.match.title", {"rules.match.line1", "rules.match.line2", "rules.match.line3", "rules.match.line4", "rules.match.preset", nullptr}, nullptr, nullptr},
        };

        // The pages of a table in fan stand where the points and the doubles pages of the classic do (the indexes 7 to 11), so the count
        // and the scene are the same.
        constexpr int kFirstFanPage = 7;
        const PageSpec kFanPages[] = {
            {"rules.fan.title", {"rules.fan.line1", "rules.fan.line2", "rules.fan.line3", nullptr, nullptr, nullptr}, &ItemsOfFanTable, nullptr},
            {"rules.fan.rows.title", {"rules.fan.rows.line1", "rules.fan.rows.line2", "rules.fan.rows.line3", nullptr, nullptr, nullptr}, &ItemsOfFanRows, nullptr},
            {"rules.fan.shape.title", {"rules.fan.shape.line1", "rules.fan.shape.line2", nullptr, nullptr, nullptr, nullptr}, &ItemsOfFirstFanShapes, nullptr},
            {"rules.fan.more.title", {"rules.fan.more.line1", nullptr, nullptr, nullptr, nullptr, nullptr}, &ItemsOfMoreFanShapes, nullptr},
            {"rules.payments.title", {"rules.fan.pay.selfDraw", "rules.fan.pay.discard", "rules.payments.line3", "rules.payments.line4", nullptr, nullptr}, nullptr, nullptr},
        };
        static_assert(kFirstFanPage + std::size(kFanPages) < std::size(kPages), "the fan pages stand inside the pages of the classic");

        // A table in han plays by another procedure, so its pages are a list of their own. Their words are those of the shipped preset in
        // han: rules that switch off a part of its play need words of their own.
        const PageSpec kHanPages[] = {
            {"rules.tiles.title", {"rules.tiles.line1", "rules.tiles.line2", "rules.tiles.line3", "rules.tiles.line4", "rules.han.tiles.red", nullptr}, nullptr, &TileRowsOfTiles},
            {"rules.sets.title", {"rules.sets.line1", "rules.sets.line2", "rules.sets.line3", "rules.sets.line4", "rules.sets.line5", nullptr}, nullptr, &TileRowsOfSets},
            {"rules.turn.title", {"rules.turn.line1", "rules.turn.line2", "rules.turn.line3", "rules.turn.line4", nullptr, nullptr}, nullptr, nullptr},
            {"rules.claims.title",
             {"rules.claims.line1", "rules.claims.line2", "rules.han.claims.mahjong", "rules.han.claims.priority", "rules.claims.line5", "rules.han.claims.after"},
             nullptr,
             nullptr},
            {"rules.han.kongs.title", {"rules.kongs.line1", "rules.han.kongs.when", "rules.han.kongs.draw", "rules.han.kongs.dora", "rules.han.kongs.shown", "rules.kongs.line5"}, nullptr, nullptr},
            {"rules.han.riichi.title",
             {"rules.calling.line1", "rules.han.riichi.declare", "rules.han.riichi.when", "rules.han.riichi.bet", "rules.han.riichi.locked", "rules.han.riichi.ippatsu"},
             nullptr,
             &TileRowsOfCalling},
            {"rules.han.furiten.title",
             {"rules.han.furiten.own", "rules.han.furiten.passed", "rules.han.furiten.selfDraw", "rules.calling.line5", "rules.han.riichi.marks", nullptr},
             nullptr,
             nullptr},
            {"rules.end.title", {"rules.han.end.ends", "rules.han.end.win", "rules.han.end.tenpai", "rules.han.end.nagashi", "rules.han.end.screen", nullptr}, nullptr, nullptr},
            {"rules.han.draws.title",
             {"rules.han.draws.line1", "rules.han.draws.nine", "rules.han.draws.winds", "rules.han.draws.declared", "rules.han.draws.kongs", "rules.han.draws.three"},
             nullptr,
             nullptr},
            {"rules.han.yaku.title", {"rules.han.yaku.line1", "rules.han.yaku.line2", "rules.han.yaku.line3", nullptr, nullptr, nullptr}, nullptr, nullptr, &HanYakuLines<1, 1>},
            {"rules.han.yaku.more", {"rules.han.yaku.order", nullptr, nullptr, nullptr, nullptr, nullptr}, nullptr, nullptr, &HanYakuLines<2, 2>},
            {"rules.han.yaku.more", {"rules.han.yaku.rest", nullptr, nullptr, nullptr, nullptr, nullptr}, nullptr, nullptr, &HanYakuLines<3, kMaxRuleDoubles>},
            {"rules.han.dora.title", {"rules.han.dora.line1", "rules.han.dora.line2", "rules.han.dora.line3", "rules.han.dora.line4", nullptr, nullptr}, nullptr, nullptr},
            {"rules.han.yakuman.title", {"rules.han.yakuman.line1", "rules.han.yakuman.line2", nullptr, nullptr, nullptr, nullptr}, nullptr, nullptr, &HanYakumanLines},
            {"rules.han.fu.title", {"rules.han.fu.line1", "rules.han.fu.line2", "rules.han.fu.line3", nullptr, nullptr, nullptr}, &HanFuItems, nullptr},
            {"rules.han.setFu.title", {"rules.han.setFu.line1", "rules.han.setFu.line2", nullptr, nullptr, nullptr, nullptr}, &HanSetFuItems, nullptr},
            {"rules.han.limits.title", {"rules.han.limits.line1", nullptr, nullptr, nullptr, nullptr, nullptr}, nullptr, nullptr, &HanLimitLines},
            {"rules.payments.title", {"rules.han.pay.winner", "rules.han.pay.share", "rules.han.pay.honba", "rules.han.pay.bets", "rules.han.pay.several", "rules.han.pay.pao"}, nullptr, nullptr},
            {"rules.match.title", {"rules.han.match.start", "rules.han.match.round", "rules.han.match.repeat", "rules.han.match.honba", nullptr, nullptr}, nullptr, nullptr},
            {"rules.han.ends.title", {"rules.han.ends.target", "rules.han.ends.dealerFirst", "rules.han.ends.bankrupt", "rules.han.ends.places", "rules.match.preset", nullptr}, nullptr, nullptr},
        };

        Span<const PageSpec> PagesOf(const MahjongSettings& settings) noexcept {
            return ScoreUnitOf(settings.rules) == ScoreUnit::Han ? Span<const PageSpec>(kHanPages) : Span<const PageSpec>(kPages);
        }

        /// The page `page` of `settings`: of its own for a table in han or in fan, the classic's words else.
        const PageSpec& SpecOf(const MahjongSettings& settings, int page) {
            const bool fan = page >= kFirstFanPage && page < kFirstFanPage + static_cast<int>(std::size(kFanPages)) && CountsFan(settings);
            return fan ? kFanPages[static_cast<size_t>(page - kFirstFanPage)] : PagesOf(settings)[static_cast<size_t>(page)];
        }

    }  // namespace

    int RulesPageCount(const MahjongSettings& settings) noexcept {
        return static_cast<int>(PagesOf(settings).size());
    }

    RulesPage FormatRulesPage(const UIStrings& strings, const MahjongSettings& settings, int page) {
        RulesPage out;
        if (page < 0 || page >= RulesPageCount(settings)) {
            return out;
        }
        const PageSpec& spec = SpecOf(settings, page);
        const RulesArgs args(strings, settings);
        out.title = args.Text(KeyUnder(spec.title, settings));
        for (const char* line : spec.lines) {
            if (const char* key = line != nullptr ? KeyUnder(line, settings) : nullptr; key != nullptr) {
                out.lines.push_back(args.Text(key));
            }
        }
        if (spec.listLines != nullptr) {
            for (String& line : spec.listLines(strings, settings)) {
                out.lines.push_back(eastl::move(line));
            }
        }
        if (spec.items != nullptr) {
            out.items = spec.items(strings, settings);
        }
        if (spec.tileRows != nullptr) {
            out.tileRows = spec.tileRows(settings);
        }
        return out;
    }

    bool GiveSameRulesPages(const MahjongSettings& a, const MahjongSettings& b) noexcept {
        return a.rules == b.rules && a.rulesName == b.rulesName && a.flowers == b.flowers && a.limit == b.limit && a.startingScore == b.startingScore && a.replayDrawnHand == b.replayDrawnHand;
    }

    String RulesPagerText(const UIStrings& strings, const MahjongSettings& settings, int page) {
        const int total = RulesPageCount(settings);
        const int shown = eastl::clamp(page, 0, eastl::max(total - 1, 0)) + 1;
        return Tr(strings, "rules.pager", {{"n", Format("{}", shown)}, {"total", Format("{}", total)}});
    }

    int PageHeight(const RulesPage& page) noexcept {
        int height = kRulesTitleHeight + kRulesBlockGap + kRulesPagerHeight;
        const int lines = static_cast<int>(page.lines.size());
        if (lines > 0) {
            height += kRulesBlockGap + lines * kRulesLineHeight + (lines - 1) * kRulesLineGap;
        }
        const int itemRows = (static_cast<int>(page.items.size()) + kRulesItemColumns - 1) / kRulesItemColumns;
        if (itemRows > 0) {
            height += kRulesBlockGap + itemRows * kRulesItemHeight + (itemRows - 1) * kRulesItemGap;
        }
        height += static_cast<int>(page.tileRows.size()) * (kRulesBlockGap + kRulesTileHeight);
        return height;
    }

}  // namespace BECore::Mahjong
