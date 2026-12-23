#include "RulePresets.h"

#include <BECore/Reflection/ReaderLimits.h>
#include <BECore/Reflection/XmlDeserializer.h>
#include <Generated/MahjongRulePresetFiles.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Rules/ScoreTableReader.h>

namespace BECore::Mahjong {

    namespace {

        constexpr StringView kRootElement = "rules";
        constexpr const char* kNameAttribute = "name";
        constexpr const char* kBaseAttribute = "base";

        /// What a file says about itself, before its rules are read. The views are into the document.
        struct PresetHead {
            StringView name;
            Optional<StringView> base;
        };

        [[nodiscard]] bool IsPresetName(StringView name) noexcept {
            return !name.empty() && name.size() <= kMaxRulePresetNameLength &&
                   eastl::all_of(name.begin(), name.end(), [](char character) { return (character >= 'a' && character <= 'z') || (character >= '0' && character <= '9') || character == '-'; });
        }

        [[nodiscard]] std::expected<PresetHead, String> ReadHead(StringView text, pugi::xml_document& document) {
            if (text.size() > ReaderLimits::kMaxXmlDocumentBytes) {
                return std::unexpected(String("rules preset: the file is larger than the limit of an XML document"));
            }
            const pugi::xml_parse_result parsed = document.load_buffer(text.data(), text.size(), pugi::parse_default, pugi::encoding_utf8);
            if (!parsed) {
                return std::unexpected(Format("rules preset: not an XML document: {} (at byte {})", parsed.description(), parsed.offset));
            }
            const pugi::xml_node root = document.document_element();
            if (StringView(root.name()) != kRootElement) {
                return std::unexpected(Format("rules preset: the root element is '{}', not '{}'", root.name(), kRootElement));
            }
            const pugi::xml_attribute name = root.attribute(kNameAttribute);
            if (!name) {
                return std::unexpected(String("rules preset: name: missing"));
            }
            PresetHead head;
            head.name = name.value();
            if (!IsPresetName(head.name)) {
                return std::unexpected(Format("rules preset: name: '{}' is not a name (a-z, 0-9 and '-', at most {} characters)", head.name, kMaxRulePresetNameLength));
            }
            if (const pugi::xml_attribute base = root.attribute(kBaseAttribute)) {
                head.base = StringView(base.value());
            }
            return head;
        }

        [[nodiscard]] const RulePreset* FindIn(Span<const RulePreset> presets, StringView name) noexcept {
            for (const RulePreset& preset : presets) {
                if (preset.name.ToStringView() == name) {
                    return &preset;
                }
            }
            return nullptr;
        }

        /// A name that stands twice among the attributes and child elements of @p element. The XML reader takes the first and says
        /// nothing, so what the second one holds would be lost without a word.
        [[nodiscard]] Optional<StringView> RepeatedName(const pugi::xml_node& element) {
            Vector<StringView> seen;
            const auto repeats = [&seen](StringView name) {
                if (eastl::find(seen.begin(), seen.end(), name) != seen.end()) {
                    return true;
                }
                seen.push_back(name);
                return false;
            };
            for (const pugi::xml_attribute attribute : element.attributes()) {
                if (repeats(attribute.name())) {
                    return StringView(attribute.name());
                }
            }
            for (const pugi::xml_node child : element.children()) {
                if (child.type() == pugi::node_element && repeats(child.name())) {
                    return StringView(child.name());
                }
            }
            return std::nullopt;
        }

        /// The path of a name used twice in the root or in one of its elements: the two levels a rule set is written in.
        [[nodiscard]] Optional<String> RepeatedKey(const pugi::xml_node& root) {
            if (const Optional<StringView> name = RepeatedName(root)) {
                return String(*name);
            }
            for (const pugi::xml_node child : root.children()) {
                if (const Optional<StringView> name = RepeatedName(child)) {
                    return Format("{}.{}", child.name(), *name);
                }
            }
            return std::nullopt;
        }

