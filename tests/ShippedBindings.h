#pragma once

#include <BECore/Bindings/BindingsLibrary.h>
#include <BECore/Reflection/XmlDeserializer.h>
#include <Mahjong/Table/HudFacts.h>
#include <gtest/gtest.h>
#include <tests/ShippedScene.h>

// The game's `config/` is not mounted in the test environment, so the file is read from the source tree, as `ShippedScene.h` does.
namespace BECore::Mahjong::Tests {

    inline Path ShippedBindingsFile() {
        return ShippedConfigDirectory() / Format("{}.xml", kBindingsConfigName).c_str();
    }

    /// The shipped document read and linked as the game's `BindingsComponent` reads it; null, and a failure of the test, when it is refused.
    inline IntrusivePtr<const LinkedBindings> LoadShippedBindings() {
        XmlDeserializer deserializer;
        if (!deserializer.LoadFromFile(ShippedBindingsFile())) {
            ADD_FAILURE() << ShippedBindingsFile().CStr() << " cannot be read";
            return {};
        }
        const auto linked = ReadBindings(deserializer, kBindingsConfigName);
        if (!linked.has_value()) {
            ADD_FAILURE() << linked.error().front().c_str();
            return {};
        }
        return *linked;
    }

}  // namespace BECore::Mahjong::Tests
