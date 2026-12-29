/* Disposable selector host. Only update_process.py creates the test database
   and grants an operation. The five 32-byte identities are synthetic. */
#include "f15_update.h"
#include <sqlite3.h>
#include <stdio.h>
#include <string.h>

static const f15_update_plan plan = {
    {7, F15_UPDATE_STABLE, 1, {1}, {2}, {3}}, {4}, {5}
};

typedef struct {
    const char *request, *pause_at;
} controller;

static int checkpoint(const controller *c, const char *point) {
    if (strcmp(c->pause_at, point)) return 1;
    puts(point);
    fflush(stdout);
    return getchar() == 'G'; /* an absent acknowledgement must not cause a retry */
}

static int connect_store(sqlite3 **db) {
    return sqlite3_open_v2("selector.db", db, SQLITE_OPEN_READWRITE, NULL) == SQLITE_OK &&
           sqlite3_busy_timeout(*db, 5000) == SQLITE_OK &&
           sqlite3_exec(*db, "PRAGMA synchronous=FULL", NULL, NULL, NULL) == SQLITE_OK;
}

/* Every inspection uses a new connection, never the writer's transaction. */
static int read_marker(const controller *c, f15_update_marker *m, int *candidate_ok) {
    sqlite3 *db = NULL;
    sqlite3_stmt *st = NULL;
    const char *sql = "SELECT revision,phase,held_off,package,review,fallback,candidate_ok "
                      "FROM selector WHERE id=1 AND request=? AND held_off=1";
    int ok = connect_store(&db) && sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK &&
             sqlite3_bind_text(st, 1, c->request, -1, SQLITE_STATIC) == SQLITE_OK &&
             sqlite3_step(st) == SQLITE_ROW;
    if (ok) {
        m->revision = (uint64_t)sqlite3_column_int64(st, 0);
        m->phase = (uint32_t)sqlite3_column_int(st, 1);
        m->held_off = (uint32_t)sqlite3_column_int(st, 2);
        uint8_t *fields[] = {m->package, m->review, m->fallback};
        for (int i = 0; i < 3; ++i) {
            const void *value = sqlite3_column_blob(st, 3 + i);
            if (!value || sqlite3_column_bytes(st, 3 + i) != 32) {
                ok = 0;
                break;
            }
            memcpy(fields[i], value, 32);
        }
        *candidate_ok = sqlite3_column_int(st, 6);
    }
    sqlite3_finalize(st);
    sqlite3_close(db);
    return ok;
}

static int inspect(void *ctx, const f15_update_plan *p, f15_update_marker *m) {
    int available;
    (void)p;
    return read_marker(ctx, m, &available);
}

static int ready(void *ctx, const f15_update_plan *p, const f15_update_marker *m) {
    f15_update_marker live;
    int available;
    (void)p;
    return read_marker(ctx, &live, &available) && f15_update_same(m, &live) &&
           (m->phase == F15_UPDATE_RESTORED || available == 1);
}

static int bind_marker(sqlite3_stmt *st, int i, const f15_update_marker *m) {
    return sqlite3_bind_int64(st, i, (sqlite3_int64)m->revision) == SQLITE_OK &&
           sqlite3_bind_int(st, i + 1, (int)m->phase) == SQLITE_OK &&
           sqlite3_bind_int(st, i + 2, (int)m->held_off) == SQLITE_OK &&
           sqlite3_bind_blob(st, i + 3, m->package, 32, SQLITE_STATIC) == SQLITE_OK &&
           sqlite3_bind_blob(st, i + 4, m->review, 32, SQLITE_STATIC) == SQLITE_OK &&
           sqlite3_bind_blob(st, i + 5, m->fallback, 32, SQLITE_STATIC) == SQLITE_OK;
}

static int swap(void *ctx, const f15_update_plan *p, const f15_update_marker *from,
                const f15_update_marker *to) {
    const controller *c = ctx;
    if (f15_update_same(from, &p->before) && !checkpoint(c, "qualified")) return 0;
    const char *stage = to->phase == F15_UPDATE_CHECKING ? "pending" :
                        to->phase == F15_UPDATE_STABLE ? "stable" : "rollback";
    char before[32], after[32];
    snprintf(before, sizeof before, "before-%s", stage);
    snprintf(after, sizeof after, "after-%s", stage);
    sqlite3 *db = NULL;
    sqlite3_stmt *st = NULL;
    const char *sql = "UPDATE selector SET revision=?,phase=?,held_off=?,package=?,review=?,fallback=? "
                      "WHERE id=1 AND revision=? AND phase=? AND held_off=? AND package=? "
                      "AND review=? AND fallback=? AND request=? AND (candidate_ok=1 OR ?=1)";
    int ok = connect_store(&db) &&
             sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL) == SQLITE_OK &&
             sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK &&
             bind_marker(st, 1, to) && bind_marker(st, 7, from) &&
             sqlite3_bind_text(st, 13, c->request, -1, SQLITE_STATIC) == SQLITE_OK &&
             sqlite3_bind_int(st, 14, to->phase == F15_UPDATE_RESTORED) == SQLITE_OK &&
             sqlite3_step(st) == SQLITE_DONE && sqlite3_changes(db) == 1 &&
             checkpoint(c, before) && sqlite3_exec(db, "COMMIT", NULL, NULL, NULL) == SQLITE_OK;
    sqlite3_finalize(st);
    sqlite3_close(db);
    return ok && checkpoint(c, after);
}

int main(int argc, char **argv) {
    if (argc != 3 || (strcmp(argv[1], "select") && strcmp(argv[1], "restore"))) return 2;
    controller c = {argv[1], argv[2]};
    const f15_update_host host = {&c, inspect, swap, ready};
    int result;
    if (!strcmp(c.request, "select")) {
        f15_update_confirmation receipt;
        f15_update_marker after;
        result = f15_update_select_confirmed(&host, &plan, &receipt);
        /* Lost acknowledgements leave no proof, even after a durable
           commit. A separate reader must still agree with the receipt. */
        int available;
        int confirmed = read_marker(&c, &after, &available) &&
                        f15_update_matches(&receipt, &plan, &after, plan.candidate);
        if (confirmed != (result == F15_UPDATE_HELD)) return 4;
    } else result = f15_update_restore(&host, &plan);
    switch (result) {
    case F15_UPDATE_BLOCKED: puts("blocked"); break;
    case F15_UPDATE_HELD: puts("held"); break;
    case F15_UPDATE_BACK: puts("back"); break;
    case F15_UPDATE_UNKNOWN: puts("unknown"); break;
    default: return 3;
    }
    return 0;
}