        /// Reads the values that `root`, the root element of a preset file, writes over `rules` (an absent one stays), or says what is
        /// wrong, naming the preset and the key. The score table is passed over.
        [[nodiscard]] std::expected<void, String> ReadValues(const pugi::xml_node& root, StringView presetName, RuleSet& rules) {
            if (const Optional<String> repeated = RepeatedKey(root)) {
                return std::unexpected(Format("rules preset '{}': {}: written twice", presetName, *repeated));
            }
            XmlDeserializer reader;
            reader.LoadFromXmlNode(XmlNode(root));
            reader.SetStrictValues(true);
            reader.SetDiagnostics(DiagnosticsMode::Error);
            reader.NoteKnownKey(kNameAttribute);
            reader.NoteKnownKey(kBaseAttribute);
            // The score table is an element beside the values, which their reader passes over
            if (root.attribute(kScoreTableElement.data())) {
                return std::unexpected(Format("rules preset '{}': {}: is an element, not an attribute", presetName, kScoreTableElement));
            }
            reader.NoteKnownKey(kScoreTableElement);
            rules.Deserialize(reader);
            reader.FinishLoad();
            if (reader.HasErrors()) {
                const DeserializeError& error = reader.GetErrors().front();
                return std::unexpected(Format("rules preset '{}': {}: {}", presetName, error.path, error.errorMessage));
            }
            return {};
        }

        /// The key to blame for rules that are not playable. Each part is put into the classic rules alone, since its bounds are its own;
        /// only the minimum score is held to another value (the limit as the rounding cuts it), so it is what is left.
        [[nodiscard]] StringView UnplayableKey(const RuleSet& rules) noexcept {
            if (ScoreTableOf(rules) == nullptr) {
                return kScoreTableElement;
            }
            if (rules.flowers && rules.doraWall) {
                return "doraWall";
            }
            const auto playableAlone = [&rules](auto member) {
                MahjongSettings settings;
                settings.rules.*member = rules.*member;
                return IsPlayable(settings);
            };
            if (!playableAlone(&RuleSet::points)) {
                return "points";
            }
            if (!playableAlone(&RuleSet::doubles)) {
                return "doubles";
            }
            if (!playableAlone(&RuleSet::rounding)) {
                return "rounding";
            }
            if (!playableAlone(&RuleSet::severalKongsCount)) {
                return "severalKongsCount";
            }
            if (!playableAlone(&RuleSet::obviousCopies)) {
                return "obviousCopies";
            }
            if (!playableAlone(&RuleSet::eastPaymentFactor)) {
                return "eastPaymentFactor";
            }
            if (!playableAlone(&RuleSet::limit)) {
                return "limit";
            }
            if (!playableAlone(&RuleSet::startingScore)) {
                return "startingScore";
            }
            if (!playableAlone(&RuleSet::handsPerMatch)) {
                return "handsPerMatch";
            }
            return "play.minimumScore";
        }

        /// The head of the first file of `files` that is named `classic`, with `document` holding that file; none, with an error in the
        /// log, when no file reads under that name.
        [[nodiscard]] Optional<PresetHead> LoadClassicFile(Span<const RulePresetFile> files, pugi::xml_document& document) {
            for (const RulePresetFile& file : files) {
                const std::expected<PresetHead, String> head = ReadHead(file.text, document);
                if (head && head->name == kClassicRulesName) {
                    return *head;
                }
            }
            LOG_ERROR("RulePresets: no file of the preset '{}' that reads", kClassicRulesName);
            return std::nullopt;
        }

        /// The `table` element of the classic file read as a whole table. It reads nothing else of the file and makes no `RuleSet`,
        /// because every rule set, the classic preset's too, is played over this table.
        [[nodiscard]] const ScoreRuleTable* ReadClassicTable() {
            pugi::xml_document document;
            const Optional<PresetHead> head = LoadClassicFile(kRulePresetFiles, document);
            if (!head) {
                return nullptr;
            }
            const std::expected<const ScoreRuleTable*, String> table = ReadScoreTable(document.document_element().child(kScoreTableElement.data()), head->name, nullptr);
            if (!table) {
                LOG_ERROR("RulePresets: {}", table.error());
                return nullptr;
            }
            return *table;
        }

    }  // namespace

    const ScoreRuleTable* ClassicScoreTable() noexcept {
        static const ScoreRuleTable* const table = ReadClassicTable();
        return table;
    }

    const ScoreRuleTable* ScoreTableOf(const RuleSet& rules) noexcept {
        return rules.table != nullptr ? rules.table : ClassicScoreTable();
    }

    Span<const RulePresetFile> ShippedRulePresetFiles() noexcept {
        return kRulePresetFiles;
    }

