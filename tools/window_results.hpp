// Redacted, bounded counts for one local window review. Never copy a frame,
// surface pointer, raw clock, screen title or text from a video source.
// The owner displays these numbers only after closing the stream.
#pragma once
#include "f15_standard.hpp"
#include <algorithm>
#include <array>
#include <tuple>

namespace f15results {
using f15standard::Phase;
using f15standard::Tone;
using f15standard::Turn;

struct Outcome {
    Phase phase{};
    Tone tone{};
    Turn then{};
    int direction = 0, layout = 0;
    std::array<char, 6> digits{};
    std::array<char, 3> unit{};
    auto key() const {
        return std::tie(phase, tone, then, direction, layout, digits, unit);
    }
};

// A human may compare a whole time group against a separate observation
// after the stream ends. Unobserved and mixed groups stay unrated.
enum Verdict : unsigned { Unrated, Same, Wrong, Stale, BlankOK, Missed, VerdictCount };
struct Row {
    Outcome outcome{};
    unsigned from = 0, to = 0, count = 0, maxDelay = 0;
    unsigned verdict = Unrated;
};

struct Trial {
    // At 6 Hz, even an entirely different reading on each sample fits.
    // Keep counting after the cap. Never hide that details were omitted.
    static constexpr unsigned capacity = 240;
    Row rows[capacity]{};
    unsigned size = 0, pictures = 0, confirmed = 0, reminders = 0, maps = 0;
    unsigned dashboard = 0, expiries = 0, restarts = 0, unlisted = 0, conflicts = 0, late = 0;
    unsigned lastMs = 0, maxGap = 0;
    f15standard::Units units = f15standard::Units::metric;
    bool separate = false, demo = false, native = false;

    unsigned blank() const { return pictures - confirmed - reminders - maps; }

    bool mark(unsigned group, unsigned verdict) {
        if (group >= size || verdict >= VerdictCount) return false;
        const bool cue = rows[group].outcome.phase == Phase::confirmed;
        if (verdict != Unrated && (verdict <= Stale) != cue) return false;
        rows[group].verdict = verdict;
        return true;
    }

    std::array<unsigned, VerdictCount> counts() const {
        std::array<unsigned, VerdictCount> total{unlisted};
        for (unsigned i = 0; i < size; ++i) total[rows[i].verdict] += rows[i].count;
        return total;
    }

    void restart() {
        ++restarts;
        separate = true;
    }

    // Call once per refresh after the expiry check, including timer ticks.
    // Only the first refresh of an advancing observation contributes.
    void observe(const f15standard::Session &session) {
        if (session.expired != expiries) {
            expiries = session.expired;
            separate = true;
        }
        if (session.checked == pictures) return;
        record(session.view, unsigned(session.last - session.start), unsigned(session.clock - session.last));
    }

    // Only the native reader's result at preview time counts. Its pixels
    // are borrowed and stay with the reader. It has no map appearance,
    // route history or follow-on data.
    void observeNative(const f15_visual_result &result, unsigned at, unsigned delay) {
        f15standard::Display view;
        if (result.status == F15_VISUAL_READY) {
            view.phase = Phase::confirmed;
            view.full = result;
        } else if (result.status == F15_VISUAL_WAITING) {
            view.phase = Phase::checking;
        } else if (result.status == F15_VISUAL_UNIT_CONFLICT) {
            view.phase = Phase::unitConflict;
        } else if (result.status == F15_VISUAL_STALE) {
            view.phase = Phase::late;
        }
        record(view, at, delay);
    }

private:
    void record(const f15standard::Display &view, unsigned at, unsigned delay) {
        ++pictures;
        Outcome sample;
        sample.phase = view.phase;
        sample.tone = view.tone;
        if (view.phase == Phase::confirmed) {
            ++confirmed;
            dashboard += view.full.layout == F15_VISUAL_DASHBOARD;
            sample.direction = view.full.direction;
            sample.then = view.then;
            sample.layout = view.full.layout;
            std::copy_n(view.full.digits, sample.digits.size(), sample.digits.begin());
            std::copy_n(view.full.unit, sample.unit.size(), sample.unit.begin());
        } else if (view.phase == Phase::history || view.phase == Phase::oldMap) {
            ++reminders;
        } else if (view.phase == Phase::map) {
            ++maps;
        } else if (view.phase == Phase::unitConflict) {
            ++conflicts;
        } else if (view.phase == Phase::late) {
            ++late;
        }
        if (pictures > 1) maxGap = std::max(maxGap, at - lastMs);
        lastMs = at;
        // Keep five-second test intervals separate even for identical cues.
        if (size && !separate && rows[size-1].to / 5000 == at / 5000 &&
            rows[size-1].outcome.key() == sample.key()) {
            auto &r = rows[size-1];
            r.to = at;
            ++r.count;
            r.maxDelay = std::max(r.maxDelay, delay);
        } else if (size < capacity) {
            rows[size++] = {sample, at, at, 1, delay};
            separate = false;
        } else {
            separate = true;
            ++unlisted;
        }
    }
};
} // namespace f15results
