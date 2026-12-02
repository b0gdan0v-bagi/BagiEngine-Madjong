#pragma once

#include <BECore/Reflection/XmlDeserializer.h>
#include <BECore/Tutorial/TutorialHost.h>
#include <BECore/Tutorial/TutorialLibrary.h>
#include <BECore/Tutorial/TutorialProgress.h>
#include <BECore/Tutorial/TutorialRunner.h>
#include <Common/TempPath.h>
#include <Mahjong/Table/TutorialFacts.h>
#include <Mahjong/Table/TutorialScript.h>
#include <Mahjong/TutorialTable.h>
#include <gtest/gtest.h>
#include <tests/ShippedScene.h>

/// The shipped hand of the tutorial and its steps, a way to play the hand without a scene and a runner that writes a progress.
namespace BECore::Mahjong::Tests {

    inline String ShippedTutorialHandText() {
        return BECore::Tests::ReadFile(ShippedConfigDirectory() / "MahjongTutorialHand.xml");
    }

    /// `text` read as the hand's document; the problems are returned, not failures, so a test of a refusal can use it.
    inline TutorialScriptParse ParseTutorialHandText(const String& text) {
        XmlDeserializer reader;
        if (!reader.LoadFromString(text)) {
            ADD_FAILURE() << "not XML: " << text.c_str();
            return {};
        }
        return ParseTutorialScript(reader, kTutorialScriptName);
    }

    /// The shipped hand; a problem of the file is a failure of the test.
    inline TutorialScript ShippedTutorialScript() {
        TutorialScriptParse parse = ParseTutorialHandText(ShippedTutorialHandText());
        for (const String& error : parse.errors) {
            ADD_FAILURE() << error.c_str();
        }
        return std::move(parse.script);
    }

    /// The shipped steps; a refusal of the file is a failure of the test.
    inline TutorialLibrary ShippedTutorialSteps() {
        XmlDeserializer reader;
        if (!reader.LoadFromFile(ShippedConfigDirectory() / "MahjongTutorial.xml")) {
            ADD_FAILURE() << "the steps cannot be read";
            return {};
        }
        auto library = ReadTutorialLibrary(reader, kTutorialStepsName);
        if (!library) {
            for (const String& error : library.error()) {
                ADD_FAILURE() << error.c_str();
            }
            return {};
        }
        return std::move(*library);
    }

    /// One action of a tutorial table as a front end that holds nothing drives it: the person's offered one, or a computer's step.
    /// False once the hand is over; a table that offers the person nothing, or a refused action, is a failure of the test.
    inline bool PlayTutorialAction(TutorialTable& table) {
        TableSession& session = table.GetSession();
        if (session.GetPhase() != SessionPhase::Playing) {
            return false;
        }
        if (!session.ActorIsPerson()) {
            if (!session.StepComputer()) {
                ADD_FAILURE() << "a computer is refused after " << table.MovesDone() << " moves";
                return false;
            }
            return true;
        }
        table.SetHeld(false);
        Vector<HandAction> offered = table.GetMatch().Hand().LegalActions(kTutorialPerson);
        table.Offered(offered);
        if (offered.size() != 1U || !table.Perform(offered.front())) {
            ADD_FAILURE() << "the person is offered " << offered.size() << " actions after " << table.MovesDone() << " moves";
            return false;
        }
        table.SetHeld(false);
        return true;
    }

    /// A runner of the shipped steps over a progress, with a host that agrees to every situation and shows nothing: what writes the
    /// records a test of the progress needs.
    class TutorialRecorderRun {
    public:
        explicit TutorialRecorderRun(TutorialProgress& progress) : runner(_library, _host, progress, _strings) {}

    private:
        class AgreeingHost final : public ITutorialHost {
        public:
            const Context* GetTutorialContext() override {
                return nullptr;
            }
            bool HasTutorialSituation(PoolString /*name*/) const override {
                return true;
            }
            bool PrepareTutorialSituation(PoolString /*name*/, StringView /*argument*/) override {
                return true;
            }
        };

        UIStrings _strings;
        const TutorialLibrary _library = ShippedTutorialSteps();
        AgreeingHost _host;

    public:
        TutorialRunner runner;  // last: it borrows the others
    };

}  // namespace BECore::Mahjong::Tests
