#include <Common/Require.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/MatchLogJson.h>
#include <Mahjong/MatchLogWriter.h>
#include <Mahjong/MatchUpload.h>
#include <Mahjong/Save/MatchSave.h>
#include <gtest/gtest.h>
#include <tests/MatchLogTestSupport.h>
#include <tests/SessionTestSupport.h>

namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr uint32_t kSeed = 41;
        constexpr uint32_t kOtherSeed = 42;
        constexpr const char* kFolderStem = "bagi-mahjong-match-upload";

        struct UploadTable {
            Match match;
            TableSession session{match};
            MatchUploader uploader;
            MatchLog log;
            FakeUploadSink sink;
            int idsDrawn = 0;

            explicit UploadTable(UploadConsent consent = UploadConsent::Granted, bool remembered = true) {
                uploader.SetNext(&log);
                uploader.SetSink(&sink);
                uploader.SetMatchIdSource([this] { return String(Format("match-{}", ++idsDrawn)); });
                uploader.SetConsent(consent, remembered);
                session.SetLogSink(&uploader);
            }

            void Start(uint32_t seed = kSeed) {
                ASSERT_TRUE(session.StartMatch(ShortMatch(), seed, kAllComputers).has_value());
            }

            void PlayHand() {
                session.RunComputers();
                ASSERT_EQ(session.GetPhase(), SessionPhase::HandOver);
                ASSERT_TRUE(session.NextHand().has_value());
            }

            void PlayMatch() {
                ASSERT_TRUE(PlayOutMatch(session));
            }
        };

        constexpr StringView kSavedId = "0123456789abcdef0123456789abcdef";

        /// A match played with a granted uploader under `kSavedId`: the pieces it sent, the events a save would hold and the events of the
        /// live chain (`Hand` and `End` too).
        struct FirstVisit {
            Match match;
            TableSession session{match};
            MatchRecorder recorder;
            MatchUploader uploader;
            MatchLog live;
            FakeUploadSink sink;

            FirstVisit() {
                recorder.SetNext(&uploader);
                uploader.SetNext(&live);
                uploader.SetSink(&sink);
                uploader.SetMatchIdSource([] { return String(kSavedId.data(), kSavedId.size()); });
                uploader.SetConsent(UploadConsent::Granted, true);
                session.SetLogSink(&recorder);
            }

            void PlayOut() {
                ASSERT_TRUE(session.StartMatch(ShortMatch(), kSeed, kAllComputers).has_value());
                ASSERT_TRUE(PlayOutMatch(session));
            }
        };

        size_t CountOf(const Vector<MatchLogEvent>& events, size_t until, MatchLogKind kind) {
            return static_cast<size_t>(std::count_if(events.begin(), events.begin() + until, [kind](const MatchLogEvent& event) { return event.kind == kind; }));
        }

        /// How many events of the live chain the replay of the first `saved` saved events has emitted: they end at the last saved one, and a
        /// `Settlement` is followed by the `Hand` or `End` that opens the next stretch.
        size_t LiveCountAfter(const Vector<MatchLogEvent>& live, size_t saved) {
            size_t seen = 0;
            for (size_t at = 0; at < live.size(); ++at) {
                if (live[at].kind != MatchLogKind::Hand && live[at].kind != MatchLogKind::End && ++seen == saved) {
                    return live[at].kind == MatchLogKind::Action ? at + 1 : at + 2;
                }
            }
            return live.size();
        }

        void ExpectSamePiece(const UploadPiece& actual, const UploadPiece& wanted, size_t at) {
            EXPECT_EQ(actual.matchId, wanted.matchId) << "piece " << at;
            EXPECT_EQ(actual.index, wanted.index) << "piece " << at;
            EXPECT_EQ(actual.lines, wanted.lines) << "piece " << at;
            EXPECT_EQ(actual.end, wanted.end) << "piece " << at;
            EXPECT_EQ(actual.consentRemembered, wanted.consentRemembered) << "piece " << at;
        }

        /// A second visit's uploader: its own sink, an id source that must stay unused, a log that must stay empty.
        struct SecondVisit {
            MatchUploader uploader;
            MatchLog next;
            FakeUploadSink sink;
            int idsDrawn = 0;

            explicit SecondVisit(UploadConsent consent = UploadConsent::Granted) {
                uploader.SetNext(&next);
                uploader.SetSink(&sink);
                uploader.SetMatchIdSource([this] {
                    ++idsDrawn;
                    return String("ffffffffffffffffffffffffffffffff");
                });
                uploader.SetConsent(consent, true);
            }
        };

        UploadPiece Piece(const char* id, uint32_t index, UploadPieceEnd end = UploadPieceEnd::Open, const char* lines = "") {
            UploadPiece piece;
            piece.matchId = id;
            piece.index = index;
            piece.lines = lines;
            piece.end = end;
            return piece;
        }

        /// The match logs go into a temporary folder while it lives; on every exit of the case the old folder is back and the temporary one is gone.
        class TempLogFolder {
        public:
            TempLogFolder() : _path(TestTempPath(kFolderStem)), _before(MatchLogDirectory()) {
                SetMatchLogDirectory(_path);
            }
            ~TempLogFolder() {
                SetMatchLogDirectory(_before);
                RemoveDirectory(_path);
            }
            TempLogFolder(const TempLogFolder&) = delete;
            TempLogFolder& operator=(const TempLogFolder&) = delete;

        private:
            Path _path;
            Path _before;
        };

    }  // namespace

    TEST(MatchUploadTest, UnaskedAndDeclinedKeepNothingAndSendNothing) {
        for (const UploadConsent consent : {UploadConsent::Unasked, UploadConsent::Declined}) {
            UploadTable table(consent);
            ASSERT_NO_FATAL_FAILURE(table.Start());
            ASSERT_NO_FATAL_FAILURE(table.PlayMatch());
            EXPECT_TRUE(table.sink.pieces.empty()) << EnumUtils<UploadConsent>::ToString(consent).data();
            EXPECT_EQ(table.idsDrawn, 0) << "no id is drawn for a match that is not recorded";
            EXPECT_FALSE(table.uploader.IsRecording());
            table.uploader.Abandon();
            EXPECT_TRUE(table.sink.pieces.empty());
        }
    }

    TEST(MatchUploadTest, TheDefaultIsOff) {
        MatchUploader uploader;
        EXPECT_EQ(uploader.Consent(), UploadConsent::Unasked);
    }

    TEST(MatchUploadTest, WithoutASinkOrAnIdSourceNothingIsRecorded) {
        UploadTable noSink;
        noSink.uploader.SetSink(nullptr);
        ASSERT_NO_FATAL_FAILURE(noSink.Start());
        ASSERT_NO_FATAL_FAILURE(noSink.PlayMatch());
        EXPECT_EQ(noSink.idsDrawn, 0);
        EXPECT_FALSE(noSink.uploader.IsRecording());

        UploadTable noSource;
        noSource.uploader.SetMatchIdSource({});
        ASSERT_NO_FATAL_FAILURE(noSource.Start());
        ASSERT_NO_FATAL_FAILURE(noSource.PlayMatch());
        EXPECT_TRUE(noSource.sink.pieces.empty());
        EXPECT_FALSE(noSource.uploader.IsRecording());

        UploadTable emptyId;
        emptyId.uploader.SetMatchIdSource([] { return String(); });
        ASSERT_NO_FATAL_FAILURE(emptyId.Start());
        ASSERT_NO_FATAL_FAILURE(emptyId.PlayMatch());
        EXPECT_TRUE(emptyId.sink.pieces.empty()) << "a match with no id would collide in the store";
    }

    TEST(MatchUploadTest, TheEventsGoToTheNextSinkWhateverTheConsent) {
        UploadTable off(UploadConsent::Declined);
        ASSERT_NO_FATAL_FAILURE(off.Start());
        ASSERT_NO_FATAL_FAILURE(off.PlayMatch());
        UploadTable on(UploadConsent::Granted);
        ASSERT_NO_FATAL_FAILURE(on.Start());
        ASSERT_NO_FATAL_FAILURE(on.PlayMatch());
        EXPECT_FALSE(off.log.Events().empty());
        EXPECT_EQ(off.log.Events().size(), on.log.Events().size());
        EXPECT_TRUE(off.log.Events() == on.log.Events());
    }

    TEST(MatchUploadTest, AGrantedMatchComesInOnePieceAfterEachHandAndTheEnd) {
        UploadTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start());
        ASSERT_NO_FATAL_FAILURE(table.PlayMatch());

        const size_t hands = table.match.History().size();
        ASSERT_EQ(hands, static_cast<size_t>(kShortMatchHands));
        ASSERT_EQ(table.sink.pieces.size(), hands + 1);
        for (size_t at = 0; at < table.sink.pieces.size(); ++at) {
            const UploadPiece& piece = table.sink.pieces[at];
            EXPECT_EQ(piece.matchId, "match-1");
            EXPECT_EQ(piece.index, at);
            EXPECT_EQ(piece.end, at < hands ? UploadPieceEnd::Open : UploadPieceEnd::Ended) << "piece " << at;
            ASSERT_FALSE(piece.lines.empty());
            EXPECT_EQ(piece.lines.back(), '\n');
        }
        EXPECT_FALSE(table.uploader.IsRecording()) << "the match is closed after End";
        EXPECT_EQ(table.idsDrawn, 1);
    }

    TEST(MatchUploadTest, ThePiecesAssembleIntoTheLogThatReplaysAndIsTheFileOfTheWriter) {
        const TempLogFolder folder;
        MatchLogWriter writer;
        UploadTable table;
        table.uploader.SetNext(&writer);
        ASSERT_NO_FATAL_FAILURE(table.Start());
        ASSERT_NO_FATAL_FAILURE(table.PlayMatch());
        const Path file = writer.FilePath();

        const auto assembled = AssemblePieces(table.sink.pieces);
        ASSERT_TRUE(assembled.has_value()) << assembled.error().c_str();
        Vector<MatchLogEvent> events;
        EXPECT_TRUE(ExpectReplays(*assembled, &events));
        EXPECT_EQ(Back(events).kind, MatchLogKind::End);
        EXPECT_EQ(String(assembled->c_str(), assembled->size()), ReadFile(file));
    }

    TEST(MatchUploadTest, AMatchGivenUpByANewStartEndsWithAnAbandonedPieceAndStillReplays) {
        UploadTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start(kSeed));
        ASSERT_NO_FATAL_FAILURE(table.PlayHand());
        ASSERT_NO_FATAL_FAILURE(table.Start(kOtherSeed));  // the first match is given up in its second hand

        ASSERT_EQ(table.sink.pieces.size(), 2u);  // hand 1 (Open) and the rest of the match (Abandoned); the new match has sent nothing yet
        EXPECT_EQ(table.sink.pieces[0].end, UploadPieceEnd::Open);
        EXPECT_EQ(table.sink.pieces[1].end, UploadPieceEnd::Abandoned);
        EXPECT_EQ(table.sink.pieces[1].index, 1u);
        EXPECT_EQ(table.sink.pieces[1].matchId, "match-1");
        EXPECT_TRUE(table.uploader.IsRecording());
        ASSERT_NO_FATAL_FAILURE(table.PlayMatch());
        ASSERT_GT(table.sink.pieces.size(), 2u);
        EXPECT_EQ(table.sink.pieces[2].matchId, "match-2") << "the new match has its own id";
        EXPECT_EQ(table.sink.pieces[2].index, 0u);
        const auto assembled = AssemblePieces({table.sink.pieces[0], table.sink.pieces[1]});
        ASSERT_TRUE(assembled.has_value()) << assembled.error().c_str();
        EXPECT_TRUE(ExpectReplays(*assembled));
    }

    TEST(MatchUploadTest, TheAbandonedMatchAssemblesIntoALogThatReplays) {
        UploadTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start());
        ASSERT_NO_FATAL_FAILURE(table.PlayHand());
        table.session.RunComputers();  // part of the second hand is played, then the game stops
        table.uploader.Abandon();

        Vector<UploadPiece> pieces = table.sink.pieces;
        ASSERT_FALSE(pieces.empty());
        EXPECT_EQ(pieces.back().end, UploadPieceEnd::Abandoned);
        const auto assembled = AssemblePieces(pieces);
        ASSERT_TRUE(assembled.has_value()) << assembled.error().c_str();
        Vector<MatchLogEvent> events;
        EXPECT_TRUE(ExpectReplays(*assembled, &events));
        ASSERT_FALSE(events.empty());
        EXPECT_NE(events.back().kind, MatchLogKind::End);

        const size_t sent = table.sink.pieces.size();
        table.uploader.Abandon();
        EXPECT_EQ(table.sink.pieces.size(), sent) << "a closed match is not abandoned twice";
        EXPECT_FALSE(table.uploader.IsRecording());
    }

    TEST(MatchUploadTest, AnEmptyRemainderIsStillSentAsAnEmptyAbandonedPiece) {
        UploadTable table;
        MatchLogEvent start;
        start.kind = MatchLogKind::Start;
        MatchLogEvent settlement;
        settlement.kind = MatchLogKind::Settlement;
        table.uploader.OnEvent(start);
        table.uploader.OnEvent(settlement);  // cuts a piece, so nothing is buffered
        table.uploader.Abandon();

        ASSERT_EQ(table.sink.pieces.size(), 2u);
        EXPECT_EQ(table.sink.pieces[0].end, UploadPieceEnd::Open);
        EXPECT_EQ(table.sink.pieces[1].end, UploadPieceEnd::Abandoned);
        EXPECT_TRUE(table.sink.pieces[1].lines.empty());
        EXPECT_EQ(table.sink.pieces[1].index, 1u);
    }

    TEST(MatchUploadTest, WithdrawingTheConsentInTheMiddleOfAMatchSendsNothingMore) {
        UploadTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start());
        ASSERT_NO_FATAL_FAILURE(table.PlayHand());
        ASSERT_EQ(table.sink.pieces.size(), 1u);

        table.uploader.SetConsent(UploadConsent::Declined, true);
        EXPECT_FALSE(table.uploader.IsRecording());
        ASSERT_NO_FATAL_FAILURE(table.PlayMatch());
        table.uploader.Abandon();
        table.uploader.SetConsent(UploadConsent::Granted, true);  // granting again does not bring the rest of that match back
        EXPECT_FALSE(table.uploader.IsRecording());
        ASSERT_NO_FATAL_FAILURE(table.Start(kOtherSeed));
        EXPECT_EQ(table.sink.pieces.size(), 1u) << "no more pieces and no Abandoned one";
        EXPECT_TRUE(table.uploader.IsRecording()) << "the next match is recorded again";
    }

    TEST(MatchUploadTest, GrantingTheConsentInTheMiddleOfAMatchRecordsOnlyTheNextOne) {
        UploadTable table(UploadConsent::Unasked);
        ASSERT_NO_FATAL_FAILURE(table.Start());
        ASSERT_NO_FATAL_FAILURE(table.PlayHand());
        table.uploader.SetConsent(UploadConsent::Granted, true);
        EXPECT_FALSE(table.uploader.IsRecording()) << "a log without its Start would not replay";
        ASSERT_NO_FATAL_FAILURE(table.PlayMatch());
        EXPECT_TRUE(table.sink.pieces.empty());

        ASSERT_NO_FATAL_FAILURE(table.Start(kOtherSeed));
        ASSERT_NO_FATAL_FAILURE(table.PlayMatch());
        ASSERT_FALSE(table.sink.pieces.empty());
        EXPECT_EQ(table.sink.pieces.front().index, 0u);
        const auto assembled = AssemblePieces(table.sink.pieces);
        ASSERT_TRUE(assembled.has_value()) << assembled.error().c_str();
        Vector<MatchLogEvent> events;
        EXPECT_TRUE(ExpectReplays(*assembled, &events));
        ASSERT_FALSE(events.empty());
        EXPECT_EQ(events.front().kind, MatchLogKind::Start);
        EXPECT_EQ(events.front().seed, kOtherSeed);
    }

    TEST(MatchUploadTest, TakingTheSinkAwayInTheMiddleOfAMatchDropsIt) {
        UploadTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start());
        ASSERT_NO_FATAL_FAILURE(table.PlayHand());
        table.uploader.SetSink(nullptr);
        ASSERT_NO_FATAL_FAILURE(table.PlayMatch());
        table.uploader.Abandon();
        EXPECT_EQ(table.sink.pieces.size(), 1u);
    }

    TEST(MatchUploadTest, TheRememberedFlagIsOnEveryPiece) {
        for (const bool remembered : {false, true}) {
            UploadTable table(UploadConsent::Granted, remembered);
            ASSERT_NO_FATAL_FAILURE(table.Start());
            ASSERT_NO_FATAL_FAILURE(table.PlayHand());
            ASSERT_NO_FATAL_FAILURE(table.Start(kOtherSeed));
            table.uploader.Abandon();
            ASSERT_GE(table.sink.pieces.size(), 3u);
            for (const UploadPiece& piece : table.sink.pieces) {
                EXPECT_EQ(piece.consentRemembered, remembered);
            }
        }
    }

    TEST(MatchUploadTest, APieceHoldsExactlyTheFiveListedMembers) {
        // a structured binding compiles only when the number of members is exactly five: a new member (a name, an address, a time) fails here
        const UploadPiece piece;
        const auto& [matchId, index, lines, end, consentRemembered] = piece;
        EXPECT_TRUE(matchId.empty());
        EXPECT_EQ(index, 0u);
        EXPECT_TRUE(lines.empty());
        EXPECT_EQ(end, UploadPieceEnd::Open);
        EXPECT_FALSE(consentRemembered);
    }

    TEST(MatchUploadTest, AssemblingTakesThePiecesInIndexOrder) {
        const Vector<UploadPiece> pieces{Piece("m", 2, UploadPieceEnd::Ended, "c\n"), Piece("m", 0, UploadPieceEnd::Open, "a\n"), Piece("m", 1, UploadPieceEnd::Open, "b\n")};
        const auto assembled = AssemblePieces(pieces);
        ASSERT_TRUE(assembled.has_value());
        EXPECT_EQ(*assembled, "a\nb\nc\n");
    }

    TEST(MatchUploadTest, AssemblingAMatchThatStopsOnAnOpenPieceIsAllowed) {
        const auto assembled = AssemblePieces({Piece("m", 0, UploadPieceEnd::Open, "a\n"), Piece("m", 1, UploadPieceEnd::Open, "b\n")});
        ASSERT_TRUE(assembled.has_value());
        EXPECT_EQ(*assembled, "a\nb\n");
    }

    TEST(MatchUploadTest, AssemblingRefusesWhatIsNotOneWholeMatch) {
        EXPECT_FALSE(AssemblePieces({}).has_value()) << "no pieces";
        EXPECT_FALSE(AssemblePieces({Piece("m", 0), Piece("other", 1)}).has_value()) << "two matches";
        EXPECT_FALSE(AssemblePieces({Piece("m", 0), Piece("m", 2)}).has_value()) << "a gap";
        EXPECT_FALSE(AssemblePieces({Piece("m", 1), Piece("m", 2)}).has_value()) << "the first is missing";
        EXPECT_FALSE(AssemblePieces({Piece("m", 0), Piece("m", 1), Piece("m", 1)}).has_value()) << "a repeat";
        EXPECT_FALSE(AssemblePieces({Piece("m", 0, UploadPieceEnd::Ended), Piece("m", 1)}).has_value()) << "a piece after Ended";
        EXPECT_FALSE(AssemblePieces({Piece("m", 0, UploadPieceEnd::Abandoned), Piece("m", 1)}).has_value()) << "a piece after Abandoned";
        const auto gap = AssemblePieces({Piece("m", 0), Piece("m", 2)});
        ASSERT_FALSE(gap.has_value());
        EXPECT_NE(String(gap.error().c_str()).find("1"), String::npos) << "the error names the missing piece";
    }

    TEST(MatchUploadTest, AResumedMatchCutsTheSamePiecesAgainAndGoesOnUnderTheSameId) {
        FirstVisit first;
        ASSERT_NO_FATAL_FAILURE(first.PlayOut());
        const Vector<MatchLogEvent>& saved = first.recorder.Events();
        ASSERT_EQ(first.sink.pieces.size(), static_cast<size_t>(kShortMatchHands) + 1);

        size_t firstSettlement = 0;
        while (saved[firstSettlement].kind != MatchLogKind::Settlement) {
            ++firstSettlement;
        }
        size_t secondSettlement = firstSettlement + 1;
        while (saved[secondSettlement].kind != MatchLogKind::Settlement) {
            ++secondSettlement;
        }
        ASSERT_GT(firstSettlement, 2u);
        ASSERT_GT(secondSettlement, firstSettlement + 2);
        const Vector<size_t> cuts{1, firstSettlement / 2, firstSettlement + 1, (firstSettlement + secondSettlement) / 2};

        for (const size_t cut : cuts) {
            SCOPED_TRACE(cut);
            const Vector<MatchLogEvent> prefix(saved.begin(), saved.begin() + cut);
            SecondVisit second;
            ASSERT_TRUE(second.uploader.ResumeMatch(kSavedId, prefix));
            EXPECT_TRUE(second.uploader.IsRecording());
            EXPECT_EQ(second.uploader.MatchId(), String(kSavedId.data(), kSavedId.size()));

            const size_t cutPieces = CountOf(prefix, prefix.size(), MatchLogKind::Settlement);
            ASSERT_EQ(second.sink.pieces.size(), cutPieces);
            for (size_t at = 0; at < cutPieces; ++at) {
                ExpectSamePiece(second.sink.pieces[at], first.sink.pieces[at], at);
            }
            EXPECT_EQ(second.idsDrawn, 0);
            EXPECT_TRUE(second.next.Events().empty()) << "the file log already has what was played";

            const Vector<MatchLogEvent>& live = first.live.Events();
            for (size_t at = LiveCountAfter(live, cut); at < live.size(); ++at) {
                second.uploader.OnEvent(live[at]);
            }
            ASSERT_EQ(second.sink.pieces.size(), first.sink.pieces.size());
            for (size_t at = 0; at < second.sink.pieces.size(); ++at) {
                ExpectSamePiece(second.sink.pieces[at], first.sink.pieces[at], at);
            }
            const auto assembled = AssemblePieces(second.sink.pieces);
            ASSERT_TRUE(assembled.has_value()) << assembled.error().c_str();
            EXPECT_TRUE(ExpectReplays(*assembled));
            EXPECT_EQ(second.idsDrawn, 0);
            EXPECT_FALSE(second.uploader.IsRecording());
            EXPECT_TRUE(second.uploader.MatchId().empty());
        }
    }

    TEST(MatchUploadTest, AResumeIgnoresTheSwitchOfTheMatchBehindThePanel) {
        FirstVisit first;
        ASSERT_NO_FATAL_FAILURE(first.PlayOut());
        const Vector<MatchLogEvent> prefix(first.recorder.Events().begin(), first.recorder.Events().begin() + 3);
        SecondVisit second;
        second.uploader.SetRecording(false);
        EXPECT_TRUE(second.uploader.ResumeMatch(kSavedId, prefix));
    }

    TEST(MatchUploadTest, AMatchGivenUpAfterAResumeEndsUnderTheResumedId) {
        FirstVisit first;
        ASSERT_NO_FATAL_FAILURE(first.PlayOut());
        const Vector<MatchLogEvent>& saved = first.recorder.Events();
        size_t firstSettlement = 0;
        while (saved[firstSettlement].kind != MatchLogKind::Settlement) {
            ++firstSettlement;
        }
        const Vector<MatchLogEvent> prefix(saved.begin(), saved.begin() + firstSettlement + 1);

        SecondVisit second;
        ASSERT_TRUE(second.uploader.ResumeMatch(kSavedId, prefix));
        MatchLogEvent start;
        start.kind = MatchLogKind::Start;
        second.uploader.OnEvent(start);
        ASSERT_EQ(second.sink.pieces.size(), 2u);
        EXPECT_EQ(second.sink.pieces[1].matchId, String(kSavedId.data(), kSavedId.size()));
        EXPECT_EQ(second.sink.pieces[1].index, 1u);
        EXPECT_EQ(second.sink.pieces[1].end, UploadPieceEnd::Abandoned);
        EXPECT_EQ(second.idsDrawn, 1) << "the new match draws its own id";
        EXPECT_NE(second.uploader.MatchId(), String(kSavedId.data(), kSavedId.size()));
    }

    TEST(MatchUploadTest, AResumeThatCannotGoOnRecordsAndSendsNothing) {
        FirstVisit first;
        ASSERT_NO_FATAL_FAILURE(first.PlayOut());
        const Vector<MatchLogEvent>& saved = first.recorder.Events();
        size_t afterSecondSettlement = 0;
        for (size_t seen = 0; seen < 2; ++afterSecondSettlement) {
            seen += saved[afterSecondSettlement].kind == MatchLogKind::Settlement ? 1 : 0;
        }
        const Vector<MatchLogEvent> good(saved.begin(), saved.begin() + afterSecondSettlement + 3);
        const auto refused = [&](SecondVisit& visit, StringView id, const Vector<MatchLogEvent>& events, const char* why) {
            EXPECT_FALSE(visit.uploader.ResumeMatch(id, events)) << why;
            EXPECT_FALSE(visit.uploader.IsRecording()) << why;
            EXPECT_TRUE(visit.uploader.MatchId().empty()) << why;
            EXPECT_TRUE(visit.sink.pieces.empty()) << why;
            EXPECT_TRUE(visit.next.Events().empty()) << why;
            EXPECT_EQ(visit.idsDrawn, 0) << why;
        };

        {
            SecondVisit visit;
            SCOPED_TRACE("control: the same arguments are accepted");
            EXPECT_TRUE(visit.uploader.ResumeMatch(kSavedId, good));
            EXPECT_EQ(visit.sink.pieces.size(), 2u);
        }
        for (const char* id : {"", "0123456789abcdef0123456789abcde", "0123456789abcdef0123456789abcdef0", "0123456789ABCDEF0123456789ABCDEF", "0123456789abcdef0123456789abcdeg"}) {
            SecondVisit visit;
            refused(visit, id, good, "an invalid id");
        }
        for (const UploadConsent consent : {UploadConsent::Unasked, UploadConsent::Declined}) {
            SecondVisit visit(consent);
            refused(visit, kSavedId, good, "no consent");
        }
        {
            SecondVisit visit;
            visit.uploader.SetSink(nullptr);
            refused(visit, kSavedId, good, "no sink");
        }
        {
            SecondVisit visit;
            visit.uploader.SetMatchIdSource({});
            refused(visit, kSavedId, good, "no id source");
        }
        {
            SecondVisit visit;
            MatchLogEvent start;
            start.kind = MatchLogKind::Start;
            visit.uploader.OnEvent(start);
            ASSERT_TRUE(visit.uploader.IsRecording());
            visit.sink.pieces.clear();
            visit.next.Clear();
            EXPECT_FALSE(visit.uploader.ResumeMatch(kSavedId, good)) << "a match is being recorded";
            EXPECT_TRUE(visit.sink.pieces.empty());
            EXPECT_EQ(visit.uploader.MatchId(), "ffffffffffffffffffffffffffffffff") << "the match that was recorded stays";
        }
        {
            SecondVisit visit;
            refused(visit, kSavedId, {}, "no events");
        }
        {
            SecondVisit visit;
            const Vector<MatchLogEvent> noStart(good.begin() + 1, good.end());
            refused(visit, kSavedId, noStart, "events without a Start");
        }
        {
            SecondVisit visit;
            Vector<MatchLogEvent> twoStarts = good;
            twoStarts.push_back(good.front());
            refused(visit, kSavedId, twoStarts, "a second Start");
        }
        {
            SecondVisit visit;
            Vector<MatchLogEvent> broken = good;
            ASSERT_EQ(broken[1].kind, MatchLogKind::Action);
            broken[1].seat = static_cast<Seat>((static_cast<int>(broken[1].seat) + 1) % static_cast<int>(kSeatCount));  // nobody but the dealer opens a hand
            refused(visit, kSavedId, broken, "a log that does not replay");
        }
        {
            SecondVisit visit;
            refused(visit, kSavedId, saved, "a match that is over");
        }
    }

    TEST(MatchUploadTest, AMatchIdIsThirtyTwoLowerCaseHexDigits) {
        EXPECT_TRUE(IsValidMatchId("0123456789abcdef0123456789abcdef"));
        EXPECT_TRUE(IsValidMatchId("00000000000000000000000000000000"));
        EXPECT_FALSE(IsValidMatchId(""));
        EXPECT_FALSE(IsValidMatchId("match-1"));
        EXPECT_FALSE(IsValidMatchId("0123456789abcdef0123456789abcde"));
        EXPECT_FALSE(IsValidMatchId("0123456789abcdef0123456789abcdef0"));
        EXPECT_FALSE(IsValidMatchId("0123456789ABCDEF0123456789ABCDEF"));
        EXPECT_FALSE(IsValidMatchId("0123456789abcdef0123456789abcdex"));
        EXPECT_FALSE(IsValidMatchId("0123456789abcdef-123456789abcdef"));
    }

}  // namespace BECore::Mahjong::Tests
