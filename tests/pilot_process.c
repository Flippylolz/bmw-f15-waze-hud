/* A short-lived test host with a private SQLite ledger. No OS launcher.
   Only tests/pilot_process.py creates the synthetic, one-row approval.
   A separate controller can interrupt this process at each boundary. */
#include "f15_pilot.h"
#include <sqlite3.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static f15_background subscription;

static int checkpoint(const char *pause_at, const char *point) {
    if (strcmp(point, pause_at) != 0) return 1;
    puts(point);
    fflush(stdout);
    return getchar() == 'G';
}

/* This fixture binds one generated request and kit digest. Its supervisor
   represents the human operator. No self-issued approval or new database. */
static int connect_trial(sqlite3 **db) {
    if (sqlite3_open_v2("trial.db", db, SQLITE_OPEN_READWRITE, NULL) != SQLITE_OK)
        return 0;
    return sqlite3_busy_timeout(*db, 5000) == SQLITE_OK &&
           sqlite3_exec(*db, "PRAGMA synchronous=FULL", NULL, NULL, NULL) == SQLITE_OK;
}

static int read_approval(f15_pilot_readback *r) {
    sqlite3 *db = NULL;
    sqlite3_stmt *st = NULL;
    int ok = 0;
    const char *sql = "SELECT digest,receipt FROM trial WHERE id=1 AND authorized=1";
    if (connect_trial(&db) && sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK &&
        sqlite3_step(st) == SQLITE_ROW && sqlite3_column_type(st, 0) == SQLITE_BLOB &&
        sqlite3_column_bytes(st, 0) == 32 && sqlite3_column_blob(st, 0) &&
        sqlite3_column_type(st, 1) == SQLITE_INTEGER) {
        const f15_pilot_request scope = {1, 2, 3, 4, 5, 6, F15_BG_MANEUVER, {0}};
        r->request = scope;
        memcpy(r->request.package, sqlite3_column_blob(st, 0), 32);
        r->receipt = (uint64_t)sqlite3_column_int64(st, 1);
        r->now_ms = 100; /* Synthetic monotonic time for the test. */
        ok = sqlite3_step(st) == SQLITE_DONE;
    }
    sqlite3_finalize(st);
    sqlite3_close(db);
    return ok;
}

static int verify(void *context, const f15_pilot_request *request) {
    f15_pilot_readback r;
    return read_approval(&r) && !r.receipt &&
           f15_pilot_same_request(request, &r.request) && checkpoint(context, "verified");
}

static int consume(void *context, const f15_pilot_request *request, uint64_t *receipt) {
    sqlite3 *db = NULL;
    sqlite3_stmt *st = NULL;
    /* Per-process correlation only. Every scenario has a fresh ledger. */
    const sqlite3_int64 claim = (sqlite3_int64)getpid();
    const char *sql = "UPDATE trial SET receipt=? WHERE id=1 AND authorized=1 "
                      "AND receipt=0 AND digest=?";
    int ok = 0;
    if (connect_trial(&db) &&
        sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL) == SQLITE_OK &&
        sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK &&
        sqlite3_bind_int64(st, 1, claim) == SQLITE_OK &&
        sqlite3_bind_blob(st, 2, request->package, 32, SQLITE_STATIC) == SQLITE_OK &&
        sqlite3_step(st) == SQLITE_DONE && sqlite3_changes(db) == 1 &&
        checkpoint(context, "pending")) {
        ok = sqlite3_exec(db, "COMMIT", NULL, NULL, NULL) == SQLITE_OK;
    }
    sqlite3_finalize(st);
    sqlite3_close(db);
    if (!ok || !checkpoint(context, "committed")) return 0;
    *receipt = (uint64_t)claim;
    return 1;
}

static int confirm(void *context, f15_pilot_readback *saved) {
    return read_approval(saved) && saved->receipt == (uint64_t)getpid() &&
           checkpoint(context, "confirmed");
}

int main(int argc, char **argv) {
    f15_pilot_request q = {1, 2, 3, 4, 5, 6, F15_BG_MANEUVER, {0}};
    if (argc != 2 || fread(q.package, 1, sizeof q.package, stdin) != sizeof q.package)
        return 2;
    const f15_pilot_host h = {argv[1], verify, consume, confirm};
    if (!f15_pilot_open(&subscription, &h, &q)) {
        if (subscription.binding) return 3;
        puts("withheld");
        return 0;
    }
    if (subscription.binding != q.binding || f15_background_pending(&subscription).revision)
        return 4;
    if (!checkpoint(argv[1], "opened")) return 5;
    f15_provider_result r = f15_background_stop(&subscription, F15_READ_END);
    if (!r.display.clear || r.display.bgra || subscription.binding) return 6;
    puts("opened and retired");
    return 0;
}
