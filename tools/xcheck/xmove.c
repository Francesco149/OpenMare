/*
 * xmove.c — the PORT's prediction for ONE convoy at-sea step
 * (src/ships.c convoy_move_step, retail FUN_00502110), computed over a
 * live-read pre-tick snapshot. Feed it the exact records read from retail
 * between two ticks and it prints the post-step state the ported step
 * would produce — so a live tick can be cross-checked field by field
 * against the port (the pm119 convoy-movement live cross-check; same
 * pattern as xcheck.c for the trade ops). Driven by xmove_convoy.py.
 *
 * stdin, line-based (key=value tokens; addresses/ids are indices):
 *   container nships=128 nconvoys=32 sidecount=.. seahead=.. porthead=..
 *             freeships=.. freeconvoys=.. freeshipsalt=.. convoyhead=..
 *   env player=36 merchants=40 towns=40 tick=12345 every32=0 trcount=..
 *   ai v=0,1,1,...                    (merchants entries; merchant+0x8!=0)
 *   townflags v=0x0,0x100,...         (towns entries; town+0x2c8)
 *   postown x=.. y=.. town=..         (pre-resolved nav_pos_to_town, repeatable)
 *   ship idx=88 owner=22 ... (every scalar field, see parse_ship)
 *   wares idx=88 v=0,200,...          (24 ints)
 *   route idx=88 pts=100:200,300:400  (waypoints of ship->route)
 *   convoy idx=19 owner=22 ...        (see parse_convoy)
 *   step cid=19
 *
 * Output on `step`: `ret=..`, then `ship idx=..`/`convoy idx=..`/`container`
 * dumps in the same token format, then `seam <name> ...` one line per
 * env-seam call the step made (in call order).
 *
 *   build (from tools/xcheck/): gcc -std=c11 -I ../../src xmove.c \
 *              ../../src/ships.c ../../src/economy.c -o xmove -lm
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ships.h"

#define MAXTOK 64
#define MAXPOSTOWN 64

static ships_t S;
static ships_env_t E;
static int fed_ship[4096], fed_convoy[1024];

static uint8_t  ai_flags[256];
static uint32_t town_flag_words[64];
static struct { int16_t x, y; int town; } postown[MAXPOSTOWN];
static int n_postown;

/* ── seam log ───────────────────────────────────────────────────────────── */
static void seam(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fputs("seam ", stdout);
    vfprintf(stdout, fmt, ap);
    fputc('\n', stdout);
    va_end(ap);
}

static int  cb_is_ai(void *c, uint8_t m) { (void)c; return ai_flags[m]; }
static void cb_touch(void *c, uint8_t m) { (void)c; seam("merchant_touch m=%u", m); }
static void cb_aim(void *c, ship_t *sh, uint32_t speed, int16_t wx, int16_t wy)
{
    (void)c;
    seam("nav_aim ship=%ld speed=%u wx=%d wy=%d",
         (long)(sh - S.ships), speed, wx, wy);
}
static int cb_pos_to_town(void *c, int16_t x, int16_t y)
{
    (void)c;
    for (int i = 0; i < n_postown; i++)
        if (postown[i].x == x && postown[i].y == y) {
            seam("nav_pos_to_town x=%d y=%d -> %d", x, y, postown[i].town);
            return postown[i].town;
        }
    seam("nav_pos_to_town x=%d y=%d -> UNMAPPED(-1)", x, y);
    return -1;
}
static void cb_drop_route(void *c, uint16_t id) { (void)c; seam("view_drop_route id=%u", id); }
static void cb_post_event(void *c, uint8_t m, uint16_t code, int16_t x, int16_t y,
                          uint16_t arg)
{ (void)c; seam("post_event m=%u code=%u x=%d y=%d arg=%u", m, code, x, y, arg); }
static void cb_tr_release(void *c, uint16_t idx) { (void)c; seam("trade_route_release idx=%u", idx); }
static uint16_t cb_side_alloc(void *c)
{ (void)c; seam("side_record_alloc -> %u", S.side_count); return S.side_count++; }
static void cb_view_detach(void *c, uint16_t cid, uint16_t dead)
{ (void)c; seam("member_view_detach cid=%u dead=%u", cid, dead); }
static uint32_t cb_town_flags(void *c, uint8_t t)
{ (void)c; seam("town_flags town=%u -> 0x%x", t, town_flag_words[t]); return town_flag_words[t]; }
static void cb_nudge(void *c, uint16_t rec, uint16_t lid, uint16_t arg)
{ (void)c; (void)rec; seam("drift_nudge leader=%u arg=%u", lid, arg); }
static void cb_notify(void *c, uint16_t rec, uint16_t lid) { (void)c; (void)rec; seam("human_notify leader=%u", lid); }
static void cb_wreck_alloc(void *c, uint16_t cid, uint32_t tick)
{ (void)c; seam("wreck_alloc cid=%u tick=%u", cid, tick); }
static void cb_wreck_event(void *c) { (void)c; seam("view_wreck_event"); }
static int32_t cb_gold(void *c, uint8_t m) { (void)c; seam("merchant_gold m=%u", m); return 0; }
static void cb_set_gold(void *c, uint8_t m, int32_t g)
{ (void)c; seam("merchant_set_gold m=%u gold=%d", m, g); }

