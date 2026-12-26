/* Offline semantic qualification only. No capture, pixel export, files or transport.
   MS D|F|H open|cancel|end|disconnect|revoke|warning|bmw|occupied|error -
   MS D|F|H tick|check REF STEP ROUTE
   MS D|F|H report REF STEP ROUTE SAMPLE SRC_STEP SRC_ROUTE OBSERVED PRIORITY
   REF is an independent annotation. SAMPLE is the owner's original report.
   Labels are -, Lm, Rm, ULm, URm (1..1500 whole metres). All active rows
   attest independent current display permission and priority at MS. */
#include "f15_card.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { FIELDS = 11, DAY = 86400000, MAX_ROWS = 65536, MAX_LINE = 128 };
typedef struct { uint32_t turn, metres; } cue;
typedef struct { cue label; uint64_t step, due; int local; } observation;
typedef struct {
    unsigned reports, unavailable, source_missing, source_wrong, source_stale, first, changed, queued;
    unsigned checks, expected, exact, missed, wrong, blank, unexpected, delivered, local;
    unsigned late_wake, stale, overdue_ms, late_take, expired, rejected;
} scores;
static scores totals[3];
static struct { const char *name; uint32_t reason; unsigned count; } stops[] = {
    {"cancel", F15_READ_END, 0}, {"end", F15_READ_END, 0},
    {"disconnect", F15_READ_EOF, 0}, {"revoke", F15_READ_REVOKED, 0},
    {"warning", F15_READ_YIELD, 0}, {"bmw", F15_READ_FACTORY, 0},
    {"occupied", F15_READ_YIELD, 0}, {"error", F15_READ_IO_ERROR, 0}
};
#define STOPS (sizeof stops / sizeof stops[0])

static void require(int ok) {
    if (!ok) {
        fputs("Invalid owner trace or handoff.\n", stderr);
        exit(2);
    }
}

/* Bounded ASCII records. No truncation, embedded NUL or unterminated tail. */
static unsigned read_row(char **field, char *line) {
    unsigned n = 0, used = 0;
    int c;
    while ((c = getchar()) != EOF) {
        if (c == '\n') {
            require(used && line[used - 1]);
            line[used] = 0;
            return n;
        }
        require(used < MAX_LINE && c >= ' ' && c <= '~');
        if (!used || !line[used - 1]) {
            require(c != ' ' && n < FIELDS);
            field[n++] = line + used;
        }
        line[used++] = c == ' ' ? 0 : (char)c;
    }
    require(!ferror(stdin) && !used);
    return 0;
}

static unsigned number(const char *s, unsigned limit) {
    unsigned value = 0;
    require(*s >= '1' && *s <= '9');
    do {
        require(*s >= '0' && *s <= '9');
        value = value * 10 + (unsigned)(*s++ - '0'); /* limit never exceeds DAY */
        require(value <= limit);
    } while (*s);
    return value;
}

static cue label(const char *s) {
    cue result = {0, 0};
    if (!strcmp(s, "-")) return result;
    int u = *s == 'U';
    s += u;
    require(*s == 'L' || *s == 'R');
    if (*s == 'L') result.turn = u ? F15_MANEUVER_UTURN_LEFT : F15_MANEUVER_LEFT;
    else result.turn = u ? F15_MANEUVER_UTURN_RIGHT : F15_MANEUVER_RIGHT;
    result.metres = number(s + 1, 1500);
    return result;
}

static int same(cue a, cue b) {
    return a.turn == b.turn && a.metres == b.metres;
}

static f15_owner owner;
static f15_owner_ticket ticket;
static observation last, pending, visible;
static unsigned sessions, opened, phase_since, clock_ms;
static uint64_t wake;
/* A stricter background test needs a known foreground baseline and a
   different confirmed label in the immediately following hidden phase. */
static cue foreground;
static unsigned hidden_changes;
static int expect_change;

