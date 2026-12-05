#pragma once

#include <Common/JsonEdit.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/MatchLog.h>
#include <Mahjong/MatchLogJson.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/SessionTestSupport.h>

namespace BECore::Mahjong::Tests {

    inline constexpr SeatSetup kLogPersonFirst{SeatKind::Person, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer};
    /// More steps than any match takes (a hand has a few hundred actions at most); a guard against a loop that does not end.
    inline constexpr int kLogStepLimit = 100000;

    struct LogSpec {
        uint32_t seed = 41;
        SeatSetup seats = kAllComputers;
        /// The level of every seat as the log says it.
        SeatLevels levels = UniformLevels(kDefaultLevel);
        /// What each seat plays by, a seat that is a person through a `ComputerPlayer` seeded like the seat of a computer table
        /// (`SeatSeed`). **Normal at every seat unless a test says otherwise** (`kNormalProfile` is no level of the scale, and what the
        /// tests of the arena and the analyzer pin was played by it); `reset()` plays each seat at its `levels`.
        Optional<SeatProfiles> profiles = SeatProfiles{&kNormalProfile, &kNormalProfile, &kNormalProfile, &kNormalProfile};
        MatchLogOrigin origin;
        int hands = kShortMatchHands;
        /// Stop once this many hands are settled (0 = play to the end): a match given up. A match of that many hands is over, not given up.
        int stopAfterHands = 0;
        /// The shipped preset the match is played under; empty: the classic.
        StringView preset;
    };

    inline Vector<MatchLogEvent> PlayLog(const LogSpec& spec) {
        MahjongSettings settings;
        settings.handsPerMatch = spec.hands;
        if (!spec.preset.empty()) {
            const RulePreset* preset = FindRulePreset(spec.preset);
            EXPECT_NE(preset, nullptr);
            if (preset != nullptr) {
                ApplyPreset(settings, *preset);
            }
        }
        Match match;
        TableSession session(match);
        session.SetLogOrigin(spec.origin);
        MatchLog log;
        session.SetLogSink(&log);
        EXPECT_TRUE((spec.profiles ? session.StartMatch(settings, spec.seed, spec.seats, spec.levels, *spec.profiles) : session.StartMatch(settings, spec.seed, spec.seats, spec.levels)).has_value());
        Vector<ComputerPlayer> people;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (spec.profiles) {
                people.emplace_back(SeatSeed(spec.seed, seat), *(*spec.profiles)[static_cast<size_t>(seat)]);
            } else {
                people.emplace_back(SeatSeed(spec.seed, seat), spec.levels[static_cast<size_t>(seat)]);
            }
        }
        int settled = 0;
        for (int steps = 0; session.GetPhase() != SessionPhase::MatchOver && steps < kLogStepLimit; ++steps) {
            if (session.GetPhase() == SessionPhase::HandOver) {
                EXPECT_TRUE(session.NextHand().has_value());
                ++settled;
                if (spec.stopAfterHands > 0 && settled >= spec.stopAfterHands) {
                    break;
                }
                continue;
            }
            session.RunComputers();
            if (session.GetPhase() == SessionPhase::Playing && session.ActorIsPerson()) {
                const Seat seat = session.Actor();
                EXPECT_TRUE(session.PerformPerson(people[static_cast<size_t>(seat)].Choose(MakeTableView(match.Hand(), seat))).has_value());
            }
        }
        return log.Events();
    }

    inline String LogText(const Vector<MatchLogEvent>& events) {
        String text;
        for (const MatchLogEvent& event : events) {
            AppendEventLine(text, event);
        }
        return text;
    }

    /// A log of a format before the origin: version 4, no `platform`, `build` or `gameVersion`.
    inline String LogTextVersionFour(const Vector<MatchLogEvent>& events) {
        constexpr int kOlderVersion = 4;
        if (events.empty()) {
            ADD_FAILURE() << "a log with no event has no older version";
            return {};
        }
        String start = EventText(events.front());
        start = BECore::Tests::JsonWith(StringView(start.c_str(), start.size()), "/version", Format("{}", kOlderVersion));
        for (const char* member : {"/platform", "/build", "/gameVersion"}) {
            start = BECore::Tests::JsonWithout(StringView(start.c_str(), start.size()), member);
        }
        String text = start;
        text.push_back('\n');
        const Vector<MatchLogEvent> rest(events.begin() + 1, events.end());
        text.append(LogText(rest));
        return text;
    }

    inline int CountEvents(const Vector<MatchLogEvent>& events, MatchLogKind kind) {
        int count = 0;
        for (const MatchLogEvent& event : events) {
            count += event.kind == kind ? 1 : 0;
        }
        return count;
    }

}  // namespace BECore::Mahjong::Tests