/* ── tokenizer: `key=value` fields on one line ──────────────────────────── */
static int split(char *line, char *toks[])
{
    int n = 0;
    for (char *p = strtok(line, " \t\r\n"); p && n < MAXTOK;
         p = strtok(NULL, " \t\r\n"))
        toks[n++] = p;
    return n;
}
static const char *val(char *toks[], int n, const char *key)
{
    size_t k = strlen(key);
    for (int i = 1; i < n; i++)
        if (strncmp(toks[i], key, k) == 0 && toks[i][k] == '=')
            return toks[i] + k + 1;
    return NULL;
}
static long lval(char *toks[], int n, const char *key, long dflt)
{
    const char *v = val(toks, n, key);
    return v ? strtol(v, NULL, 0) : dflt;
}
static int csv(const char *v, long *out, int max)
{
    int n = 0;
    while (v && *v && n < max) {
        out[n++] = strtol(v, (char **)&v, 0);
        if (*v == ',' || *v == ':') v++;
    }
    return n;
}

/* ── record parse/dump ──────────────────────────────────────────────────── */
static void parse_ship(char *t[], int n)
{
    int idx = (int)lval(t, n, "idx", -1);
    if (idx < 0 || idx >= S.ships_size) { fprintf(stderr, "bad ship idx\n"); exit(2); }
    ship_t *e = &S.ships[idx];
    fed_ship[idx] = 1;
    e->owner       = (uint8_t)lval(t, n, "owner", 0xff);
    e->anim_kind   = (uint8_t)lval(t, n, "anim_kind", 0);
    e->avoid_latch = (uint16_t)lval(t, n, "avoid", 0);
    e->next_of_merchant = (uint16_t)lval(t, n, "nextm", 0xffff);
    e->next        = (uint16_t)lval(t, n, "next", 0xffff);
    e->convoy      = (uint16_t)lval(t, n, "convoy", 0xffff);
    e->order_prev  = (uint16_t)lval(t, n, "oprev", 0xffff);
    e->order_next  = (uint16_t)lval(t, n, "onext", 0xffff);
    e->type        = (uint8_t)lval(t, n, "type", 0);
    e->capacity    = (uint32_t)lval(t, n, "cap", 0);
    e->max_health  = (uint32_t)lval(t, n, "maxhp", 0);
    e->health      = (int32_t)lval(t, n, "hp", 0);
    e->x           = (uint32_t)lval(t, n, "x", 0);
    e->y           = (uint32_t)lval(t, n, "y", 0);
    e->vx          = (int32_t)lval(t, n, "vx", 0);
    e->vy          = (int32_t)lval(t, n, "vy", 0);
    e->anim_rate   = (uint32_t)lval(t, n, "anim", 0);
    e->waypoint    = (uint16_t)lval(t, n, "wp", 0);
    e->route_needs_free = (uint8_t)lval(t, n, "needsfree", 0);
    e->prev_town   = (uint8_t)lval(t, n, "prevtown", 0xff);
    e->dest_town   = (uint8_t)lval(t, n, "desttown", 0xff);
    e->town        = (uint8_t)lval(t, n, "town", 0xff);
    e->follow      = (uint16_t)lval(t, n, "follow", 0xffff);
    e->dirty       = (uint16_t)lval(t, n, "dirty", 0);
    e->idle_age    = (int16_t)lval(t, n, "idleage", 0);
    e->crew        = (uint16_t)lval(t, n, "crew", 0);
    e->side_record = (uint16_t)lval(t, n, "siderecord", 0xffff);
    e->depart_tick = (uint32_t)lval(t, n, "depart", 0);
    e->eta_tick    = (uint32_t)lval(t, n, "eta", 0);
    e->load        = (uint32_t)lval(t, n, "load", 0);
    e->hold_penalty= (int32_t)lval(t, n, "holdpen", 0);
    e->crew_need   = (int32_t)lval(t, n, "crewneed", 0);
    e->voyages     = (uint16_t)lval(t, n, "voyages", 0);
    e->trade_route = (uint16_t)lval(t, n, "traderoute", 0xffff);
    e->status      = (uint16_t)lval(t, n, "status", 0);
    e->flags136    = (uint8_t)lval(t, n, "flags136", 0);
    e->flags137    = (uint8_t)lval(t, n, "flags137", 0);
    e->counter     = (uint16_t)lval(t, n, "counter", 0);
    e->aux_hold    = (uint16_t)lval(t, n, "auxhold", 0);
    e->pax         = (uint8_t)lval(t, n, "pax", 0);
    e->autoroute   = (uint8_t)lval(t, n, "autoroute", 0);
    e->loss_arg    = (uint16_t)lval(t, n, "lossarg", 0);
}