static f15_provider_result report(char **v, cue ref, scores *s, const f15_display_status *d) {
    cue actual = label(v[6]);
    f15_maneuver_sample sample = {
        {sessions, sessions, number(v[8], DAY), number(v[10], DAY), 1, 1, F15_MANEUVER_AVAILABLE},
        number(v[9], DAY), number(v[7], 65535), actual.turn, actual.metres
    };
    uint64_t route = sample.status.route_ms;
    require(opened <= route && route <= sample.observed_ms &&
            sample.observed_ms <= sample.status.priority_ms && sample.status.priority_ms <= clock_ms);
    ++s->reports;
    s->unavailable += !actual.turn;
    s->source_missing += !actual.turn && ref.turn;
    s->source_wrong += actual.turn && !same(actual, ref);
    s->source_stale += clock_ms - route >= F15_RX_MAX_AGE_MS;
    f15_provider_result r = f15_owner_push(&owner, clock_ms, &sample, d, &ticket);
    pending = (observation){0};
    if (f15_read_terminal(r.display.event)) return r;
    if (!actual.turn) {
        require(!ticket.session && r.display.clear);
        last = (observation){0};
        return r;
    }
    int first = last.due <= clock_ms;
    int match = !first && last.step == sample.step && same(last.label, actual);
    s->first += first;
    s->changed += !first && !match;
    if (!match) require(r.display.clear);
    observation next = {actual, sample.step, route + F15_RX_MAX_AGE_MS,
                        route >= phase_since && same(actual, ref)};
    if (ticket.session) {
        require(match);
        ++s->queued;
        pending = next;
        pending.local = last.local && next.local;
    }
    last = next;
    return r;
}

static void score(scores *s, cue ref, int delivered) {
    ++s->checks;
    s->delivered += delivered;
    /* A source agreement alone cannot establish the foreground reference.
       Once a display check contradicts this delivery, a later matching tick
       cannot rehabilitate it. A new checked delivery can. */
    if (!same(visible.label, ref)) visible.local = 0;
    if (ref.turn) {
        ++s->expected;
        if (!visible.label.turn) ++s->missed;
        else if (!same(visible.label, ref)) ++s->wrong;
        else {
            ++s->exact;
            if (delivered && visible.local) {
                ++s->local;
                if (s == &totals[2] && foreground.turn && !same(visible.label, foreground)) {
                    ++hidden_changes;
                    foreground = (cue){0}; /* at most one per uninterrupted switch */
                }
            }
        }
    } else if (visible.label.turn) ++s->unexpected;
    else ++s->blank;
}

static const char phases[] = "DFH";

static void replay(unsigned n, char **v) {
    static char phase;
    require(n >= 4);
    unsigned now = number(v[0], DAY);
    const char *p = strchr(phases, *v[1]);
    require(now >= clock_ms && p && !v[1][1]);
    clock_ms = now;
    scores *s = &totals[p - phases];
    const char *op = v[2];
    cue ref = label(v[3]);
    if (phase != *p || !opened) {
        /* A visible label must have been confirmed in the last phase.
           A retained or expired picture cannot establish the baseline. */
        foreground = opened && *p == 'H' && visible.local && now < visible.due
                     ? visible.label : (cue){0};
        phase = *p;
        phase_since = now;
        last.local = pending.local = visible.local = 0;
    }
    if (!strcmp(op, "open")) {
        require(!opened && n == 4 && !ref.turn);
        opened = now;
        ++sessions;
        require(f15_owner_open(&owner, now, sessions, sessions, sessions));
        return;
    }
    require(opened != 0);
    if (wake && now > wake) ++s->late_wake;
    if (visible.due && now > visible.due) {
        ++s->stale;
        s->overdue_ms += (unsigned)(now - visible.due);
    }
    int push = !strcmp(op, "report"), check = !strcmp(op, "check");
    int stop = !push && !check && strcmp(op, "tick");
    int take = check && pending.due;
    f15_provider_result r;
    if (stop) {
        size_t i = 0;
        while (i < STOPS && strcmp(op, stops[i].name)) ++i;
        require(i < STOPS && n == 4 && !ref.turn);
        ++stops[i].count;
        r = f15_owner_stop(&owner, stops[i].reason);
        require(r.display.event == stops[i].reason);
    } else {
        require(n == (push ? FIELDS : 6));
        f15_display_status d = {
            {sessions, sessions, number(v[5], DAY), now, 1, 1, F15_MANEUVER_AVAILABLE},
            sessions, number(v[4], 65535)
        };
        require(opened <= d.owner.route_ms && d.owner.route_ms <= now);
        if (push) r = report(v, ref, s, &d);
        else if (take) {
            s->late_take += now >= pending.due;
            r = f15_owner_take(&owner, now, &d, ticket);
        } else r = f15_owner_tick(&owner, now, &d);
    }
    /* The only label eligible for scoring is the one attached to an
       actually delivered ticket. Never infer a label from the renderer. */
    if (r.display.clear) visible = (observation){0};
    int delivered = r.display.event == F15_READ_BITMAP;
    require(delivered == (r.display.bgra != NULL));
    if (delivered) {
        require(take && now < pending.due);
        visible = pending;
        pending = (observation){0};
    }
    wake = r.wake_ms;
    if (f15_read_terminal(r.display.event)) {
        require(r.display.clear && !wake);
        opened = 0;
        s->rejected += !stop;
        last = pending = (observation){0};
    } else if (!push && (r.display.event == F15_READ_CLEAR || last.due <= now)) {
        last = pending = (observation){0};
    }
    s->expired += r.display.event == F15_READ_EXPIRED;
    require(r.display.expires_ms == visible.due);
    require(wake == (visible.due ? visible.due : last.due));
    if (wake) require(wake > now);
    if (!push && !stop) score(s, ref, delivered);
}

