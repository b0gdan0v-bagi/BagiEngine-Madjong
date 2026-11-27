#include "MahjongSeatAnswers.h"

#include <Mahjong/MahjongStateJson.h>
#include <Mahjong/MahjongWireJson.h>

namespace BECore::Mahjong {

    namespace {

        // The writer of a concealed kong names no tile; the other actions are the ones `list_actions` writes. The name of the type is the
        // one `WriteAction` writes (`MahjongSeatedGameTest` holds both).
        void WritePublicAction(JsonWriter& writer, const HandAction& action) {
            if (action.kind == ActionKind::ConcealedKong) {
                writer.BeginObject();
                writer.Member("type", "concealed_kong");
                writer.EndObject();
                return;
            }
            WriteAction(writer, action);
        }

    }  // namespace

    MahjongSeatView::MahjongSeatView(String document) : _document(std::move(document)) {}

    void MahjongSeatView::WriteJson(JsonWriter& writer) const {
        writer.Raw(StringView(_document.c_str(), _document.size()));
    }

    void MahjongSeatAction::WriteJson(JsonWriter& writer) const {
        if (nextHand) {
            WriteNextHandAction(writer);
        } else {
            WriteAction(writer, hand);
        }
    }

    void MahjongSeatOutcome::WriteJson(JsonWriter& writer) const {
        writer.BeginObject();
        if (nextHand) {
            writer.Key("applied");
            WriteNextHandAction(writer);
        } else if (applied) {
            writer.Key("applied");
            WritePublicAction(writer, *applied);
        }
        writer.Member("phase", PhaseName(phase));
        if (settlement) {
            writer.Key("settlement");
            WriteSettlement(writer, *settlement);
        }
        writer.Member("version", version);
        writer.EndObject();
    }

}  // namespace BECore::Mahjong
