#pragma once

#include <BECore/Config/StringXmlWriter.h>
#include <BECore/File/Path.h>
#include <BECore/Reflection/XmlDeserializer.h>
#include <BECore/Scene/SceneNodeFiles.h>
#include <gtest/gtest.h>

// A game's content is not mounted in the test environment: the files are read from the source tree and `<node ref>` is expanded as the engine loads it.
namespace BECore::Mahjong::Tests {

    inline Path ShippedConfigDirectory() {
        return Path(__FILE__).Parent().Parent() / "config";
    }

    inline Path ShippedSceneConfig() {
        return ShippedConfigDirectory() / "SceneConfig.xml";
    }

    inline Path ShippedNodesDirectory() {
        return ShippedConfigDirectory() / "nodes";
    }

    /// Parses the shipped scene file and expands its node references; every error of the expansion is a failure of the test. The document element is the `SceneManager` root.
    inline bool LoadShippedSceneDocument(pugi::xml_document& document) {
        const NodeExpansion expansion = LoadSceneDocument(ShippedSceneConfig(), document);
        for (const String& error : expansion.errors) {
            ADD_FAILURE() << error.c_str();
        }
        return expansion.Ok();
    }

    /// The expanded scene document as text (the text-based tests search it, so they see the node files too); empty when it could not be read.
    inline String ShippedSceneXml() {
        pugi::xml_document document;
        if (!LoadShippedSceneDocument(document)) {
            return {};
        }
        StringXmlWriter writer;
        document.save(writer, "  ", pugi::format_default);
        return std::move(writer.text);
    }

    /// Loads the expanded scene into @p deserializer, ready for `SceneManager::Deserialize`.
    inline bool LoadShippedScene(XmlDeserializer& deserializer) {
        const String xml = ShippedSceneXml();
        return !xml.empty() && deserializer.LoadFromString(xml);
    }

}  // namespace BECore::Mahjong::Tests