static int summary(void) {
    unsigned local = 0;
    int findings = 0;
    for (unsigned i = 0; i < 3; ++i) {
        const scores *s = &totals[i];
        printf("phase=%c reports=%u unavailable=%u source_missing=%u source_wrong=%u"
               " source_stale=%u first=%u changed=%u queued=%u checks=%u expected=%u exact=%u"
               " missed=%u wrong=%u blank=%u unexpected=%u delivered=%u local=%u"
               " late_wake=%u stale=%u overdue_ms=%u late_take=%u expired=%u rejected=%u\n",
               phases[i], s->reports, s->unavailable, s->source_missing, s->source_wrong,
               s->source_stale, s->first, s->changed, s->queued, s->checks, s->expected, s->exact,
               s->missed, s->wrong, s->blank, s->unexpected, s->delivered, s->local,
               s->late_wake, s->stale, s->overdue_ms, s->late_take, s->expired, s->rejected);
        local += s->local;
        findings |= s->source_stale || s->source_missing || s->source_wrong ||
                    s->missed || s->wrong || s->unexpected || s->stale ||
                    s->late_wake || s->late_take || s->rejected;
    }
    printf("sessions=%u hidden_changes=%u", sessions, hidden_changes);
    for (size_t i = 0; i < STOPS; ++i) printf(" %s=%u", stops[i].name, stops[i].count);
    putchar('\n');
    require(!fflush(stdout) && !ferror(stdout));
    return findings || !local || (expect_change && !hidden_changes);
}

/* The public headers emit independent C99 implementations of these
   clock checks. Exercise them against the matching flat library before
   trusting traces from another build. No messages leave this process. */
static void check_clocks(void) {
    static f15_card card;
    static f15_provider provider;
    const f15_card_frame prefix = {9, 100, 103, 1, 1, 1, 1440, 540, 5760};
    const f15_rx_route route = {{9, 100, F15_RX_STREAM}, F15_RX_WAZE, 1};
    require(f15_rx_fresh(1299, 100) && !f15_rx_fresh(1300, 100));
    require(!f15_rx_fresh(100, 101) && !f15_rx_fresh(100, 0));
    require(!f15_card_advances(&card, &prefix));
    require(f15_card_open_units(&card, 9, F15_CARD_METRIC));
    require(f15_card_advances(&card, &prefix) && !f15_card_deadline(&card));
    require(f15_card_stop(&card, F15_READ_END).display.clear);
    require(!f15_card_advances(&card, &prefix));
    f15_provider_result r = f15_provider_open(&provider, 100, &route, F15_RX_NORMAL, F15_RX_I420);
    require(!f15_read_terminal(r.display.event) && r.wake_ms == 1300);
    require(f15_provider_deadline(&provider) == r.wake_ms);
    r = f15_provider_read(&provider, 1300, NULL, 0);
    require(f15_read_terminal(r.display.event) && r.display.clear && !r.length);
    require(!f15_provider_deadline(&provider));
}

int main(int argc, char **argv) {
    char line[MAX_LINE + 1], *fields[FIELDS];
    unsigned n, rows = 0;
    if (argc == 2 && !strcmp(argv[1], "--check-clocks")) {
        check_clocks();
        return 0;
    }
    expect_change = argc == 2 && !strcmp(argv[1], "--require-hidden-change");
    require(argc == 1 || expect_change);
    while ((n = read_row(fields, line))) {
        require(++rows <= MAX_ROWS);
        replay(n, fields);
    }
    require(!opened && sessions);
    return summary();
}
