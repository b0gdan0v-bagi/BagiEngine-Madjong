#include <Mahjong/MahjongGame.h>
#include <Mahjong/MatchUpload.h>
#include <Mahjong/Online/OnlineStats.h>
#include <chrono>
#include <ctime>

// The members of `MahjongGame` for the player's statistics (`Save/PlayerStats.h`): what of the local match and of a room's table
// counts, the slot and the screen
namespace BECore::Mahjong {

    namespace {

        /// The local date as `YYYY-MM-DD`.
        String Today() {
            const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
            std::tm local{};
#ifdef _WIN32
            localtime_s(&local, &now);
#else
            localtime_r(&now, &local);
#endif
            // strftime, not fmt/chrono: the vendored fmt does not compile its tm formatter with the Emscripten clang (consteval FMT_STRING)
            char text[16]{};
            std::strftime(text, sizeof(text), "%Y-%m-%d", &local);
            return text;
        }

    }  // namespace

    void MahjongGame::StatsSink::OnEvent(const MatchLogEvent& event) {
        _game._upload.OnEvent(event);
        _game.FollowStats(event);
    }

    void MahjongGame::FollowStats(const MatchLogEvent& event) {
        if (event.kind == MatchLogKind::Start) {
            _statsId.clear();  // whoever began it: it counts only once it is given an id
            return;
        }
        if (_statsId.empty()) {
            return;
        }
        if (event.kind == MatchLogKind::Action && _match.Hand().GetPhase() == Phase::Finished) {
            CountStatsHand();
        } else if (event.kind == MatchLogKind::End) {
            CountStatsMatch();
        }
    }

    Seat MahjongGame::StatsPerson() const {
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (_session.KindOf(seat) == SeatKind::Person) {
                return seat;
            }
        }
        return kNoSeat;
    }

    void MahjongGame::CountStatsHand() {
        const Seat person = StatsPerson();
        if (!IsSeat(person)) {
            return;
        }
        // The hand over is not settled yet, so it is the one after the history
        const int number = static_cast<int>(_match.History().size()) + 1;
        if (CountHand(_stats, _statsId, number, RulesNameOf(_match.GetSettings()), StatsHandOf(_match.Hand(), person), StatsDate())) {
            ++_statsVersion;
        }
    }

    void MahjongGame::CountStatsMatch() {
        StatsMatch finished;
        finished.date = StatsDate();
        finished.rules = String(RulesNameOf(_match.GetSettings()));
        finished.hands = static_cast<int>(_match.History().size());
        finished.levels = _session.Levels();
        finished.person = StatsPerson();
        finished.scores = _match.Scores();
        if (CountMatch(_stats, _statsId, finished)) {
            ++_statsVersion;
        }
    }

    void MahjongGame::CountOnlineStats() {
        const OnlineTable& table = _online->Table();
        const uint64_t key = OnlineHandKey(table);
        if (key == 0 || !IsSeat(table.seat)) {
            return;
        }
        // The cursors are asked before anything is built: a finished hand comes in many views. The hand goes before the match, so a
        // client that reads only the end counts both
        if (key != _stats.online.lastHand && CountOnlineHand(_stats, key, OnlineRulesNameOf(table), OnlineStatsHandOf(table), StatsDate())) {
            ++_statsVersion;
        }
        if (table.phase == SessionPhase::MatchOver && key != _stats.online.lastMatch) {
            StatsMatch finished = OnlineStatsMatchOf(table);
            finished.date = StatsDate();
            if (CountOnlineMatch(_stats, key, finished)) {
                ++_statsVersion;
            }
        }
    }

    String MahjongGame::StatsDate() {
        return _statsDate ? _statsDate() : Today();
    }

    bool MahjongGame::OpenStats() {
        if ((_setupOpen && !_homeOpen) || _onlineOpen || _practice.IsOpen() || _tutorial.IsOpen()) {
            return false;
        }
        CloseOptions();
        CloseRules();
        CloseReview();
        _statsScreen.Restart(IsOnlineTable() ? StatsSource::Online : StatsSource::Device);
        _statsOpen = true;
        return true;
    }

    OnlineRatingQuery& MahjongGame::GetRatingQuery() {
        if (!_ratingQuery) {
            _ratingQuery = MakeUnique<OnlineRatingQuery>(eastl::move(_ratingSettings), eastl::move(_ratingTickets));
        }
        return *_ratingQuery;
    }

    bool MahjongGame::SetRatingQuerySource(RoomClientSettings settings, UniquePtr<IOnlineTickets> tickets) {
        if (_ratingQuery) {
            return false;
        }
        _ratingSettings = eastl::move(settings);
        _ratingTickets = eastl::move(tickets);
        return true;
    }

    void MahjongGame::ResetStats() {
        Mahjong::ResetStats(_stats);
        ++_statsVersion;
    }

    void MahjongGame::ResumeStats(const String& statsId) {
        // The file is the browser's storage: an id that is not one is none
        if (!IsValidMatchId(statsId) || _session.PersonCount() != 1) {
            return;
        }
        _statsId = statsId;
        if (_session.GetPhase() == SessionPhase::HandOver) {
            CountStatsHand();  // nothing when the slot of the statistics holds it already
        }
    }

    void MahjongGame::ApplySavedStats() {
        std::expected<MahjongStatsSave, SaveProblem> loaded = _store.LoadStats();
        if (!loaded && loaded.error().kind == SaveProblemKind::Broken) {
            LOG_WARNING("MahjongGame: the saved statistics are not used: {}", loaded.error().detail);
        }
        _stats = loaded ? std::move(*loaded) : MahjongStatsSave{};
        _savedStatsVersion = ++_statsVersion;
    }

    void MahjongGame::WriteStatsSave() {
        if (_statsVersion == _savedStatsVersion) {
            return;
        }
        _savedStatsVersion = _statsVersion;  // a failed write is one warning and is not retried until something changes
        _store.SaveStats(_stats);
    }

}  // namespace BECore::Mahjong