static void parse_convoy(char *t[], int n)
{
    int idx = (int)lval(t, n, "idx", -1);
    if (idx < 0 || idx >= S.convoys_size) { fprintf(stderr, "bad convoy idx\n"); exit(2); }
    convoy_t *c = &S.convoys[idx];
    fed_convoy[idx] = 1;
    c->owner     = (uint8_t)lval(t, n, "owner", 0xff);
    c->type_mask = (uint8_t)lval(t, n, "typemask", 0);
    c->capacity  = (uint32_t)lval(t, n, "cap", 0);
    c->next      = (uint16_t)lval(t, n, "next", 0xffff);
    c->members   = (uint16_t)lval(t, n, "members", 0xffff);
    c->speed     = (uint32_t)lval(t, n, "speed", 0);
    c->leader    = (uint16_t)lval(t, n, "leader", 0xffff);
    c->status    = (uint16_t)lval(t, n, "status", 0);
    c->flags     = (uint16_t)lval(t, n, "flags", 0);
    c->counter   = (uint16_t)lval(t, n, "counter", 0);
    c->flags32   = (uint32_t)lval(t, n, "flags32", 0);
    c->town      = (uint16_t)lval(t, n, "town", 0xffff);
    c->prev_town = (uint8_t)lval(t, n, "prevtown", 0xff);
    c->dest_town = (uint8_t)lval(t, n, "desttown", 0xff);
    c->payout    = (int32_t)lval(t, n, "payout", 0);
    c->word24    = (uint16_t)lval(t, n, "word24", 0xffff);
}

static void dump_ship(int idx)
{
    ship_t *e = &S.ships[idx];
    printf("ship idx=%d owner=%u next=%u convoy=%u oprev=%u onext=%u "
           "hp=%d x=%u y=%u vx=%d vy=%d anim=%u wp=%u needsfree=%u "
           "prevtown=%u desttown=%u town=%u dirty=0x%x idleage=%d "
           "eta=%u status=0x%x flags136=0x%x counter=%u autoroute=%u "
           "anim_kind=%u route=%d load=%u\n",
           idx, e->owner, e->next, e->convoy, e->order_prev, e->order_next,
           e->health, e->x, e->y, e->vx, e->vy, e->anim_rate, e->waypoint,
           e->route_needs_free, e->prev_town, e->dest_town, e->town, e->dirty,
           e->idle_age, e->eta_tick, e->status, e->flags136, e->counter,
           e->autoroute, e->anim_kind, e->route != NULL, e->load);
}

static void dump_convoy(int idx)
{
    convoy_t *c = &S.convoys[idx];
    printf("convoy idx=%d owner=%u typemask=0x%x cap=%u next=%u members=%u "
           "speed=%u leader=%u status=0x%x flags=0x%x counter=%u "
           "flags32=0x%x town=%u prevtown=%u desttown=%u payout=%d "
           "word24=0x%x\n",
           idx, c->owner, c->type_mask, c->capacity, c->next, c->members,
           c->speed, c->leader, c->status, c->flags, c->counter, c->flags32,
           c->town, c->prev_town, c->dest_town, c->payout, c->word24);
}

