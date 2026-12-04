#include "MatchUpload.h"

#include <Mahjong/MatchLogJson.h>

namespace BECore::Mahjong {

    namespace {

        /// The echo of a replay: every event it emits goes to `target`, which is viewed, not owned, and has to outlive the sink.
        class CallbackSink final : public IMatchLogSink {
        public:
            explicit CallbackSink(FunctionRef<void(const MatchLogEvent&)> target) : _target(target) {}

            void OnEvent(const MatchLogEvent& event) override {
                _target(event);
            }

        private:
            FunctionRef<void(const MatchLogEvent&)> _target;
        };

    }  // namespace

    bool IsValidMatchId(StringView id) {
        return id.size() == kMatchIdLength && std::all_of(id.begin(), id.end(), [](char digit) { return (digit >= '0' && digit <= '9') || (digit >= 'a' && digit <= 'f'); });
    }

    void MatchUploader::OnEvent(const MatchLogEvent& event) {
        if (_next != nullptr) {
            _next->OnEvent(event);
        }
        Record(event);
    }

    void MatchUploader::Record(const MatchLogEvent& event) {
        if (event.kind == MatchLogKind::Start) {
            if (_recording) {
                Cut(UploadPieceEnd::Abandoned);
            }
            if (_resumeId != nullptr) {
                _matchId = *_resumeId;
                _recording = true;
                _index = 0;
                _buffer.clear();
            } else if (CanRecord()) {
                _matchId = _idSource();
                _recording = !_matchId.empty();
                _index = 0;
                _buffer.clear();
            }
        }
        if (!_recording) {
            return;
        }
        AppendEventLine(_buffer, event);
        if (event.kind == MatchLogKind::Settlement) {
            Cut(UploadPieceEnd::Open);
        } else if (event.kind == MatchLogKind::End) {
            Cut(UploadPieceEnd::Ended);
        }
    }

    void MatchUploader::SetSink(IMatchUploadSink* sink) {
        _sink = sink;
        if (_sink == nullptr) {
            Drop();
        }
    }

    void MatchUploader::SetConsent(UploadConsent consent, bool remembered) {
        _consent = consent;
        _remembered = remembered;
        if (_consent != UploadConsent::Granted) {
            Drop();
        }
    }

    void MatchUploader::SetMatchIdSource(MatchIdSource source) {
        _idSource = std::move(source);
        if (!_idSource) {
            Drop();
        }
    }

    bool MatchUploader::ResumeMatch(StringView matchId, const Vector<MatchLogEvent>& events) {
        if (!IsValidMatchId(matchId) || _consent != UploadConsent::Granted || _sink == nullptr || !_idSource || _recording || events.empty() || events.front().kind != MatchLogKind::Start) {
            return false;
        }
        const size_t starts = static_cast<size_t>(std::count_if(events.begin(), events.end(), [](const MatchLogEvent& event) { return event.kind == MatchLogKind::Start; }));
        if (starts != 1) {
            return false;
        }
        const String id(matchId.data(), matchId.size());
        Vector<UploadPiece> held;
        _resumeId = &id;
        _held = &held;
        Match scratch;
        const auto record = [this](const MatchLogEvent& event) { Record(event); };
        CallbackSink echo(record);
        const bool replayed = ReplayMatchLog(events, scratch, &echo).has_value();
        _resumeId = nullptr;
        _held = nullptr;
        if (!replayed || !_recording) {
            Drop();
            return false;
        }
        for (const UploadPiece& piece : held) {
            _sink->Send(piece);
        }
        return true;
    }

    void MatchUploader::Abandon() {
        if (_recording) {
            Cut(UploadPieceEnd::Abandoned);
        }
    }

    bool MatchUploader::CanRecord() const {
        return _wanted && _consent == UploadConsent::Granted && _sink != nullptr && static_cast<bool>(_idSource);
    }

    void MatchUploader::Drop() {
        _recording = false;
        _matchId.clear();
        _buffer.clear();
    }

    void MatchUploader::Cut(UploadPieceEnd end) {
        UploadPiece piece;
        piece.matchId = _matchId;
        piece.index = _index++;
        piece.lines = std::move(_buffer);
        piece.end = end;
        piece.consentRemembered = _remembered;
        _buffer.clear();
        if (end != UploadPieceEnd::Open) {
            _recording = false;
            _matchId.clear();
        }
        if (_held != nullptr) {
            _held->push_back(std::move(piece));
        } else {
            _sink->Send(piece);
        }
    }

    std::expected<String, String> AssemblePieces(const Vector<UploadPiece>& pieces) {
        if (pieces.empty()) {
            return std::unexpected(String("no pieces"));
        }
        Vector<const UploadPiece*> ordered;
        for (const UploadPiece& piece : pieces) {
            if (piece.matchId != pieces.front().matchId) {
                return std::unexpected(String("the pieces are of different matches"));
            }
            ordered.push_back(&piece);
        }
        std::sort(ordered.begin(), ordered.end(), [](const UploadPiece* left, const UploadPiece* right) { return left->index < right->index; });
        String log;
        for (size_t position = 0; position < ordered.size(); ++position) {
            const UploadPiece& piece = *ordered[position];
            if (position > 0 && piece.index == ordered[position - 1]->index) {
                return std::unexpected(Format("piece {} is there twice", piece.index));
            }
            if (piece.index != position) {
                return std::unexpected(Format("piece {} is missing", position));
            }
            if (position > 0 && ordered[position - 1]->end != UploadPieceEnd::Open) {
                return std::unexpected(Format("piece {} comes after the piece that ended the match", piece.index));
            }
            log.append(piece.lines);
        }
        return log;
    }

}  // namespace BECore::Mahjong
