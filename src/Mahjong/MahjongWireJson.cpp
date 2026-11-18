#include "MahjongWireJson.h"

#include <BECore/Control/Json.h>

namespace BECore::Mahjong {

    namespace {

        constexpr StringView kTypeDiscard = "discard";
        constexpr StringView kTypeWin = "win";
        constexpr StringView kTypeConcealedKong = "concealed_kong";
        constexpr StringView kTypeUpgradeKong = "upgrade_kong";
        constexpr StringView kTypeClaim = "claim";
        constexpr StringView kTypePass = "pass";
        constexpr StringView kTypeNextHand = "next_hand";

        std::unexpected<ControlError> InvalidParams(String message) {
            return std::unexpected(MakeControlError(ControlErrors::kInvalidParams, std::move(message)));
        }

        StringView View(StringView text) {
            return text;
        }

        // ----- the names of the enums in JSON -----

        StringView ClaimName(ClaimKind kind) {
            switch (kind) {
                case ClaimKind::Chow:
                    return "chow";
                case ClaimKind::Pung:
                    return "pung";
                case ClaimKind::Kong:
                    return "kong";
                case ClaimKind::Mahjong:
                    return "mahjong";
            }
            return "chow";
        }

        /// The kind of a claim named in JSON, nullopt for another text.
        Optional<ClaimKind> ClaimFromName(StringView name) {
            for (const ClaimKind kind : {ClaimKind::Chow, ClaimKind::Pung, ClaimKind::Kong, ClaimKind::Mahjong}) {
                if (name == ClaimName(kind)) {
                    return kind;
                }
            }
            return std::nullopt;
        }

        // ----- the pieces of the state -----

        Json LineToJson(const ScoreLine& line) {
            Json json = Json::object();
            json["kind"] = MakeJsonString(EnumUtils<ScoreKind>::ToString(line.kind));
            json["tile"] = TileToJson(line.tile);
            json["points"] = line.points;
            json["doubles"] = line.doubles;
            return json;
        }

        // ----- reading what a client sent -----

        std::expected<Tile, ControlError> ReadTile(const Json& object, StringView key) {
            const auto text = GetJsonString(object, key);
            if (!text) {
                return InvalidParams(Format("'{}' has to be a string with a tile such as \"5p\", \"Ew\", \"Rd\"", key));
            }
            const Optional<Tile> tile = TryParse(StringView(text->data(), text->size()));
            if (!tile) {
                return InvalidParams(Format("'{}' is not a tile: \"{}\"", key, text->c_str()));
            }
            return *tile;
        }

    }  // namespace

    Optional<int64_t> ReadJsonIntItem(const Json& item) {
        if (!item.is_number_integer()) {
            return std::nullopt;
        }
        if (item.is_number_unsigned()) {
            const uint64_t value = item.get<uint64_t>();
            if (value > static_cast<uint64_t>(std::numeric_limits<int64_t>::max())) {
                return std::nullopt;
            }
            return static_cast<int64_t>(value);
        }
        return item.get<int64_t>();
    }

    Json TileToJson(Tile tile) {
        return tile.IsValid() ? MakeJsonString(View(ToString(tile))) : Json(nullptr);
    }

    Json SeatOrNull(Seat seat) {
        return IsSeat(seat) ? Json(seat) : Json(nullptr);
    }

    Json TilesToJson(const Vector<Tile>& tiles) {
        Json list = Json::array();
        for (const Tile tile : tiles) {
            list.push_back(TileToJson(tile));
        }
        return list;
    }

    Json SeatScoresToJson(const SeatScores& scores) {
        Json list = Json::array();
        for (const int value : scores) {
            list.push_back(value);
        }
        return list;
    }