    RuleSet ReadClassicRules(Span<const RulePresetFile> files) {
        pugi::xml_document document;
        const Optional<PresetHead> head = LoadClassicFile(files, document);
        if (!head) {
            return RuleSet(kEmptyRules);
        }
        if (head->base) {
            LOG_ERROR("RulePresets: rules preset '{}': base: the classic is read over no other preset", head->name);
            return RuleSet(kEmptyRules);
        }
        RuleSet rules(kEmptyRules);
        if (const std::expected<void, String> read = ReadValues(document.document_element(), head->name, rules); !read) {
            LOG_ERROR("RulePresets: {}", read.error());
            return RuleSet(kEmptyRules);
        }
        if (!IsPlayable(rules)) {
            LOG_ERROR("RulePresets: rules preset '{}': outside the bounds of a playable rule set", head->name);
            return RuleSet(kEmptyRules);
        }
        return rules;
    }

    const RuleSet& ClassicRules() noexcept {
        static const RuleSet rules = ReadClassicRules(ShippedRulePresetFiles());
        return rules;
    }

    std::expected<RulePreset, String> ParseRulePreset(StringView text, Span<const RulePreset> known) {
        pugi::xml_document document;
        const std::expected<PresetHead, String> head = ReadHead(text, document);
        if (!head) {
            return std::unexpected(head.error());
        }
        RuleSet rules;
        if (head->base) {
            const RulePreset* base = FindIn(known, *head->base);
            if (base == nullptr) {
                return std::unexpected(Format("rules preset '{}': base: unknown preset '{}'", head->name, *head->base));
            }
            rules = base->rules;
        }

        if (const std::expected<void, String> read = ReadValues(document.document_element(), head->name, rules); !read) {
            return std::unexpected(read.error());
        }

        if (const pugi::xml_node element = document.document_element().child(kScoreTableElement.data())) {
            const std::expected<const ScoreRuleTable*, String> table = ReadScoreTable(element, head->name, ScoreTableOf(rules));
            if (!table) {
                return std::unexpected(table.error());
            }
            rules.table = *table == ClassicScoreTable() ? nullptr : *table;
        }

        const int limit = rules.limit > 0 ? rules.limit : kDefaultLimit;
        if (rules.rounding > limit) {
            const StringView whose = rules.limit > 0 ? "preset's" : "default";
            return std::unexpected(Format("rules preset '{}': rounding: {} is above the {} limit {}, so every score would be 0", head->name, rules.rounding, whose, limit));
        }
        MahjongSettings settings;
        settings.rules = rules;
        settings.flowers = rules.flowers;
        settings.limit = limit;
        if (!IsPlayable(settings)) {
            return std::unexpected(Format("rules preset '{}': {}: outside the bounds of a playable match", head->name, UnplayableKey(rules)));
        }
        if (const RulePreset* same = FindIn(known, head->name); same != nullptr && !(same->rules == rules)) {
            return std::unexpected(Format("rules preset '{}': name: already the name of other rules", head->name));
        }
        return RulePreset{PoolString::Intern(head->name), rules, RulesHash(rules)};
    }

    std::expected<Vector<RulePreset>, String> LoadRulePresets(Span<const RulePresetFile> files) {
        Vector<pugi::xml_document> documents(files.size());
        Vector<PresetHead> heads;
        const auto fileOf = [&heads](StringView name) { return eastl::find_if(heads.begin(), heads.end(), [name](const PresetHead& head) { return head.name == name; }); };
        for (size_t index = 0; index < files.size(); ++index) {
            const std::expected<PresetHead, String> head = ReadHead(files[index].text, documents[index]);
            if (!head) {
                return std::unexpected(Format("{}: {}", files[index].fileName, head.error()));
            }
            if (const auto first = fileOf(head->name); first != heads.end()) {
                return std::unexpected(Format("{}: rules preset '{}': name: already used by {}", files[index].fileName, head->name, files[first - heads.begin()].fileName));
            }
            heads.push_back(*head);
        }
        for (size_t index = 0; index < files.size(); ++index) {
            if (const Optional<StringView> base = heads[index].base; base && fileOf(*base) == heads.end()) {
                return std::unexpected(Format("{}: rules preset '{}': base: unknown preset '{}'", files[index].fileName, heads[index].name, *base));
            }
        }

        // Passes over the files until each had its base read before it; a pass that reads nothing leaves a cycle only
        Vector<RulePreset> presets;
        Vector<bool> read(files.size(), false);
        while (presets.size() < files.size()) {
            const size_t before = presets.size();
            for (size_t index = 0; index < files.size(); ++index) {
                if (read[index] || (heads[index].base && FindIn(presets, *heads[index].base) == nullptr)) {
                    continue;
                }
                std::expected<RulePreset, String> preset = ParseRulePreset(files[index].text, presets);
                if (!preset) {
                    return std::unexpected(Format("{}: {}", files[index].fileName, preset.error()));
                }
                presets.push_back(*preset);
                read[index] = true;
            }
            if (presets.size() == before) {
                const size_t index = static_cast<size_t>(eastl::find(read.begin(), read.end(), false) - read.begin());
                return std::unexpected(Format("{}: rules preset '{}': base: a cycle of bases", files[index].fileName, heads[index].name));
            }
        }
        return presets;
    }

