/* rh_views.h — retail records ⇄ the port's structs (rh_views.c). */
#ifndef RH_VIEWS_H
#define RH_VIEWS_H

#include "ships.h"
#include "economy.h"
#include "trade_op.h"
#include "trade_book.h"

#define RV_MAX_SHIPS     2048
#define RV_MAX_CONVOYS   512
#define RV_MAX_TOWNS     64
#define RV_MAX_MERCHANTS 256

/* the port's view of the retail world the trade ops reach; `tw` is wired to the arrays below */
typedef struct {
    ships_t                 ships;
    ship_t                  ship[RV_MAX_SHIPS];
    convoy_t                convoy[RV_MAX_CONVOYS];
    econ_town_t             town[RV_MAX_TOWNS];
    trade_book_town_t       town_book[RV_MAX_TOWNS];
    trade_merchant_t        merchant[RV_MAX_MERCHANTS];
    trade_book_merchant_t   book[RV_MAX_MERCHANTS];
    float                   favour[RV_MAX_MERCHANTS][RV_MAX_TOWNS];
    trade_book_ctx_t        book_ctx;
    trade_world_t           tw;
} rv_world_t;

/* build the views from retail memory (NULL: a count exceeds the RV_MAX_* caps — `why` says which) */
/* nonzero: rv_world_load builds only the ships + convoys (merchants / towns untouched by load and store) */
extern int rv_ships_only;
/* >= 0: load / store only that ship record (no convoys, towns, merchants) — the port must touch nothing else */
extern int rv_one_ship;
rv_world_t *rv_world_load(char *why, size_t whyn);
/* the convoy-pool growth rv_world_load puts in ships.grow_convoys (rh_hooks: retail FUN_00509ae0 + a reload) */
extern void (*rv_grow_convoys)(ships_t *s);
/* write every modeled field back to its retail record (fields the port does not model are untouched) */
void rv_world_store(const rv_world_t *w);

/* one ship record (retail stride 0x180) ⇄ ship_t; store writes only the modeled fields */
void rv_ship_load(ship_t *s, const void *rec);
void rv_ship_store(const ship_t *s, void *rec);

/* one town's econ view (the price hooks) */
econ_town_t rv_town(int town);

#endif
