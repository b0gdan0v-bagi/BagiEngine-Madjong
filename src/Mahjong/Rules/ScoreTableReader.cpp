#include "ScoreTableReader.h"

#include <BECore/Memory/Immortal.h>
#include <BECore/Memory/ScratchArena.h>
#include <BECore/Reflection/StrictText.h>
#include <BECore/Threading/Mutex.h>
#include <BECore/Values/Programs/ExprParser.h>
#include <BECore/Values/Programs/ProgramCompiler.h>

namespace BECore::Mahjong {

    namespace {

        // The elements of a table besides the groups, and the one a group and the limits hold.
        constexpr StringView kLineElement = "line";
        constexpr StringView kLimitsElement = "limits";
        constexpr StringView kLimitElement = "limit";
        constexpr StringView kTotalsElement = "totals";
        constexpr StringView kPaymentElement = "payment";
        constexpr StringView kWinElement = "win";
        constexpr StringView kClaimElement = "claim";

        constexpr const char* kKindAttribute = "kind";
        constexpr const char* kTileAttribute = "tile";
        constexpr const char* kWhenAttribute = "when";
        constexpr const char* kPointsAttribute = "points";
        constexpr const char* kDoublesAttribute = "doubles";
        constexpr const char* kScoreAttribute = "score";
        constexpr const char* kOffAttribute = "off";
        constexpr const char* kBeforeAttribute = "before";
        constexpr const char* kRawAttribute = "raw";
        constexpr const char* kCapAttribute = "cap";
        constexpr const char* kUnitAttribute = "unit";
        constexpr const char* kStackAttribute = "stack";
        constexpr const char* kAmountAttribute = "amount";
        constexpr const char* kMayAttribute = "may";
        constexpr const char* kMinimumAskedAttribute = "minimumAsked";
        constexpr const char* kMinimumMetAttribute = "minimumMet";
        constexpr const char* kChowAttribute = "chow";
        constexpr const char* kRobKongAttribute = "robKong";

        constexpr StringView kLineAttributes[] = {kKindAttribute, kTileAttribute, kWhenAttribute, kPointsAttribute, kDoublesAttribute, kOffAttribute, kBeforeAttribute};
        constexpr StringView kLimitAttributes[] = {kKindAttribute, kWhenAttribute, kScoreAttribute, kOffAttribute, kBeforeAttribute};
        constexpr StringView kTotalsAttributes[] = {kRawAttribute, kCapAttribute, kScoreAttribute};
        /// The attributes of `totals` a table with no base need not name: the unit is points then.
        constexpr StringView kTotalsOptionalAttributes[] = {kUnitAttribute};
        constexpr StringView kPaymentAttributes[] = {kAmountAttribute};
        constexpr StringView kLimitsAttributes[] = {kStackAttribute};
        constexpr StringView kWinAttributes[] = {kMayAttribute, kMinimumAskedAttribute, kMinimumMetAttribute};
        constexpr StringView kClaimAttributes[] = {kChowAttribute, kRobKongAttribute};

        /// The element of each group, in the order of `ScoreGroup`.
        constexpr Array<StringView, kScoreGroupCount> kGroupElements = {"winner", "setPoints", "pair", "bonusPoints", "setDoubles", "suits", "bonusDoubles", "shape", "circumstances"};

        /// The elements of a table that are no group.
        constexpr StringView kOtherElements[] = {kLimitsElement, kTotalsElement, kPaymentElement, kWinElement, kClaimElement};

        struct UnitName {
            StringView name;
            ScoreUnit unit;
        };

        /// What `unit` of `totals` says.
        constexpr UnitName kUnits[] = {{"points", ScoreUnit::Points}, {"fan", ScoreUnit::Fan}, {"han", ScoreUnit::Han}};

        struct TileSourceName {
            StringView name;
            ScoreTileSource source;
        };

        /// What `tile` of a line says; a line without the attribute is about no tile.
        constexpr TileSourceName kTileSources[] = {{"set", ScoreTileSource::Set}, {"tile", ScoreTileSource::Tile}, {"pair", ScoreTileSource::Pair}, {"winning", ScoreTileSource::Winning}};

