#pragma once

#include <BECore/Utils/EnumUtils.h>

namespace BECore::Mahjong {

    /// What can be said of the signed-in player's rating outside a room: `Online/OnlineRatingQuery.h` finds it out, the page `Rating` of
    /// `Statistics` words it (`StatsText.h`).
    CORE_ENUM(OnlineRatingState, uint8_t,
              Idle,         // not asked, or the question was dropped
              Unavailable,  // no server address, or a build without a page
              Asking,
              SignIn,       // the page gave no ticket, or the server did not take it: the player signs in on the web page
              Unreachable,  // no connection, no answer, or none this program can use
              NoRatings,    // the server keeps none
              NoMatches,    // the account has no rated match yet
              Rated         // the record of the account has come
    )

}  // namespace BECore::Mahjong
