#include "HudFacts.h"

#include <BECore/Bindings/BindingData.h>
#include <BECore/Cook/ContentCooker.h>
#include <Generated/HudFacts.gen.hpp>

namespace BECore::Mahjong {

    namespace {

        // Strict values, as `ReadBindings` reads: a release reads the cooked file
        const CookableConfig<BindingsDocument> kBindingsCookable{kBindingsConfigName, true};

    }  // namespace

    HudFacts MakeHudFacts(const Match& match, const TableSession& session, bool roomLineUp) {
        HudFacts facts;
        if (match.GetPhase() == MatchPhase::NotStarted) {
            return facts;
        }
        facts.matchOver = match.GetPhase() == MatchPhase::Finished;
        facts.hasLastMove = roomLineUp || (session.GetPhase() == SessionPhase::Playing && !match.Hand().Moves().empty());
        return facts;
    }

}  // namespace BECore::Mahjong