int main(void)
{
    char line[8192], *t[MAXTOK];
    uint32_t tick = 0;
    int every32 = 0;

    memset(&E, 0, sizeof E);
    E.merchant_is_ai      = cb_is_ai;
    E.merchant_touch      = cb_touch;
    E.nav_aim             = cb_aim;
    E.nav_pos_to_town     = cb_pos_to_town;
    E.view_drop_route     = cb_drop_route;
    E.post_event          = cb_post_event;
    E.trade_route_release = cb_tr_release;
    E.side_record_alloc   = cb_side_alloc;
    E.member_view_detach  = cb_view_detach;
    E.town_flags          = cb_town_flags;
    E.drift_nudge         = cb_nudge;
    E.human_notify        = cb_notify;
    E.wreck_alloc         = cb_wreck_alloc;
    E.view_wreck_event    = cb_wreck_event;
    E.merchant_gold       = cb_gold;
    E.merchant_set_gold   = cb_set_gold;

    while (fgets(line, sizeof line, stdin)) {
        int n = split(line, t);
        if (n == 0 || t[0][0] == '#')
            continue;
        if (strcmp(t[0], "container") == 0) {
            S.ships_size    = (uint16_t)lval(t, n, "nships", 0);
            S.convoys_size  = (uint16_t)lval(t, n, "nconvoys", 0);
            S.ships   = calloc(S.ships_size, sizeof(ship_t));
            S.convoys = calloc(S.convoys_size, sizeof(convoy_t));
            for (int i = 0; i < S.ships_size; i++) {
                ship_t *e = &S.ships[i];
                e->next = e->convoy = e->order_prev = e->order_next = 0xffff;
                e->next_of_merchant = e->follow = 0xffff;
                e->status = SHIP_ST_FREE;
            }
            S.side_count     = (uint16_t)lval(t, n, "sidecount", 0);
            S.free_side      = (uint16_t)lval(t, n, "freeside", 0xffff);
            S.free_ships     = (uint16_t)lval(t, n, "freeships", 0xffff);
            S.free_convoys   = (uint16_t)lval(t, n, "freeconvoys", 0xffff);
            S.free_ships_alt = (uint16_t)lval(t, n, "freeshipsalt", 0xffff);
            S.port_head      = (uint16_t)lval(t, n, "porthead", 0xffff);
            S.sea_head       = (uint16_t)lval(t, n, "seahead", 0xffff);
            S.convoy_head    = (uint16_t)lval(t, n, "convoyhead", 0xffff);
        } else if (strcmp(t[0], "env") == 0) {
            E.player            = (uint8_t)lval(t, n, "player", 0xff);
            E.merchant_count    = (uint8_t)lval(t, n, "merchants", 0);
            E.town_count        = (uint8_t)lval(t, n, "towns", 0);
            E.trade_route_count = (uint16_t)lval(t, n, "trcount", 0);
            E.sim_live          = (int)lval(t, n, "simlive", 1);
            tick    = (uint32_t)lval(t, n, "tick", 0);
            every32 = (int)lval(t, n, "every32", -1);
            if (every32 < 0)
                every32 = (tick & 0x1f) == 0;
        } else if (strcmp(t[0], "ai") == 0) {
            long v[256];
            int k = csv(val(t, n, "v"), v, 256);
            for (int i = 0; i < k; i++) ai_flags[i] = (uint8_t)v[i];
        } else if (strcmp(t[0], "townflags") == 0) {
            long v[64];
            int k = csv(val(t, n, "v"), v, 64);
            for (int i = 0; i < k; i++) town_flag_words[i] = (uint32_t)v[i];
        } else if (strcmp(t[0], "postown") == 0) {
            if (n_postown < MAXPOSTOWN) {
                postown[n_postown].x    = (int16_t)lval(t, n, "x", 0);
                postown[n_postown].y    = (int16_t)lval(t, n, "y", 0);
                postown[n_postown].town = (int)lval(t, n, "town", -1);
                n_postown++;
            }
        } else if (strcmp(t[0], "ship") == 0) {
            parse_ship(t, n);
        } else if (strcmp(t[0], "convoy") == 0) {
            parse_convoy(t, n);
        } else if (strcmp(t[0], "wares") == 0) {
            int idx = (int)lval(t, n, "idx", -1);
            long v[24] = {0};
            csv(val(t, n, "v"), v, 24);
            if (idx >= 0 && idx < S.ships_size)
                for (int i = 0; i < 24; i++)
                    S.ships[idx].wares[i] = (int32_t)v[i];
        } else if (strcmp(t[0], "route") == 0) {
            int idx = (int)lval(t, n, "idx", -1);
            long v[512];
            int k = csv(val(t, n, "pts"), v, 512);
            if (idx >= 0 && idx < S.ships_size && k >= 2) {
                ship_route_t *r = malloc(sizeof *r);
                r->len = k / 2;
                r->points = malloc(sizeof(int16_t[2]) * (size_t)r->len);
                for (int i = 0; i < r->len; i++) {
                    r->points[i][0] = (int16_t)v[i * 2];
                    r->points[i][1] = (int16_t)v[i * 2 + 1];
                }
                S.ships[idx].route = r;
                /* route_needs_free stays as the ship line fed it: the arrival
                 * paths READ it (retail semantics); the host copy just leaks
                 * in this one-shot process when it's 0. */
            }
        } else if (strcmp(t[0], "step") == 0) {
            int cid = (int)lval(t, n, "cid", -1);
            int ret = convoy_move_step(&S, &E, (uint16_t)cid, tick, every32);
            printf("ret=%d tick=%u every32=%d\n", ret, tick, every32);
            for (int i = 0; i < S.ships_size; i++)
                if (fed_ship[i]) dump_ship(i);
            for (int i = 0; i < S.convoys_size; i++)
                if (fed_convoy[i]) dump_convoy(i);
            printf("container seahead=%u porthead=%u sidecount=%u\n",
                   S.sea_head, S.port_head, S.side_count);
            fflush(stdout);
        } else {
            fprintf(stderr, "unknown record '%s'\n", t[0]);
            return 2;
        }
    }
    return 0;
}