        /// What is wrong, and where below the table element: empty for the element itself.
        struct TableError {
            String path;
            String what;
        };

        using TableStatus = std::expected<void, TableError>;

        [[nodiscard]] std::unexpected<TableError> Refuse(StringView path, String what) {
            return std::unexpected(TableError{String(path), eastl::move(what)});
        }

        [[nodiscard]] String Below(StringView path, StringView name) {
            return path.empty() ? String(name) : Format("{}.{}", path, name);
        }

        /// Every attribute of `element` is one of `allowed` or `alsoAllowed` and stands once (the XML library takes the first of two without a word).
        [[nodiscard]] TableStatus CheckAttributes(const pugi::xml_node& element, StringView path, Span<const StringView> allowed, Span<const StringView> alsoAllowed = {}) {
            for (pugi::xml_attribute attribute = element.first_attribute(); attribute; attribute = attribute.next_attribute()) {
                const StringView name = attribute.name();
                if (eastl::find(allowed.begin(), allowed.end(), name) == allowed.end() && eastl::find(alsoAllowed.begin(), alsoAllowed.end(), name) == alsoAllowed.end()) {
                    return Refuse(Below(path, name), String("unknown attribute"));
                }
                for (pugi::xml_attribute earlier = element.first_attribute(); earlier != attribute; earlier = earlier.next_attribute()) {
                    if (name == StringView(earlier.name())) {
                        return Refuse(Below(path, name), String("written twice"));
                    }
                }
            }
            return {};
        }

        [[nodiscard]] TableStatus CheckNoElements(const pugi::xml_node& element, StringView path) {
            for (const pugi::xml_node child : element.children()) {
                if (child.type() == pugi::node_element) {
                    return Refuse(Below(path, child.name()), String("unknown element"));
                }
            }
            return {};
        }

        /// Compiles the attribute `name` of a row into `formula` when the row has it; otherwise the formula stays.
        template <typename T>
        [[nodiscard]] TableStatus ReadFormula(const pugi::xml_node& element, StringView path, const char* name, ScoreScope scope, ScoreFormula<T>& formula) {
            const pugi::xml_attribute attribute = element.attribute(name);
            if (!attribute) {
                return {};
            }
            const StringView text = attribute.value();
            const auto compiled = CompileValue<T>(text, ScoreScopeDecl(scope));
            if (!compiled) {
                return Refuse(Below(path, name), Format("column {}: {}", compiled.error().column, compiled.error().message));
            }
            formula.text = String(text);
            formula.value = *compiled;
            return {};
        }

        /// The attribute `name` of `element` as true or false; `value` stays when the element does not say.
        [[nodiscard]] TableStatus ReadSwitch(const pugi::xml_node& element, StringView path, const char* name, bool& value) {
            const pugi::xml_attribute attribute = element.attribute(name);
            if (attribute && StrictText::ParseBool(attribute.value(), value) != StrictText::Status::Ok) {
                return Refuse(Below(path, name), Format("'{}' is not true or false", attribute.value()));
            }
            return {};
        }

        template <typename TRow>
        [[nodiscard]] auto FindRow(Vector<TRow>& rows, ScoreKind kind) {
            return eastl::find_if(rows.begin(), rows.end(), [kind](const TRow& row) { return row.kind == kind; });
        }

        [[nodiscard]] std::expected<ScoreKind, TableError> ReadKind(const pugi::xml_attribute& attribute, StringView path) {
            const Optional<ScoreKind> kind = EnumUtils<ScoreKind>::Cast(StringView(attribute.value()));
            if (!kind) {
                return Refuse(Below(path, attribute.name()), Format("unknown kind '{}'", attribute.value()));
            }
            return *kind;
        }

