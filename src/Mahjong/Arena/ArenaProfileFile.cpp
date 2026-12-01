#include "ArenaProfileFile.h"

#include <BECore/File/File.h>
#include <BECore/Reflection/ReaderLimits.h>
#include <BECore/Values/Programs/ProgramCompiler.h>
#include <BECore/Values/Value.h>
#include <Mahjong/Arena/ArenaPlayer.h>
#include <Mahjong/Game/BotFacts.h>

namespace BECore::Mahjong::Arena {

    namespace {

        constexpr StringView kRootElement = "botProfile";
        constexpr StringView kKnobsElement = "knobs";
        constexpr StringView kDiscardElement = "discard";
        constexpr StringView kWaitElement = "wait";
        constexpr StringView kKeyElement = "key";
        constexpr StringView kExprAttribute = "expr";

        /// An element that holds elements only. Text would be dropped without a word.
        [[nodiscard]] Optional<String> CheckHolder(const pugi::xml_node& element) {
            if (const pugi::xml_attribute attribute = element.first_attribute()) {
                return Format("<{}>: unknown attribute \"{}\"", element.name(), attribute.name());
            }
            for (const pugi::xml_node child : element.children()) {
                if (child.type() != pugi::node_element) {
                    return Format("<{}>: text is not expected here", element.name());
                }
            }
            return std::nullopt;
        }

        [[nodiscard]] Optional<String> ReadKnobs(const pugi::xml_node& element, LevelProfile& profile) {
            if (element.first_child()) {
                return Format("<{}>: a knob is an attribute, the element holds nothing", kKnobsElement);
            }
            KnobsSet set{};
            for (const pugi::xml_attribute attribute : element.attributes()) {
                if (const Optional<String> error = SetProfileKnob(attribute.name(), attribute.value(), profile, set)) {
                    return Format("<{}>: {}", kKnobsElement, *error);
                }
            }
            return std::nullopt;
        }

        /// The formula of `<key expr="..."/>`, the one attribute a key has; `where` names the key in an error.
        [[nodiscard]] std::expected<StringView, String> FormulaOf(const pugi::xml_node& key, StringView where) {
            Optional<StringView> formula;
            for (const pugi::xml_attribute attribute : key.attributes()) {
                if (StringView(attribute.name()) != kExprAttribute) {
                    return std::unexpected(Format("{}: unknown attribute \"{}\"", where, attribute.name()));
                }
                if (formula.has_value()) {
                    return std::unexpected(Format("{}: \"{}\" is written twice", where, kExprAttribute));
                }
                formula = StringView(attribute.value());
            }
            if (!formula.has_value()) {
                return std::unexpected(Format("{}: no \"{}\"", where, kExprAttribute));
            }
            if (key.first_child()) {
                return std::unexpected(Format("{}: a key holds nothing", where));
            }
            return *formula;
        }

        [[nodiscard]] Optional<String> ReadOrder(const pugi::xml_node& element, BotOrder& order) {
            if (const Optional<String> error = CheckHolder(element)) {
                return error;
            }
            for (const pugi::xml_node key : element.children()) {
                if (StringView(key.name()) != kKeyElement) {
                    return Format("<{}>: unknown element <{}> (an order holds <{}> elements)", element.name(), key.name(), kKeyElement);
                }
                // `BotOrder` cannot grow past its bound, so this comes before the push
                if (order.size() == kBotOrderKeyMax) {
                    return Format("<{}>: more than {} keys", element.name(), kBotOrderKeyMax);
                }
                const String where = Format("<{}> key {}", element.name(), order.size() + 1);
                const std::expected<StringView, String> formula = FormulaOf(key, where);
                if (!formula.has_value()) {
                    return formula.error();
                }
                const auto value = CompileValue<int32_t>(*formula, GetBotFactsDecl().declaration);
                if (!value.has_value()) {
                    return Format("{}: {}", where, FormatProgramError(*formula, value.error()));
                }
                order.push_back(*value);
            }
            if (order.empty()) {
                return Format("<{}>: an order needs a <{}> (leave the element out for the order of the level)", element.name(), kKeyElement);
            }
            return std::nullopt;
        }

        [[nodiscard]] Optional<String> ReadRoot(const pugi::xml_node& root, LevelProfile& profile, BotRating& rating) {
            if (StringView(root.name()) != kRootElement) {
                return Format("the root element is <{}>, not <{}>", root.name(), kRootElement);
            }
            if (const Optional<String> error = CheckHolder(root)) {
                return error;
            }
            bool knobsRead = false;
            bool discardRead = false;
            bool waitRead = false;
            for (const pugi::xml_node child : root.children()) {
                const StringView name = child.name();
                bool* const read = name == kKnobsElement ? &knobsRead : name == kDiscardElement ? &discardRead : name == kWaitElement ? &waitRead : nullptr;
                if (read == nullptr) {
                    return Format("<{}>: unknown element <{}> (it holds <{}>, <{}> and <{}>)", kRootElement, name, kKnobsElement, kDiscardElement, kWaitElement);
                }
                if (*read) {
                    return Format("<{}> is written twice", name);
                }
                *read = true;
                const Optional<String> error = read == &knobsRead ? ReadKnobs(child, profile) : ReadOrder(child, read == &discardRead ? rating.discard : rating.wait);
                if (error.has_value()) {
                    return error;
                }
            }
            return std::nullopt;
        }

    }  // namespace

    std::expected<ArenaProfile, String> ParseArenaProfile(StringView text, const LevelProfile& base) {
        if (text.size() > ReaderLimits::kMaxXmlDocumentBytes) {
            return std::unexpected(String("the file is larger than the limit of an XML document"));
        }
        pugi::xml_document document;
        const pugi::xml_parse_result parsed = document.load_buffer(text.data(), text.size(), pugi::parse_default, pugi::encoding_utf8);
        if (!parsed) {
            return std::unexpected(Format("not an XML document: {} (at byte {})", parsed.description(), parsed.offset));
        }
        const pugi::xml_node root = document.document_element();
        if (root.next_sibling()) {
            return std::unexpected(String("not an XML document: more than one root element"));
        }
        IntrusivePtr<ArenaRating> rating = New<ArenaRating>();
        ArenaProfile result;
        result.profile = base;
        if (const Optional<String> error = ReadRoot(root, result.profile, rating->rating)) {
            return std::unexpected(*error);
        }
        result.profile.rating = &rating->rating;
        result.rating = eastl::move(rating);
        return result;
    }

    std::expected<ArenaProfile, String> ReadArenaProfile(StringView path, const LevelProfile& base) {
        const std::expected<String, String> text = ReadTextFile(path, ReaderLimits::kMaxXmlDocumentBytes);
        if (!text.has_value()) {
            return std::unexpected(Format("bot profile \"{}\": {}", path, text.error()));
        }
        std::expected<ArenaProfile, String> profile = ParseArenaProfile(*text, base);
        if (!profile.has_value()) {
            return std::unexpected(Format("bot profile \"{}\": {}", path, profile.error()));
        }
        return profile;
    }

}  // namespace BECore::Mahjong::Arena
