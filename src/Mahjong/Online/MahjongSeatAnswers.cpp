#include "MahjongSeatAnswers.h"

#include <Mahjong/MahjongStateJson.h>
#include <Mahjong/MahjongWireJson.h>

namespace BECore::Mahjong {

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
