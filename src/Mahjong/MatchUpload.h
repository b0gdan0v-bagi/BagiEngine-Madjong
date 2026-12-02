#pragma once

#include <Mahjong/Game/MatchLog.h>

namespace BECore::Mahjong {

    /// What the player said about sending the matches. `Unasked` is off, like `Declined`: nothing is kept and nothing leaves.
    CORE_ENUM(UploadConsent, uint8_t, Unasked, Granted, Declined)

    /// How a piece ends its match: `Open` more may follow, `Ended` it was played to its `End`, `Abandoned` it was given up.
    CORE_ENUM(UploadPieceEnd, uint8_t, Open, Ended, Abandoned)

    /**
     * @brief One piece of a match on its way to the store, as plain data. **Nothing else is in it** (no name, no address, no user agent,
     * no time); a test pins the member list.
     */
    struct UploadPiece {
        /// The random id of the match, the same in every piece of it (never the seed)
        String matchId;
        uint32_t index = 0;
        /// Exactly the bytes `MatchLogWriter` writes for these events, each line ending in `\n`
        String lines;
        UploadPieceEnd end = UploadPieceEnd::Open;
        /// False when the player's choice is not kept anywhere, so it is asked again at the next visit
        bool consentRemembered = false;
    };

    /// Where the pieces go; tests use a fake that keeps them.
    class IMatchUploadSink {
    public:
        virtual ~IMatchUploadSink() = default;
        virtual void Send(const UploadPiece& piece) = 0;
    };

    /// The length of a match id in digits: 128 bits, as the store's route reads it.
    inline constexpr size_t kMatchIdLength = 32;

    /// Whether @p id is what `MatchIdSource` draws and the store accepts: `kMatchIdLength` lower-case hex digits. A saved id is not trusted
    /// before it passes this.
    [[nodiscard]] bool IsValidMatchId(StringView id);

    /// Draws the id of a match. It must carry nothing of the seed, the time or the machine.
    using MatchIdSource = MoveOnlyFunction<String()>;

    /**
     * @brief Keeps the match in progress in memory, cut in pieces, and hands them to a sink (`src/Mahjong/CLAUDE.md`, "Upload buffer").
     * A match log sink: every event also goes to `next`, whatever the consent.
     *
     * **Off means nothing leaves.** A match is recorded only if the consent is `Granted`, `SetRecording` allows it and a sink and a match
     * id source are set **at its `Start`**; otherwise nothing is buffered or sent and no id is drawn. A consent granted mid-match does not
     * record it (a log without its `Start` would not replay); one withdrawn, or a sink taken away, drops the buffer with no `Abandoned`
     * piece. A piece is cut after each `Settlement` (a closed tab loses at most the last hand) and at `End`; a new `Start` or `Abandon()`
     * sends the rest as `Abandoned`, an empty one too, so that the store learns the match was given up.
     *
     * **A match goes on after a reload** through `ResumeMatch`: the saved events are replayed on a scratch match and cut again exactly as
     * the live match cut them, under the id the first visit drew, so the pieces already sent come out as the same bytes (the store
     * answers 200 to a piece it has) and the ones lost to the reload reach it now. Nothing is kept of what the sink acknowledged, so a
     * resume sends the match so far once more.
     *
     * Not thread safe (the thread that drives the table).
     */
    class MatchUploader final : public IMatchLogSink {
    public:
        void OnEvent(const MatchLogEvent& event) override;

        /// Where every event goes first; not owned, may be null.
        void SetNext(IMatchLogSink* next) noexcept {
            _next = next;
        }
        /// Where the pieces go; not owned, null for none (a recorded match is dropped).
        void SetSink(IMatchUploadSink* sink);
        /// The player's choice and whether it is kept for the next visit (copied into every piece sent from now on).
        void SetConsent(UploadConsent consent, bool remembered);
        /// The id of the next recorded match, asked once at a `Start` that is recorded.
        void SetMatchIdSource(MatchIdSource source);

        /// Whether the matches that begin from now on may be recorded (read at their `Start`, like `MatchRecorder`). The game turns it off
        /// for the match it deals behind the panel, which nobody plays.
        void SetRecording(bool wanted) noexcept {
            _wanted = wanted;
        }

        /// Takes a match on under @p matchId after a reload: replays @p events (the saved `Start`, `Action` and `Settlement` events, as
        /// `MatchRecorder` keeps them) and hands the sink one `Open` piece per settled hand, in order, from index 0; the lines of the hand in
        /// progress stay in the buffer and the live events go on from there with the same id. The id source is not asked, and nothing
        /// goes to `next` (the file log already has what was played). False, with nothing recorded and nothing sent, when @p matchId
        /// is not `IsValidMatchId`, the consent is not `Granted`, there is no sink or id source (a switch off by `SetRecording` is
        /// ignored: the game turns it off for its own replay), a match is being recorded, @p events do not begin with a `Start` or hold
        /// another, they do not replay, or the match they hold is over.
        bool ResumeMatch(StringView matchId, const Vector<MatchLogEvent>& events);

        /// The game stops: sends the `Abandoned` piece when a match is recorded, else does nothing.
        void Abandon();

        [[nodiscard]] UploadConsent Consent() const noexcept {
            return _consent;
        }
        /// Whether the match in progress is recorded (decided at its `Start`).
        [[nodiscard]] bool IsRecording() const noexcept {
            return _recording;
        }
        /// Whether a sink is set: the game's take-over of a saved match waits for one.
        [[nodiscard]] bool HasSink() const noexcept {
            return _sink != nullptr;
        }
        /// The id of the match being recorded; empty when none.
        [[nodiscard]] const String& MatchId() const noexcept {
            return _matchId;
        }

    private:
        [[nodiscard]] bool CanRecord() const;
        /// The part of `OnEvent` that is the recording: also what `ResumeMatch`'s replay feeds.
        void Record(const MatchLogEvent& event);
        void Drop();
        void Cut(UploadPieceEnd end);

        IMatchLogSink* _next = nullptr;
        IMatchUploadSink* _sink = nullptr;
        UploadConsent _consent = UploadConsent::Unasked;
        bool _remembered = false;
        bool _wanted = true;
        MatchIdSource _idSource;
        bool _recording = false;
        String _matchId;
        uint32_t _index = 0;
        String _buffer;
        /// While `ResumeMatch` replays: the id the `Start` takes, and where the pieces wait until the whole replay has succeeded
        const String* _resumeId = nullptr;
        Vector<UploadPiece>* _held = nullptr;
    };

    /**
     * @brief The log of a match from its pieces (store side and tests): the `lines` in `index` order. The error says why not: no pieces,
     * different matches, an index repeated or missing, or a piece after one that ended the match. A match that stops on an `Open`
     * piece (the tab was closed) is assembled as it is.
     */
    [[nodiscard]] std::expected<String, String> AssemblePieces(const Vector<UploadPiece>& pieces);

}  // namespace BECore::Mahjong