        /**
         * @brief Applies the row elements of `element` to `rows`, which hold the base's: a row the base has is changed by the
         *        attributes the file names or removed (`off`), a new one goes to the end or before the row `before` names.
         *
         * `read(rowElement, rowPath, row, isNew)` puts the attributes of this sort of row into `row`.
         */
        template <typename TRow, typename TRead>
        [[nodiscard]] TableStatus ReadRows(const pugi::xml_node& element, StringView path, StringView rowElement, Span<const StringView> attributes, Vector<TRow>& rows, TRead read,
                                           Span<const StringView> elementAttributes = {}) {
            if (const TableStatus checked = CheckAttributes(element, path, elementAttributes); !checked) {
                return checked;
            }
            Vector<ScoreKind> named;
            for (const pugi::xml_node child : element.children()) {
                if (child.type() != pugi::node_element) {
                    continue;
                }
                if (StringView(child.name()) != rowElement) {
                    return Refuse(Below(path, child.name()), String("unknown element"));
                }
                const pugi::xml_attribute kindAttribute = child.attribute(kKindAttribute);
                if (!kindAttribute) {
                    return Refuse(Below(path, rowElement), String("kind: missing"));
                }
                const auto kind = ReadKind(kindAttribute, Below(path, rowElement));
                if (!kind) {
                    return std::unexpected(kind.error());
                }
                const String rowPath = Below(path, EnumUtils<ScoreKind>::ToString(*kind));
                if (const TableStatus checked = CheckAttributes(child, rowPath, attributes); !checked) {
                    return checked;
                }
                if (const TableStatus checked = CheckNoElements(child, rowPath); !checked) {
                    return checked;
                }
                if (eastl::find(named.begin(), named.end(), *kind) != named.end()) {
                    return Refuse(rowPath, String("the kind is written twice"));
                }
                named.push_back(*kind);

                const auto found = FindRow(rows, *kind);
                const bool isNew = found == rows.end();
                bool off = false;
                if (const TableStatus status = ReadSwitch(child, rowPath, kOffAttribute, off); !status) {
                    return status;
                }
                if (off) {
                    if (isNew) {
                        return Refuse(Below(rowPath, kOffAttribute), String("the base has no such row"));
                    }
                    for (pugi::xml_attribute attribute = child.first_attribute(); attribute; attribute = attribute.next_attribute()) {
                        if (StringView(attribute.name()) != kKindAttribute && StringView(attribute.name()) != kOffAttribute) {
                            return Refuse(Below(rowPath, attribute.name()), String("a row that is off takes nothing else"));
                        }
                    }
                    rows.erase(found);
                    continue;
                }

                auto place = rows.end();
                if (const pugi::xml_attribute attribute = child.attribute(kBeforeAttribute)) {
                    if (!isNew) {
                        return Refuse(Below(rowPath, kBeforeAttribute), String("the base has the row already, which keeps its place"));
                    }
                    const auto next = ReadKind(attribute, rowPath);
                    if (!next) {
                        return std::unexpected(next.error());
                    }
                    place = FindRow(rows, *next);
                    if (place == rows.end()) {
                        return Refuse(Below(rowPath, kBeforeAttribute), Format("no row '{}' here to go before", attribute.value()));
                    }
                }
                if (!isNew) {
                    if (const TableStatus status = read(child, rowPath, *found, false); !status) {
                        return status;
                    }
                    continue;
                }
                TRow row;
                row.kind = *kind;
                if (const TableStatus status = read(child, rowPath, row, true); !status) {
                    return status;
                }
                rows.insert(place, eastl::move(row));
            }
            return {};
        }

        [[nodiscard]] TableStatus ReadLine(const pugi::xml_node& element, StringView path, ScoreGroup group, ScoreLineRow& row) {
            if (const pugi::xml_attribute attribute = element.attribute(kTileAttribute)) {
                const StringView name = attribute.value();
                const auto* const found = eastl::find_if(eastl::begin(kTileSources), eastl::end(kTileSources), [name](const TileSourceName& source) { return source.name == name; });
                if (found == eastl::end(kTileSources)) {
                    return Refuse(Below(path, kTileAttribute), Format("unknown tile source '{}'", name));
                }
                if (!OffersTileSource(group, found->source)) {
                    return Refuse(Below(path, kTileAttribute), Format("the rows of this group have no tile '{}'", name));
                }
                row.tile = found->source;
            }
            const ScoreScope scope = ScoreScopeOf(group);
            if (const TableStatus status = ReadFormula(element, path, kWhenAttribute, scope, row.when); !status) {
                return status;
            }
            if (const TableStatus status = ReadFormula(element, path, kPointsAttribute, scope, row.points); !status) {
                return status;
            }
            return ReadFormula(element, path, kDoublesAttribute, scope, row.doubles);
        }