    Span<const RulePreset> ShippedRulePresets() {
        static const Vector<RulePreset> presets = [] {
            std::expected<Vector<RulePreset>, String> loaded = LoadRulePresets(ShippedRulePresetFiles());
            if (!loaded) {
                LOG_ERROR("RulePresets: {}", loaded.error());
                return Vector<RulePreset>();
            }
            return eastl::move(*loaded);
        }();
        return presets;
    }

    const RulePreset* FindRulePreset(StringView name) {
        return FindIn(ShippedRulePresets(), name);
    }

    RulesHashDigits FormatRulesHash(uint64_t hash) noexcept {
        RulesHashDigits digits;
        for (size_t i = 0; i < RulesHashDigits::kCount; ++i) {
            digits.text[RulesHashDigits::kCount - 1 - i] = "0123456789abcdef"[(hash >> (4 * i)) & 0xF];
        }
        return digits;
    }

    std::expected<const RulePreset*, PresetIdentityError> ResolvePresetIdentity(StringView name, StringView hashText) {
        const RulePreset* preset = FindRulePreset(name);
        if (preset == nullptr) {
            return std::unexpected(PresetIdentityError{PresetIdentityError::Kind::UnknownName, nullptr});
        }
        if (hashText != FormatRulesHash(preset->hash).View()) {
            return std::unexpected(PresetIdentityError{PresetIdentityError::Kind::WrongHash, preset});
        }
        return preset;
    }

    String ShippedRulePresetNames() {
        String names;
        for (const RulePreset& preset : ShippedRulePresets()) {
            AppendFormat(names, "{}{}", names.empty() ? "" : ", ", preset.name.ToStringView());
        }
        return names;
    }

    void ApplyPreset(MahjongSettings& settings, const RulePreset& preset) noexcept {
        const bool turnedOnApart = settings.flowers && !settings.rules.flowers;
        const bool limitOfTheRules = settings.rules.limit > 0 && settings.limit == settings.rules.limit;
        const bool scoreOfTheRules = settings.rules.startingScore > 0 && settings.startingScore == settings.rules.startingScore;
        const bool lengthOfTheRules = settings.rules.handsPerMatch > 0;
        settings.rules = preset.rules;
        settings.flowers = preset.rules.flowers || (turnedOnApart && !preset.rules.doraWall);
        if (preset.rules.limit > 0) {
            settings.limit = preset.rules.limit;
        } else if (limitOfTheRules) {
            settings.limit = kDefaultLimit;
        }
        if (preset.rules.startingScore > 0) {
            settings.startingScore = preset.rules.startingScore;
        } else if (scoreOfTheRules) {
            settings.startingScore = kStartingScore;
        }
        if (preset.rules.handsPerMatch > 0) {
            settings.handsPerMatch = preset.rules.handsPerMatch;
        } else if (lengthOfTheRules) {
            settings.handsPerMatch = kFullMatchHands;
        }
        settings.rulesName = preset.name.ToStringView() == kClassicRulesName ? PoolString() : preset.name;
    }

    void ApplyPresetKeepingLength(MahjongSettings& settings, const RulePreset& preset) noexcept {
        const Optional<MatchLength> length = MatchLengthOf(settings.rules, settings.handsPerMatch);
        ApplyPreset(settings, preset);
        if (length) {
            settings.handsPerMatch = MatchHandsOf(settings.rules, *length);
        }
    }

}  // namespace BECore::Mahjong