    Json BreakdownToJson(const ScoreBreakdown& breakdown) {
        Json lines = Json::array();
        for (const ScoreLine& line : breakdown.lines) {
            lines.push_back(LineToJson(line));
        }
        Json json = Json::object();
        json["won"] = breakdown.won;
        json["lines"] = std::move(lines);
        json["points"] = breakdown.points;
        json["doubles"] = breakdown.doubles;
        json["raw"] = breakdown.raw;
        json["score"] = breakdown.score;
        json["limitHand"] = breakdown.limitHand ? MakeJsonString(EnumUtils<ScoreKind>::ToString(*breakdown.limitHand)) : Json(nullptr);
        return json;
    }

    Json ActionToJson(const HandAction& action) {
        Json json = Json::object();
        switch (action.kind) {
            case ActionKind::Discard:
                json["type"] = MakeJsonString(kTypeDiscard);
                json["tile"] = TileToJson(action.tile);
                json["declareCalling"] = action.declareCalling;
                break;
            case ActionKind::DeclareWin:
                json["type"] = MakeJsonString(kTypeWin);
                break;
            case ActionKind::ConcealedKong:
                json["type"] = MakeJsonString(kTypeConcealedKong);
                json["tile"] = TileToJson(action.tile);
                break;
            case ActionKind::UpgradeKong:
                json["type"] = MakeJsonString(kTypeUpgradeKong);
                json["tile"] = TileToJson(action.tile);
                break;
            case ActionKind::Claim:
                json["type"] = MakeJsonString(kTypeClaim);
                json["claim"] = MakeJsonString(ClaimName(action.claim));
                if (action.claim == ClaimKind::Chow) {
                    json["first"] = TileToJson(action.chowFirst);
                }
                break;
            case ActionKind::Pass:
                json["type"] = MakeJsonString(kTypePass);
                break;
        }
        return json;
    }

    Json NextHandActionToJson() {
        Json json = Json::object();
        json["type"] = MakeJsonString(kTypeNextHand);
        return json;
    }

    std::expected<ControlAction, ControlError> ActionFromJson(const Json& json) {
        const auto type = GetJsonString(json, "type");
        if (!type) {
            return InvalidParams("'type' has to be a string: discard, win, concealed_kong, upgrade_kong, claim, pass or next_hand");
        }
        const StringView name(type->c_str(), type->size());
        ControlAction action;

        if (name == kTypeNextHand) {
            action.nextHand = true;
        } else if (name == kTypeWin) {
            action.hand = HandAction::MakeDeclareWin();
        } else if (name == kTypePass) {
            action.hand = HandAction::MakePass();
        } else if (name == kTypeDiscard) {
            const auto tile = ReadTile(json, "tile");
            if (!tile) {
                return std::unexpected(tile.error());
            }
            bool declare = false;
            if (FindJsonMember(json, "declareCalling") != nullptr) {
                const auto declared = GetJsonBool(json, "declareCalling");
                if (!declared) {
                    return InvalidParams("'declareCalling' has to be true or false");
                }
                declare = *declared;
            }
            action.hand = HandAction::MakeDiscard(*tile, declare);
        } else if (name == kTypeConcealedKong || name == kTypeUpgradeKong) {
            const auto tile = ReadTile(json, "tile");
            if (!tile) {
                return std::unexpected(tile.error());
            }
            action.hand = name == kTypeConcealedKong ? HandAction::MakeConcealedKong(*tile) : HandAction::MakeUpgradeKong(*tile);
        } else if (name == kTypeClaim) {
            const auto claimName = GetJsonString(json, "claim");
            const Optional<ClaimKind> claim = claimName ? ClaimFromName(StringView(claimName->c_str(), claimName->size())) : std::nullopt;
            if (!claim) {
                return InvalidParams("'claim' has to be \"chow\", \"pung\", \"kong\" or \"mahjong\"");
            }
            Tile first;
            if (*claim == ClaimKind::Chow) {
                const auto tile = ReadTile(json, "first");
                if (!tile) {
                    return std::unexpected(tile.error());
                }
                first = *tile;
            }
            action.hand = HandAction::MakeClaim(*claim, first);
        } else {
            return InvalidParams(Format("unknown action type '{}'", name));
        }
        return action;
    }

}  // namespace BECore::Mahjong