        [[nodiscard]] TableStatus ReadLimit(const pugi::xml_node& element, StringView path, ScoreLimitRow& row, bool isNew) {
            if (isNew && !element.attribute(kScoreAttribute)) {
                return Refuse(Below(path, kScoreAttribute), String("missing"));
            }
            if (const TableStatus status = ReadFormula(element, path, kWhenAttribute, ScoreScope::Limit, row.when); !status) {
                return status;
            }
            return ReadFormula(element, path, kScoreAttribute, ScoreScope::Limit, row.score);
        }

        /// An element whose attributes are formulas of their own: a table with no base names every one, a file over a base those it
        /// changes. The `optional` attributes are never required.
        [[nodiscard]] TableStatus CheckFormulaElement(const pugi::xml_node& element, StringView path, bool isRoot, Span<const StringView> attributes, Span<const StringView> optional = {}) {
            if (const TableStatus checked = CheckAttributes(element, path, attributes, optional); !checked) {
                return checked;
            }
            if (const TableStatus checked = CheckNoElements(element, path); !checked) {
                return checked;
            }
            if (isRoot) {
                for (const StringView name : attributes) {
                    if (!element.attribute(name.data())) {
                        return Refuse(Below(path, name), String("missing from a table with no base"));
                    }
                }
            }
            return {};
        }

        [[nodiscard]] TableStatus ReadPayment(const pugi::xml_node& element, bool isRoot, ScoreFormula<int32_t>& payment) {
            if (const TableStatus checked = CheckFormulaElement(element, kPaymentElement, isRoot, kPaymentAttributes); !checked) {
                return checked;
            }
            return ReadFormula(element, kPaymentElement, kAmountAttribute, ScoreScope::Payment, payment);
        }

        [[nodiscard]] TableStatus ReadWin(const pugi::xml_node& element, bool isRoot, ScoreWinFormulas& win) {
            if (const TableStatus checked = CheckFormulaElement(element, kWinElement, isRoot, kWinAttributes); !checked) {
                return checked;
            }
            if (const TableStatus status = ReadFormula(element, kWinElement, kMayAttribute, ScoreScope::MayWin, win.may); !status) {
                return status;
            }
            if (const TableStatus status = ReadFormula(element, kWinElement, kMinimumAskedAttribute, ScoreScope::MinimumAsked, win.minimumAsked); !status) {
                return status;
            }
            return ReadFormula(element, kWinElement, kMinimumMetAttribute, ScoreScope::MinimumMet, win.minimumMet);
        }

        [[nodiscard]] TableStatus ReadClaim(const pugi::xml_node& element, bool isRoot, ScoreClaimFormulas& claim) {
            if (const TableStatus checked = CheckFormulaElement(element, kClaimElement, isRoot, kClaimAttributes); !checked) {
                return checked;
            }
            if (const TableStatus status = ReadFormula(element, kClaimElement, kChowAttribute, ScoreScope::Claim, claim.chow); !status) {
                return status;
            }
            return ReadFormula(element, kClaimElement, kRobKongAttribute, ScoreScope::Claim, claim.robKong);
        }

        /// `unit` of `totals`: kept when the element does not say (a table over a base keeps the base's, one with none is in points).
        [[nodiscard]] TableStatus ReadUnit(const pugi::xml_node& element, ScoreUnit& unit) {
            const pugi::xml_attribute attribute = element.attribute(kUnitAttribute);
            if (!attribute) {
                return {};
            }
            const StringView text = attribute.value();
            const auto* const found = eastl::find_if(eastl::begin(kUnits), eastl::end(kUnits), [text](const UnitName& each) { return each.name == text; });
            if (found == eastl::end(kUnits)) {
                return Refuse(Below(kTotalsElement, kUnitAttribute), Format("'{}' is none of 'points', 'fan' and 'han'", text));
            }
            unit = found->unit;
            return {};
        }

