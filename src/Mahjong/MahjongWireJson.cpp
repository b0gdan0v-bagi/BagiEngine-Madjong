#include "MahjongWireJson.h"

#include <BECore/Control/ControlParams.h>
#include <Mahjong/Rules/RulePresets.h>

namespace BECore::Mahjong {

    namespace {

        constexpr StringView kTypeDiscard = "discard";
        constexpr StringView kTypeWin = "win";
        constexpr StringView kTypeConcealedKong = "concealed_kong";
        constexpr StringView kTypeUpgradeKong = "upgrade_kong";
        constexpr StringView kTypeAbortDraw = "abort_draw";
        constexpr StringView kTypeClaim = "claim";
        constexpr StringView kTypePass = "pass";
        constexpr StringView kTypeNextHand = "next_hand";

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

        void WriteLine(JsonWriter& writer, const ScoreLine& line) {
            writer.BeginObject();
            writer.Member("doubles", line.doubles);
            writer.Member("kind", EnumUtils<ScoreKind>::ToString(line.kind));
            writer.Member("points", line.points);
            writer.Key("tile");
            WriteTile(writer, line.tile);
            writer.EndObject();
        }

        // ----- reading what a client sent -----

        std::expected<Tile, ControlError> ReadTile(JsonView object, StringView key) {
            const auto text = GetParamString(object, key);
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

    void WriteTile(JsonWriter& writer, Tile tile) {
        if (tile.IsValid()) {
            writer.Value(ToString(tile));
        } else {
            writer.Null();
        }
    }

    void WriteSeatOrNull(JsonWriter& writer, Seat seat) {
        if (IsSeat(seat)) {
            writer.Value(seat);
        } else {
            writer.Null();
        }
    }

    void WriteTiles(JsonWriter& writer, const Vector<Tile>& tiles) {
        writer.BeginArray();
        for (const Tile tile : tiles) {
            WriteTile(writer, tile);
        }
        writer.EndArray();
    }

    void WriteSeatScores(JsonWriter& writer, const SeatScores& scores) {
        writer.BeginArray();
        for (const int value : scores) {
            writer.Value(value);
        }
        writer.EndArray();
    }

    String RulesHashText(uint64_t hash) {
        return String(FormatRulesHash(hash).View());
    }

    void WriteRules(JsonWriter& writer, const MahjongSettings& settings) {
        writer.BeginObject();
        writer.Member("hash", RulesHashText(RulesHash(settings.rules)));
        writer.Member("name", RulesNameOf(settings));
        writer.EndObject();
    }

    void WriteBreakdown(JsonWriter& writer, const ScoreBreakdown& breakdown) {
        writer.BeginObject();
        writer.Member("doubles", breakdown.doubles);
        writer.Key("limitHand");
        if (breakdown.limitHand) {
            writer.Value(EnumUtils<ScoreKind>::ToString(*breakdown.limitHand));
        } else {
            writer.Null();
        }
        writer.Key("lines");
        writer.BeginArray();
        for (const ScoreLine& line : breakdown.lines) {
            WriteLine(writer, line);
        }
        writer.EndArray();
        writer.Member("points", breakdown.points);
        writer.Member("raw", breakdown.raw);
        writer.Member("score", breakdown.score);
        writer.Member("won", breakdown.won);
        writer.EndObject();
    }

    void WriteAction(JsonWriter& writer, const HandAction& action) {
        writer.BeginObject();
        switch (action.kind) {
            case ActionKind::Discard:
                writer.Member("declareCalling", action.declareCalling);
                writer.Key("tile");
                WriteTile(writer, action.tile);
                writer.Member("type", kTypeDiscard);
                break;
            case ActionKind::DeclareWin:
                writer.Member("type", kTypeWin);
                break;
            case ActionKind::ConcealedKong:
                writer.Key("tile");
                WriteTile(writer, action.tile);
                writer.Member("type", kTypeConcealedKong);
                break;
            case ActionKind::UpgradeKong:
                writer.Key("tile");
                WriteTile(writer, action.tile);
                writer.Member("type", kTypeUpgradeKong);
                break;
            case ActionKind::Claim:
                writer.Member("claim", ClaimName(action.claim));
                if (action.claim == ClaimKind::Chow) {
                    writer.Key("first");
                    WriteTile(writer, action.chowFirst);
                }
                if (action.takesRed) {
                    writer.Member("red", true);
                }
                writer.Member("type", kTypeClaim);
                break;
            case ActionKind::Pass:
                writer.Member("type", kTypePass);
                break;
            case ActionKind::AbortDraw:
                writer.Member("type", kTypeAbortDraw);
                break;
        }
        writer.EndObject();
    }

    void WritePublicAction(JsonWriter& writer, const HandAction& action) {
        if (action.kind == ActionKind::ConcealedKong) {
            writer.BeginObject();
            writer.Member("type", kTypeConcealedKong);
            writer.EndObject();
            return;
        }
        WriteAction(writer, action);
    }

    void WriteNextHandAction(JsonWriter& writer) {
        writer.BeginObject();
        writer.Member("type", kTypeNextHand);
        writer.EndObject();
    }

    std::expected<ControlAction, ControlError> ActionFromJson(JsonView json) {
        const auto type = GetParamString(json, "type");
        if (!type) {
            return InvalidParams("'type' has to be a string: discard, win, concealed_kong, upgrade_kong, claim, pass, abort_draw or next_hand");
        }
        const StringView name(type->c_str(), type->size());
        ControlAction action;

        if (name == kTypeNextHand) {
            action.nextHand = true;
        } else if (name == kTypeWin) {
            action.hand = HandAction::MakeDeclareWin();
        } else if (name == kTypePass) {
            action.hand = HandAction::MakePass();
        } else if (name == kTypeAbortDraw) {
            action.hand = HandAction::MakeAbortDraw();
        } else if (name == kTypeDiscard) {
            const auto tile = ReadTile(json, "tile");
            if (!tile) {
                return std::unexpected(tile.error());
            }
            bool declare = false;
            if (FindParam(json, "declareCalling").has_value()) {
                const auto declared = GetParamBool(json, "declareCalling");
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
            const auto claimName = GetParamString(json, "claim");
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
            bool takesRed = false;
            if (FindParam(json, "red").has_value()) {
                const auto red = GetParamBool(json, "red");
                if (!red) {
                    return InvalidParams("'red' has to be true or false");
                }
                takesRed = *red;
            }
            action.hand = HandAction::MakeClaim(*claim, first, takesRed);
        } else {
            return InvalidParams(Format("unknown action type '{}'", name));
        }
        return action;
    }

}  // namespace BECore::Mahjong
