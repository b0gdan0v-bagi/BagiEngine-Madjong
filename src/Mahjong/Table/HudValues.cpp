#include "HudValues.h"

#include <BECore/Cook/ContentCooker.h>
#include <BECore/Reflection/IDeserializer.h>
#include <BECore/Reflection/XmlDeserializer.h>
#include <BECore/Values/ValueLinkScope.h>
#include <Generated/HudValues.gen.hpp>

namespace BECore::Mahjong {

    namespace {

        // Makes the file cookable, and a typed object in the Config Editor
        const CookableConfig<HudValues> kHudValuesCookable{kHudValuesName};

    }  // namespace

    HudValuesParse ParseHudValues(IDeserializer& reader, StringView documentName) {
        HudValuesParse parse;
        reader.SetDiagnostics(DiagnosticsMode::Error);
        {
            const ValueLinkScope scope(documentName);
            parse.values.Deserialize(reader);
            reader.FinishLoad();
        }
        for (const DeserializeError& error : reader.GetErrors()) {
            const StringView path = error.path;
            const String where = path.empty() ? String() : Format("{}: ", path);
            const String line = error.line != 0 ? Format(" (line {})", error.line) : String();
            parse.errors.push_back(Format("Config '{}': {}{}{}", documentName, where, error.errorMessage, line));
        }
        return parse;
    }

    HudValuesParse ParseHudValues(const pugi::xml_node& root, StringView documentName) {
        XmlDeserializer reader;
        if (!reader.LoadFromXmlNode(XmlNode(root))) {
            HudValuesParse parse;
            parse.errors.push_back(Format("Config '{}': the document has no root element", documentName));
            return parse;
        }
        HudValuesParse parse = ParseHudValues(reader, documentName);
        // The reader takes the first `<context>` and does not look at the others
        constexpr const char* kContextElement = "context";
        if (std::distance(root.children(kContextElement).begin(), root.children(kContextElement).end()) > 1) {
            parse.errors.insert(parse.errors.begin(), Format("Config '{}': context: a document declares its context once", documentName));
        }
        return parse;
    }

}  // namespace BECore::Mahjong