        [[nodiscard]] TableStatus ReadTotals(const pugi::xml_node& element, bool isRoot, ScoreRuleTable& table) {
            ScoreTotalFormulas& totals = table.totals;
            if (const TableStatus checked = CheckFormulaElement(element, kTotalsElement, isRoot, kTotalsAttributes, kTotalsOptionalAttributes); !checked) {
                return checked;
            }
            if (const TableStatus status = ReadUnit(element, table.unit); !status) {
                return status;
            }
            if (const TableStatus status = ReadFormula(element, kTotalsElement, kRawAttribute, ScoreScope::Totals, totals.raw); !status) {
                return status;
            }
            if (const TableStatus status = ReadFormula(element, kTotalsElement, kCapAttribute, ScoreScope::Totals, totals.cap); !status) {
                return status;
            }
            return ReadFormula(element, kTotalsElement, kScoreAttribute, ScoreScope::Totals, totals.score);
        }

        [[nodiscard]] TableStatus ReadElements(const pugi::xml_node& element, bool isRoot, ScoreRuleTable& table) {
            if (const TableStatus checked = CheckAttributes(element, StringView(), {}); !checked) {
                return checked;
            }
            Vector<StringView> seen;
            for (const pugi::xml_node child : element.children()) {
                if (child.type() != pugi::node_element) {
                    continue;
                }
                const StringView name = child.name();
                const auto* const group = eastl::find(kGroupElements.begin(), kGroupElements.end(), name);
                if (group == kGroupElements.end() && eastl::find(eastl::begin(kOtherElements), eastl::end(kOtherElements), name) == eastl::end(kOtherElements)) {
                    return Refuse(name, String("unknown element"));
                }
                if (eastl::find(seen.begin(), seen.end(), name) != seen.end()) {
                    return Refuse(name, String("written twice"));
                }
                seen.push_back(name);

                TableStatus status;
                if (name == kTotalsElement) {
                    status = ReadTotals(child, isRoot, table);
                } else if (name == kPaymentElement) {
                    status = ReadPayment(child, isRoot, table.payment);
                } else if (name == kWinElement) {
                    status = ReadWin(child, isRoot, table.win);
                } else if (name == kClaimElement) {
                    status = ReadClaim(child, isRoot, table.claim);
                } else if (name == kLimitsElement) {
                    status = ReadRows(
                        child, name, kLimitElement, kLimitAttributes, table.limits,
                        [](const pugi::xml_node& row, StringView path, ScoreLimitRow& limit, bool isNew) { return ReadLimit(row, path, limit, isNew); }, kLimitsAttributes);
                    if (status) {
                        status = ReadSwitch(child, name, kStackAttribute, table.limitsStack);
                    }
                } else {
                    const size_t index = static_cast<size_t>(group - kGroupElements.begin());
                    status = ReadRows(child, name, kLineElement, kLineAttributes, table.groups[index],
                                      [index](const pugi::xml_node& row, StringView path, ScoreLineRow& line, bool) { return ReadLine(row, path, static_cast<ScoreGroup>(index), line); });
                }
                if (!status) {
                    return status;
                }
            }
            if (!isRoot) {
                return {};
            }
            // A table of its own says every part, an empty group too, so that a forgotten one is no silent "no lines"
            const auto missing = [&seen](StringView name) { return eastl::find(seen.begin(), seen.end(), name) == seen.end(); };
            for (const StringView name : kGroupElements) {
                if (missing(name)) {
                    return Refuse(name, String("missing from a table with no base"));
                }
            }
            for (const StringView name : kOtherElements) {
                if (missing(name)) {
                    return Refuse(name, String("missing from a table with no base"));
                }
            }
            return {};
        }

        // ----- the canonical text -----

        /// One line of the canonical text: `name`, then the formula as `PrintExpression` writes it, nothing for a formula not given.
        /// A printed formula holds no line break, so no two tables with other rows give one text.
        void AppendFormula(String& out, StringView name, StringView formula) {
            String printed;
            if (!formula.empty()) {
                const ScratchScope scratch;
                const auto parsed = ParseExpression(formula);
                ASSERT(parsed.has_value(), "a formula that compiled parses");
                printed = parsed ? PrintExpression(*parsed) : String(formula);
            }
            AppendFormat(out, "{} {}\n", name, printed);
        }

        [[nodiscard]] String CanonicalText(const ScoreRuleTable& table) {
            String text;
            for (const ScoreGroup group : EnumUtils<ScoreGroup>::Values()) {
                AppendFormat(text, "group {}\n", group);
                for (const ScoreLineRow& row : table.Rows(group)) {
                    AppendFormat(text, "line {}\ntile {}\n", row.kind, row.tile);
                    AppendFormula(text, kWhenAttribute, row.when.text);
                    AppendFormula(text, kPointsAttribute, row.points.text);
                    AppendFormula(text, kDoublesAttribute, row.doubles.text);
                }
            }
            AppendFormat(text, "{}\n", kLimitsElement);
            if (table.limitsStack) {
                AppendFormat(text, "{} true\n", kStackAttribute);
            }
            for (const ScoreLimitRow& row : table.limits) {
                AppendFormat(text, "limit {}\n", row.kind);
                AppendFormula(text, kWhenAttribute, row.when.text);
                AppendFormula(text, kScoreAttribute, row.score.text);
            }
            AppendFormat(text, "{}\n", kTotalsElement);
            for (const UnitName& each : kUnits) {
                if (each.unit == table.unit && each.unit != ScoreUnit::Points) {
                    AppendFormat(text, "{} {}\n", kUnitAttribute, each.name);
                }
            }
            AppendFormula(text, kRawAttribute, table.totals.raw.text);
            AppendFormula(text, kCapAttribute, table.totals.cap.text);
            AppendFormula(text, kScoreAttribute, table.totals.score.text);
            AppendFormat(text, "{}\n", kPaymentElement);
            AppendFormula(text, kAmountAttribute, table.payment.text);
            AppendFormat(text, "{}\n", kWinElement);
            AppendFormula(text, kMayAttribute, table.win.may.text);
            AppendFormula(text, kMinimumAskedAttribute, table.win.minimumAsked.text);
            AppendFormula(text, kMinimumMetAttribute, table.win.minimumMet.text);
            AppendFormat(text, "{}\n", kClaimElement);
            AppendFormula(text, kChowAttribute, table.claim.chow.text);
            AppendFormula(text, kRobKongAttribute, table.claim.robKong.text);
            return text;
        }

        struct TableStore {
            Mutex mutex{BE_LOCK_SITE("Score tables")};
            Vector<UniquePtr<ScoreRuleTable>> tables;
        };

        /// The one table of the canonical text of `table`.
        [[nodiscard]] const ScoreRuleTable* Share(UniquePtr<ScoreRuleTable> table) {
            // Never destroyed: rules held by another static may outlive any destructor of this one
            static Immortal<TableStore> store;
            const LockGuard lock(store.value.mutex);
            for (const UniquePtr<ScoreRuleTable>& kept : store.value.tables) {
                if (kept->canonicalText == table->canonicalText) {
                    return kept.get();
                }
            }
            store.value.tables.push_back(eastl::move(table));
            return store.value.tables.back().get();
        }

    }  // namespace

    std::expected<const ScoreRuleTable*, String> ReadScoreTable(const pugi::xml_node& element, StringView presetName, const ScoreRuleTable* base) {
        UniquePtr<ScoreRuleTable> table = base != nullptr ? MakeUnique<ScoreRuleTable>(*base) : MakeUnique<ScoreRuleTable>();
        if (const TableStatus status = ReadElements(element, base == nullptr, *table); !status) {
            const TableError& error = status.error();
            return std::unexpected(Format("rules preset '{}': {}: {}", presetName, Below(kScoreTableElement, error.path), error.what));
        }
        table->canonicalText = CanonicalText(*table);
        table->digest = StringUtils::GetHash(table->canonicalText);
        return Share(eastl::move(table));
    }

}  // namespace BECore::Mahjong
