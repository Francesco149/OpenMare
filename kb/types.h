/* types.h - the records, enums and classes of Patrician 3 (Patrician3.exe) at retail's exact layout.
 *
 * Read by IDA's type parser and by gcc (i686, 32-bit pointers): plain C, no includes, no attributes.
 * Offsets and sizes are asserted by tools/kb/check.py from layout.tsv. gap_X = bytes nobody has identified;
 * f_X = a field the code uses (width taken from the instructions) whose meaning is open. A '?' in a comment = a guess.
 * 256 ticks = 1 day. Goods are counted in units: 200 to the barrel, 2000 to the load. */
#ifndef OPENMARE_KB_TYPES_H
#define OPENMARE_KB_TYPES_H

#ifndef OPENMARE_KB_HAVE_STDINT
typedef signed char int8_t;
typedef unsigned char uint8_t;
typedef short int16_t;
typedef unsigned short uint16_t;
typedef int int32_t;
typedef unsigned int uint32_t;
#endif

#pragma pack(push, 1)

/* Goods, in the order of every per-good array */
typedef enum good_t {
    GOOD_GRAIN                        = 0,  /* loads */
    GOOD_MEAT                         = 1,  /* loads */
    GOOD_FISH                         = 2,  /* loads */
    GOOD_BEER                         = 3,  /* barrels */
    GOOD_SALT                         = 4,  /* barrels */
    GOOD_HONEY                        = 5,  /* barrels */
    GOOD_SPICES                       = 6,  /* barrels */
    GOOD_WINE                         = 7,  /* barrels */
    GOOD_CLOTH                        = 8,  /* barrels */
    GOOD_SKINS                        = 9,  /* barrels */
    GOOD_WHALE_OIL                    = 10,  /* barrels */
    GOOD_TIMBER                       = 11,  /* loads */
    GOOD_IRON_GOODS                   = 12,  /* barrels */
    GOOD_LEATHER                      = 13,  /* barrels */
    GOOD_WOOL                         = 14,  /* loads */
    GOOD_PITCH                        = 15,  /* barrels */
    GOOD_PIG_IRON                     = 16,  /* loads */
    GOOD_HEMP                         = 17,  /* loads */
    GOOD_POTTERY                      = 18,  /* barrels */
    GOOD_BRICKS                       = 19,  /* loads */
    GOOD_SWORDS                       = 20,  /* hand weapon */
    GOOD_BOWS                         = 21,  /* hand weapon */
    GOOD_CROSSBOWS                    = 22,  /* hand weapon */
    GOOD_CARBINES                     = 23,  /* hand weapon */
    GOOD_COUNT                        = 24,
} good_t;

/* Social rank in a town (merchant_t.rank) */
typedef enum rank_t {
    RANK_SHOPKEEPER                   = 0,
    RANK_TRADER                       = 1,
    RANK_MERCHANT                     = 2,
    RANK_TRAVELLING_MERCHANT          = 3,
    RANK_COUNCILLOR                   = 4,
    RANK_PATRICIAN                    = 5,
    RANK_LORD_MAYOR                   = 6,
} rank_t;

/* Ship types */
typedef enum ship_type_t {
    SHIP_SNAIKKA                      = 0,  /* smallest crew 5 */
    SHIP_CRAYER                       = 1,  /* smallest crew 8 */
    SHIP_COG                          = 2,  /* smallest crew 10 */
    SHIP_HULK                         = 3,  /* smallest crew 12 */
} ship_type_t;

/* Ship weapons (ship_t.weapon_slots) */
typedef enum ship_weapon_t {
    WEAPON_SMALL_CATAPULT             = 0,
    WEAPON_SMALL_BALLISTA             = 1,
    WEAPON_LARGE_CATAPULT             = 2,
    WEAPON_LARGE_BALLISTA             = 3,
    WEAPON_BOMBARD                    = 4,
    WEAPON_CANNON                     = 5,
    WEAPON_SECOND_HALF                = 6,
    WEAPON_NO_MOUNT                   = 7,
    WEAPON_EMPTY                      = 0xff,
} ship_weapon_t;

/* Status of ships and convoys (ship_t.status, convoy_t.status) */
typedef enum ship_status_t {
    SHIP_ST_IN_PORT                   = 0x0,
    SHIP_ST_WAIT                      = 0x1,  /* counts delay down in port */
    SHIP_ST_UNDOCK                    = 0x2,  /* casts off, 64 ticks */
    SHIP_ST_DOCK                      = 0x3,  /* comes in, 64 ticks */
    SHIP_ST_TO_YARD                   = 0x4,  /* moves to the yard list of the town */
    SHIP_ST_VIEW_RELEASE              = 0x5,  /* leaves the view, then in port */
    SHIP_ST_IN_YARD                   = 0x6,  /* on a list of the town */
    SHIP_ST_BATTLE_A                  = 0x8,
    SHIP_ST_BATTLE_B                  = 0x9,
    SHIP_ST_IDLE_B                    = 0xa,  /* becomes IN_PORT */
    SHIP_ST_AUCTION                   = 0xc,  /* registered for an auction */
    SHIP_ST_BUILDING                  = 0xe,  /* under construction */
    SHIP_ST_SAILING                   = 0xf,
    SHIP_ST_WRECK                     = 0x11,
    SHIP_ST_CRUISE                    = 0x12,  /* pirates and escorts; a lone ship gets a convoy */
    SHIP_ST_IN_BATTLE                 = 0x14,  /* sea battle, or arrived on an automatic route */
    SHIP_ST_STORM                     = 0x15,  /* the entity is a storm */
    SHIP_ST_SINKING                   = 0x16,
    SHIP_ST_FREE                      = 0xff,
} ship_status_t;

/* Bits of ship_t.dirty */
typedef enum ship_dirty_t {
    SHIP_DIRTY_TOWN                   = 0x0008,
    SHIP_DIRTY_STATUS                 = 0x0020,
    SHIP_DIRTY_SPEED                  = 0x0080,
    SHIP_DIRTY_DAMAGE                 = 0x0100,
    SHIP_DIRTY_AGED                   = 0x0200,
    SHIP_DIRTY_STORM_OVER             = 0x0800,
    SHIP_DIRTY_DOCKING                = 0x1000,
    SHIP_DIRTY_MOVED                  = 0x2000,
} ship_dirty_t;

/* Bits of town_t.state_flags */
typedef enum town_flag_t {
    TOWN_F_WINTER                     = 0x00000002,  /* December to February */
    TOWN_F_PLAGUE                     = 0x00000008,
    TOWN_F_SIEGE                      = 0x00000010,
    TOWN_F_HOME_ALLOWED               = 0x00000040,  /* can be a home town */
    TOWN_F_GUILD                      = 0x00000080,  /* has a guild */
    TOWN_F_COUNCIL_MASK               = 0x000000e0,  /* any of them: has a council */
    TOWN_F_BLOCKADE                   = 0x00000200,  /* harbour blockaded */
    TOWN_F_BOYCOTT                    = 0x00000400,
    TOWN_F_PIRATES                    = 0x00000800,
    TOWN_F_FAMINE                     = 0x00001000,
    TOWN_F_FIRE                       = 0x00008000,
    TOWN_F_NEEDS_WEAPONS              = 0x00010000,
    TOWN_F_NEEDED_GOOD_MASK           = 0x007c0000,  /* good_t the town asks for, shifted by 18 */
    TOWN_F_PORT_FROZEN                = 0x04000000,  /* port closed by ice */
} town_flag_t;

/* Record types of the scheduler (sched_rec_t.type) */
/* EREIGNIS_* is the program's own name of the type (pointer table 0x693990, index = type). Where it disagrees with what the
   handler does (0, 3, 8, 12, 47) the constant follows the handler. */
typedef enum sched_type_t {
    SCHED_IMMIGRANTS                  = 0,  /* EREIGNIS_PFEFFER; handler 0x4db330; 10 days + rand 0..1023 ticks; kept */
    SCHED_DEBT                        = 1,  /* EREIGNIS_KREDITE; handler 0x4db4e0; due at repayment, re-armed +0xa00 while open */
    SCHED_ELECTION                    = 2,  /* EREIGNIS_BM_WAHL; handler 0x4dbb00; yearly per town; kept */
    SCHED_WORLD10                     = 3,  /* EREIGNIS_CONTROL; handler 0x4dda40; +0xa00 (10 days); kept */
    SCHED_MERCHANT_TURN               = 4,  /* EREIGNIS_HANDLER; handler 0x4dfc94; AI: own think period, human +0x1f00; kept */
    SCHED_TRIAL                       = 5,  /* EREIGNIS_ANKLAGE; handler 0x4e5b84; stages, then freed */
    SCHED_YARD_EXPERIENCE             = 6,  /* EREIGNIS_WERFTQUALITAET; handler 0x4e2144; +0x700 (weekly); kept */
    SCHED_FEAST                       = 7,  /* EREIGNIS_STADTFEST; handler 0x4e23a4; once */
    SCHED_PIRATES                     = 8,  /* EREIGNIS_KAPITAENUPDATE; handler 0x4e2634; +0x400 or handler; kept */
    SCHED_HARVEST                     = 9,  /* EREIGNIS_MISSERNTE; handler 0x4e2824; stages, +0x700 each at first */
    SCHED_SHIP_AUCTION                = 10,  /* EREIGNIS_VERSTEIGERUNG; handler 0x4e2cd4; phases, then freed */
    SCHED_NEW_SHIP                    = 11,  /* EREIGNIS_SCHIFFNEUBAU; handler 0x4e37f4; +period + 1 until success or tries used */
    SCHED_LAND_TRANSPORT              = 12,  /* EREIGNIS_GEBURTSTAG; handler 0x4e38b4; stages, then freed */
    SCHED_SEASON                      = 13,  /* EREIGNIS_WETTERKONTROLLE; handler 0x4e4984; +0x100 (daily); kept */
    SCHED_GAME_GOAL                   = 14,  /* EREIGNIS_ENDBEDINGUNG; handler 0x4e4a44; handler; kept until the goal */
    SCHED_RAID                        = 15,  /* EREIGNIS_EINBRECHER; handler 0x4e5664; once */
    SCHED_TRAVELLER                   = 16,  /* EREIGNIS_REISENDER; handler 0x4e63e4; +32 at sea, +256 in wrong port, until done */
    SCHED_CONTRACT                    = 17,  /* EREIGNIS_LIEFERUNG; handler 0x4e6744; deadline, then daily while goods remain */
    SCHED_EXPEDITION                  = 18,  /* EREIGNIS_EXPEDITION; handler 0x4e6a54; until the return */
    SCHED_AGREEMENT                   = 19,  /* EREIGNIS_SPIELERANGEBOT; handler 0x4e7a14; +64 while pending */
    SCHED_REMINDER                    = 20,  /* EREIGNIS_HOTSEATSPIELER; handler 0x4e7bb4; +0x100 + rand 0..15; dispatcher keeps it only when 0x6dfc18 is set */
    SCHED_WEDDING                     = 21,  /* EREIGNIS_SPIELERHEIRAT; handler 0x4e7c74; once or re-armed by the handler */
    SCHED_BROKER                      = 22,  /* EREIGNIS_WERBER; handler 0x4e8234; handler, +0x6400 after an offer; kept */
    SCHED_BRIDE_LETTER                = 23,  /* EREIGNIS_NEUEBRAUT; handler 0x4e8684; once; handler gets record + 8 */
    SCHED_SHARE_DIVIDEND              = 24,  /* EREIGNIS_ANTEILE; handler 0x4e8804; a company share's dividend on four fixed days a year (table 0x672d78) */
    SCHED_LOAN_OFFERS                 = 25,  /* EREIGNIS_KREDITUPDATER; handler 0x4e8e24; +144 / 192 / 256 + open offers; kept */
    SCHED_TOWN_SAILORS                = 26,  /* EREIGNIS_NEUESEELEUTE; handler 0x4f6c10; (due + 0x40) & ~0xf; kept; runs per merchant */
    SCHED_MISSION_SCRIPT              = 27,  /* EREIGNIS_MISSION; handler 0x4ecf64; set by the script; heap block +12 freed with the record */
    SCHED_PLAGUE                      = 28,  /* EREIGNIS_SEUCHEINDERSTADT; handler 0x4e9094; step + 1 ticks until the end tick */
    SCHED_FIRE                        = 29,  /* EREIGNIS_FEUERINDERSTADT; handler 0x4e9564; short steps, then freed */
    SCHED_TOWN_OFFENCE                = 30,  /* EREIGNIS_AKTIONDERSTADT; handler 0x4dfd44; a foreign town's offence against the League, not a siege (siege_t); stages +0x300 / +0x80 / +0x200 / +0x129 */
    SCHED_TOWN_OFFENCE_START          = 31,  /* EREIGNIS_STADTLOGIK; handler 0x4e0334; picks the next offence, day 148 onwards */
    SCHED_DIET                        = 32,  /* EREIGNIS_AELDERMANNWAHL; handler 0x4dbbd0; yearly, phases in the due tick's low byte; kept */
    SCHED_HANSE_DAY                   = 33,  /* EREIGNIS_HANSETAG; handler 0x4dc1f0; phases in the due tick's low byte */
    SCHED_SHORTAGES                   = 34,  /* EREIGNIS_STADTANGEBOTE; handler 0x4db7c0; handler; kept */
    SCHED_BOYCOTT                     = 35,  /* EREIGNIS_BOYKOTT; handler 0x4e09d4; phases */
    SCHED_BLOCKADE                    = 36,  /* EREIGNIS_BLOCKADE; handler 0x4e09d4; phases */
    SCHED_TOWER_FIRE                  = 37,  /* EREIGNIS_TURMFEUER; handler 0x4e1b84; steps until progress reaches 0 */
    SCHED_SIEGE_FIRE                  = 38,  /* EREIGNIS_BELAGERUNGSFEUER; handler 0x4e1e54; steps until progress reaches 0 */
    SCHED_CAPTAIN_LEAVES              = 39,  /* EREIGNIS_KAPITAEN_ABSCHIED; handler 0x4ddc00; until the captain could be freed */
    SCHED_CAPTAIN_DEMAND              = 40,  /* EREIGNIS_KAPITAEN_ABWERBEN; handler 0x4ddf40; stages */
    SCHED_CAPTAIN_TAVERN              = 41,  /* EREIGNIS_KAPITAEN_FREIGEBEN; handler 0x4dde70; +0xe00 once, then freed */
    SCHED_AI_OFFICE                   = 42,  /* EREIGNIS_NEUES_KONTOR; handler 0x4de4f0; +0x1500 without a founder; kept */
    SCHED_AI_SHIP_ORDER               = 43,  /* EREIGNIS_NEUES_SCHIFF; handler 0x4de790; +0x1500 / +0x2400; kept */
    SCHED_AI_BUILD                    = 44,  /* EREIGNIS_NEUES_GEWERBE; handler 0x4deba0; +period; rescale (4dea20) every 0x5d00 ticks; kept */
    SCHED_AUTO_BID                    = 45,  /* EREIGNIS_HOTSEATGEBOT; handler 0x4e2bc4; follows the auction */
    SCHED_COUNCIL_VOTE                = 46,  /* EREIGNIS_STADTRATSSITZUNG; handler 0x4e9a94; +1 / +4 within the day */
    SCHED_TOWN_GROWTH                 = 47,  /* EREIGNIS_DARLEHENGEBERCONTROL; handler 0x4ea0d4; +0x100 or longer */
    SCHED_TOWN_EVENT                  = 48,  /* EREIGNIS_HANSETAGGRUND; handler 0x4ea594; event tick + 0xa00 */
    SCHED_EXTRA_TAX                   = 49,  /* EREIGNIS_BESONDERESTEUER; handler 0x4eab94; once */
    SCHED_ALDERMAN_MISSION            = 50,  /* EREIGNIS_ELDERMANNAUFGABE; handler 0x4eafe4; +0x200 while open, then per kind */
    SCHED_BURGLARY                    = 51,  /* EREIGNIS_NORMALEINBRUCH; handler 0x4ec934; once */
    SCHED_PIRATE_FLEET                = 52,  /* EREIGNIS_KRIEGSFLOTTE; handler 0x4e09d4; phases; +8 chain saved by 4f39e0 */
    SCHED_PORT_REOPEN                 = 53,  /* EREIGNIS_EISFELDENDE; handler 0x4e94a4; once */
    SCHED_BUILDING_AUCTION            = 54,  /* EREIGNIS_HAUS_VERSTEIGERUNG; handler 0x4e2cd4; as type 10 */
    SCHED_JAIL_END                    = 55,  /* EREIGNIS_STADTSTRAFE_ENDE; handler 0x4d85c0; once; inline in the dispatcher, clears merchant +0x608 bit */
    SCHED_MONUMENT                    = 56,  /* EREIGNIS_DENKMAL_ENTSCHEIDUNG; handler 0x4ecb14; +0x3e00 and more until done */
    SCHED_WALL_EXTENSION              = 57,  /* EREIGNIS_AUTO_MAUER_ERWEITERUNG; handler 0x4ecdf4; +0x100 / +0x1f00 until done */
    SCHED_FREE                        = 0xffff,
} sched_type_t;

/* Operation codes (op_t.code); every change of the world a player makes is one of these */
typedef enum op_code_t {
    OP_SHIP_MOVE                      = 0x00,  /* handler 0x537670 */
    OP_SHIP_SELL_GOODS                = 0x01,  /* handler 0x537340 */
    OP_SHIP_BUY_GOODS                 = 0x02,  /* handler 0x537450 */
    OP_SHIP_REPAIR                    = 0x03,
    OP_SHIP_HIRE_CREW                 = 0x04,  /* handler 0x537c20 */
    OP_SHIP_DISMISS_CREW              = 0x05,  /* handler 0x537dd0 */
    OP_CAPTAIN_HIRE                   = 0x06,  /* handler 0x537ee0 */
    OP_CAPTAIN_DISMISS                = 0x07,  /* handler 0x538000 */
    OP_SHIP_TRANSFER_GOODS            = 0x08,  /* handler 0x538100 */
    OP_SHIP_TRANSFER_WEAPONS          = 0x09,  /* handler 0x538210 */
    OP_SHIP_FREE                      = 0x0a,
    OP_SHIP_EDIT_PATH                 = 0x0b,  /* handler 0x538de0 */
    OP_SHIP_UPGRADE                   = 0x0c,
    OP_SHIP_SET_ATTACK_MODE           = 0x0d,  /* handler 0x5386c0 */
    OP_SHIP_CHASE                     = 0x0e,  /* handler 0x538800 */
    OP_SHIP_SWAP_CAPTAINS             = 0x0f,
    OP_SHIP_MOVE_CREW                 = 0x10,  /* handler 0x538930 */
    OP_SHIP_MOVE_CUTLASSES            = 0x11,  /* handler 0x5389c0 */
    OP_CAPTAIN_GAIN_SKILL             = 0x12,  /* handler 0x538a80 */
    OP_CAPTAIN_EVENT_39               = 0x13,  /* handler 0x538c40 */
    OP_CONVOY_FORM                    = 0x15,
    OP_CONVOY_DISBAND                 = 0x16,
    OP_CONVOY_LEAVE                   = 0x17,  /* handler 0x539270 */
    OP_CONVOY_JOIN                    = 0x18,
    OP_CONVOY_SELL_GOODS              = 0x19,  /* handler 0x539300 */
    OP_CONVOY_BUY_GOODS               = 0x1a,  /* handler 0x539300 */
    OP_CONVOY_TRANSFER_GOODS          = 0x1b,  /* handler 0x5396b0 */
    OP_CONVOY_MOVE                    = 0x1c,
    OP_CONVOY_REPAIR                  = 0x1d,  /* handler 0x539990 */
    OP_EXPEDITION_START               = 0x1e,  /* handler 0x539b50 */
    OP_EXPEDITION_SET_TARGET          = 0x1f,  /* handler 0x539c60 */
    OP_CONVOY_DEPART                  = 0x20,  /* handler 0x539cf0 */
    OP_TOWN_BUILD                     = 0x21,  /* handler 0x53ce30 */
    OP_TOWN_BUILD_RAW                 = 0x22,  /* handler 0x53ce30 */
    OP_TOWN_WALL_START                = 0x23,
    OP_BUILDING_COMPLETE              = 0x24,
    OP_TOWN_BUILD_FACILITY            = 0x25,
    OP_BUILDING_DEMOLISH              = 0x26,  /* handler 0x53cf50 */
    OP_TOWN_ADD_BUILDING_GOODS        = 0x27,
    OP_BUILDING_AUCTION_AT            = 0x28,  /* handler 0x53d190 */
    OP_LOAN_TAKE                      = 0x29,  /* handler 0x539dc0 */
    OP_LOAN_REPAY                     = 0x2a,  /* handler 0x539f30 */
    OP_SCHED_ANSWER_24                = 0x2b,
    OP_SHIP_ORDER                     = 0x2c,
    OP_SHIP_RENAME                    = 0x2d,  /* handler 0x53cce0 */
    OP_SHIP_RENAME_APPEND             = 0x2e,  /* handler 0x53cce0 */
    OP_SHIP_ORDER_CANCEL              = 0x2f,
    OP_CHURCH_GIVE_FOOD               = 0x30,
    OP_CHURCH_EXTEND                  = 0x31,
    OP_CHURCH_DONATE                  = 0x32,
    OP_AUCTION_BID                    = 0x33,  /* handler 0x53a010 */
    OP_AUCTION_ATTEND                 = 0x34,  /* handler 0x53a0b0 */
    OP_AUCTION_SET_LIMIT              = 0x35,  /* handler 0x53a170 */
    OP_SHIP_AUCTION                   = 0x36,
    OP_GUILD_JOIN                     = 0x37,
    OP_AUCTION_SCHEDULE               = 0x38,
    OP_MERCHANT_SET_FIELD4            = 0x39,
    OP_SCHED_EVENT_12                 = 0x3a,  /* handler 0x53a2c0 */
    OP_MISSION_DELIVER                = 0x3b,  /* handler 0x53a3e0 */
    OP_BUILDING_AUCTION               = 0x3c,
    OP_TRADER_CONTRACT                = 0x3d,  /* handler 0x53a620 */
    OP_MERCHANT_MOVE_HOME             = 0x3e,  /* handler 0x53a810 */
    OP_DIET_VOTE                      = 0x3f,  /* handler 0x53aa10 */
    OP_TOWN_MILITIA_DISMISS           = 0x40,
    OP_TOWN_MILITIA_RECRUIT           = 0x41,
    OP_COUNCILLOR_BRIBE               = 0x42,  /* handler 0x53ac50 */
    OP_COUNCILLOR_BRIBE_REFUSED       = 0x43,  /* handler 0x53ad10 */
    OP_TOWN_SET_WATCH_SHIP            = 0x44,  /* handler 0x53ad90 */
    OP_MERCHANT_SET_CANDIDATURE       = 0x45,
    OP_TOWN_SET_MAYOR                 = 0x46,
    OP_TOWN_COFFERS_TRANSFER          = 0x47,  /* handler 0x53af30 */
    OP_COUNCIL_MOTION                 = 0x48,  /* handler 0x53b010 */
    OP_COUNCIL_VOTE                   = 0x49,  /* handler 0x53b0d0 */
    OP_DIET_CALL_RESULT               = 0x4a,  /* handler 0x53b1f0 */
    OP_MISSION_ACCEPT                 = 0x4b,  /* handler 0x53b440 */
    OP_INFORMER_PAY                   = 0x4c,  /* handler 0x53b4d0 */
    OP_GOODS_RECEIVE                  = 0x4d,  /* handler 0x53b5e0 */
    OP_PIRATE_HIRE                    = 0x4e,  /* handler 0x53b850 */
    OP_BURGLARY_ORDER                 = 0x4f,  /* handler 0x53ba40 */
    OP_WEAPONS_DEALER_BUY             = 0x50,  /* handler 0x53bc90 */
    OP_TRADER_CONTRACT_DELIVER        = 0x51,  /* handler 0x53c050 */
    OP_TAVERN_TALK                    = 0x52,  /* handler 0x53c2c0 */
    OP_TRAVELLER_BOARD                = 0x53,  /* handler 0x53c840 */
    OP_MISSION_PASSENGER_BOARD        = 0x54,  /* handler 0x53ca30 */
    OP_INFORMER_MISSION               = 0x55,
    OP_TOWN_ARMOURY_MOVE              = 0x56,  /* handler 0x53caf0 */
    OP_TOWN_SET_SMITH_WARE            = 0x57,
    OP_OFFICE_SELL_GOODS              = 0x58,  /* handler 0x53d2b0 */
    OP_OFFICE_BUY_GOODS               = 0x59,  /* handler 0x53d3c0 */
    OP_BUSINESS_SET_LOAD              = 0x5a,
    OP_MANAGER_SET_ORDER              = 0x5b,  /* handler 0x53d5c0 */
    OP_ARMS_TRADE                     = 0x5c,  /* handler 0x53d6d0 */
    OP_OFFICE_FOUND                   = 0x5d,
    OP_MANAGER_HIRE                   = 0x5e,  /* handler 0x53d990 */
    OP_AGREEMENT_ADD                  = 0x5f,  /* handler 0x53da30 */
    OP_WEDDING_SCHEDULE               = 0x60,  /* handler 0x53da90 */
    OP_MERCHANT_PAY_SCHEDULE_7        = 0x61,  /* handler 0x53dbf0 */
    OP_OFFICE_SET_BYTE_2E4            = 0x62,
    OP_OFFICE_SET_BYTE_2C7            = 0x63,
    OP_SCHED_ADD_51                   = 0x64,
    OP_MERCHANT_REMOVE                = 0x65,
    OP_OFFICE_LOCK_STOCK              = 0x66,
    OP_MANAGER_SET_SKILL              = 0x67,  /* handler 0x53ddf0 */
    OP_ROUTE_ACTIVATE                 = 0x68,  /* handler 0x53df00 */
    OP_ROUTE_SET_ORDER                = 0x69,  /* handler 0x53e480 */
    OP_ROUTE_EDIT_STOP                = 0x6a,  /* handler 0x53e610 */
    OP_ROUTE_REMOVE_STOP              = 0x6b,  /* handler 0x53e7c0 */
    OP_ROUTE_CREATE                   = 0x6c,  /* handler 0x53e890 */
    OP_ROUTE_SET_STOP_FLAGS           = 0x6d,  /* handler 0x53e9c0 */
    OP_LETTER_OP_6E                   = 0x6e,  /* a letter was read */
    OP_LETTER_REMOVE                  = 0x6f,  /* the player deletes a letter */
    OP_LETTER_OP_70                   = 0x70,  /* the letter settings of a merchant */
    OP_LETTER_FREE                    = 0x71,  /* throws away the letters that are too old */
    OP_SCHED_TRAVEL_23                = 0x72,  /* handler 0x53eac0 */
    OP_MISSION_ANSWER                 = 0x74,  /* handler 0x53ec30 */
    OP_AGREEMENT_END                  = 0x75,  /* handler 0x53ecb0 */
    OP_MISSION_TAKE                   = 0x76,  /* handler 0x53edf0 */
    OP_LOAN_DEFAULT_CHOICE            = 0x77,  /* handler 0x53eec0 */
    OP_STORM_SPAWN                    = 0x78,
    OP_INFORMERS_MOVE                 = 0x79,
    OP_TRAVELLER_SPAWN                = 0x7a,
    OP_LOAN_OFFER_SET                 = 0x7b,
    OP_SCHED_ADD_28                   = 0x7c,
    OP_SCHED_ADD_29                   = 0x7d,
    OP_DIET_SCHEDULE                  = 0x7e,  /* handler 0x53f8b0 */
    OP_PORTS_FREEZE                   = 0x7f,
    OP_INDICTMENT_SET                 = 0x80,  /* the dice of a trial; its handler ignores `record` (quirk #133) */
    OP_INDICTMENT_ADD                 = 0x81,  /* handler 0x53fa80 */
    OP_PIRATE_SPAWN                   = 0x82,  /* handler 0x53fb00 */
    OP_SCHED_ADD_0                    = 0x83,
    OP_DIET_CALL_SPECIAL              = 0x84,  /* handler 0x53fca0 */
    OP_MISSION_OFFER_ADD              = 0x85,  /* handler 0x53fd10 */
    OP_MISSION_OFFERS_EXPIRE          = 0x86,
    OP_CHILD_BIRTH                    = 0x87,  /* handler 0x53fea0 */
    OP_TOWN_PAY_PRINCE                = 0x88,
    OP_TOWNEXT_GIVE_GOODS             = 0x89,
    OP_TOWNEXT_OP_8A                  = 0x8a,
    OP_TOWN_REQUEST_ADD               = 0x8b,
    OP_TOWN_REQUEST_REMOVE            = 0x8c,
    OP_TOWN_REQUEST_FULFIL            = 0x8d,
    OP_SIEGE_START                    = 0x8e,
    OP_TOWN_EXTRA_TAX                 = 0x8f,  /* handler 0x540240 */
    OP_SIEGE_CONTROL                  = 0x90,  /* handler 0x540490 */
    OP_SHIP_BOARDED                   = 0x91,  /* handler 0x540520 */
    OP_BATTLE_ORDER_TARGET            = 0x92,  /* handler 0x540f50 */
    OP_BATTLE_ORDER_HEADING           = 0x93,  /* handler 0x541050 */
    OP_BATTLE_STEP                    = 0x94,
    OP_BATTLE_ORDER_MOVE              = 0x95,  /* handler 0x541200 */
    OP_BATTLE_LEAVE                   = 0x96,
    OP_BATTLE_ORDER_BYTE_13E          = 0x97,  /* handler 0x541380 */
    OP_BATTLE_ORDER_BYTE_148          = 0x98,  /* handler 0x5414e0 */
    OP_BATTLE_START                   = 0x99,
    OP_BATTLE_ORDER_FLAG_20           = 0x9a,  /* handler 0x5415e0 */
    OP_BATTLE_ORDER_FLAG_1            = 0x9b,  /* handler 0x541700 */
    OP_BATTLE_CALL_611309             = 0x9f,
    OP_BATTLE_CALL_6116A9             = 0xa0,
    OP_LOBBY_SET_PLAYER               = 0xa2,  /* handler 0x541840 */
    OP_LOBBY_SET_NAME                 = 0xa3,  /* handler 0x5419c0 */
    OP_LOBBY_SET_SLOTS                = 0xa4,  /* handler 0x541ab0 */
    OP_LOBBY_PLAYER_LEFT              = 0xa5,  /* handler 0x541cc0 */
    OP_LOBBY_SET_MERCHANTS            = 0xa6,
    OP_MERCHANT_CREATE_PLAYER         = 0xa7,  /* handler 0x541d70 */
    OP_LOBBY_TAKE_MERCHANT            = 0xa8,  /* handler 0x5421e0 */
    OP_LOBBY_START_GAME               = 0xa9,  /* handler 0x542380 */
    OP_MERCHANT_SET_FIRST_NAME        = 0xaa,
    OP_MERCHANT_SET_SURNAME           = 0xab,
    OP_WORLD_INIT_MAP                 = 0xac,  /* handler 0x542420 */
    OP_EXPEDITION_TOWN_INIT           = 0xad,
    OP_TOWN_NODE_ADD                  = 0xae,  /* handler 0x5424d0 */
    OP_TOWN_INIT                      = 0xaf,
    OP_NAMES_SET_TOWN                 = 0xb0,  /* handler 0x543570 */
    OP_MERCHANTS_CREATE_AI            = 0xb1,  /* handler 0x542860 */
    OP_MERCHANTS_CREATE_AI_TOWN       = 0xb2,  /* handler 0x542980 */
    OP_MERCHANTS_CREATE_EXTRA         = 0xb3,  /* handler 0x542a30 */
    OP_FLEET_CREATE                   = 0xb4,  /* handler 0x542e40 */
    OP_FLEET_CALL_514D40              = 0xb5,
    OP_MERCHANT_PICK_NAME             = 0xb6,
    OP_WORLD_RESET                    = 0xb7,  /* handler 0x5434e0 */
    OP_SYNC_REQUEST_CHECK             = 0xb8,  /* handler 0x542f10 */
    OP_NETWORK_ERROR_DIALOG           = 0xbd,
    OP_MERCHANT_SET_SHIP_GROUP        = 0xbf,  /* handler 0x5436d0 */
    OP_NEW_GAME_FINISH                = 0xc0,  /* handler 0x543810 */
    OP_SESSION_START                  = 0xc1,
    OP_SAVE_GAME                      = 0xc2,
    OP_SESSION_SEND_LOBBY             = 0xc3,
    OP_WORLD_ADVANCE                  = 0xc4,
    OP_SESSION_PLAYER_LOADED          = 0xc5,
    OP_SESSION_RUN                    = 0xc6,
    OP_SESSION_PLAYER_LEFT            = 0xc7,
    OP_SPEED_SET                      = 0xc8,
    OP_SPEED_STEP                     = 0xc9,
    OP_SIMULATION_STOP                = 0xca,
    OP_CAMPAIGN_SET_ENTRY             = 0xcb,
    OP_CAMPAIGN_SET_TEXT              = 0xcc,
    OP_CHAT_TEXT                      = 0xcd,
    OP_SESSION_REFUSED                = 0xd0,
    OP_PING                           = 0xd1,
    OP_PONG                           = 0xd2,
    OP_DEBUG_TEXT                     = 0xd3,
    OP_SYNC_CHECK                     = 0xd4,
} op_code_t;

/* Codes of letters and chronicle entries (chronicle_rec_t.code). Names that end in a letter or a number: text not matched yet */
/* BRIEFSINN_* is the program's own name of the letter (pointer table 0x6947f8, index = code 0..132; codes without a constant
   here keep theirs in that table). The names of 118 and 119 look swapped against their senders. */
typedef enum letter_code_t {
    CHRON_ROUTE_TRADE                 = 7,  /* BRIEFSINN_MELDUNG_AUTOHANDEL; sent by 0x4d5200 */
    CHRON_HARVEST_A                   = 8,  /* BRIEFSINN_MISSERNTE_PL; sent by 0x4e2824 */
    CHRON_HARVEST_B                   = 9,  /* BRIEFSINN_MISSERNTE_CH; sent by 0x4e2824 */
    CHRON_TRIAL_CRIME_5_8             = 10,  /* BRIEFSINN_ANKLAGE_TEXT; sent by 0x4e5b84 */
    CHRON_HANSE_DAY_RESULT            = 11,  /* BRIEFSINN_HANSETAG; sent by 0x4dc1f0 */
    CHRON_GUILD_JOINED                = 12,  /* BRIEFSINN_JOINGILDE; sent by 0x4f8560 */
    CHRON_DEBT_REMINDER               = 18,  /* BRIEFSINN_SCHULDENREPAY; sent by 0x4db4e0 */
    CHRON_DEBT_COLLECTED              = 19,  /* BRIEFSINN_PFAENDUNG; sent by 0x4f6570 */
    CHRON_TRAVELLER_START             = 23,  /* BRIEFSINN_REISENDER_START; sent by 0x53c840 */
    CHRON_TRAVELLER_STOP              = 24,  /* BRIEFSINN_REISENDER_STOP; sent by 0x4e63e4 */
    CHRON_TRIAL                       = 25,  /* BRIEFSINN_ANKLAGE_INFO; sent by 0x4e5b84 */
    CHRON_CONTRACT_TAKEN              = 26,  /* BRIEFSINN_LIEFERUNG; sent by 0x53a620 */
    CHRON_SHIP_LOST                   = 27,  /* BRIEFSINN_SCHIFFSINKT; sent by 0x519d90 */
    CHRON_AGREEMENT_A                 = 30,  /* BRIEFSINN_SPIELERANGEBOTVON; sent by 0x5338a0 */
    CHRON_AGREEMENT_B                 = 31,  /* BRIEFSINN_SPIELERANGEBOTAN; sent by 0x5338a0 */
    CHRON_MARRIAGE_OFFER              = 33,  /* BRIEFSINN_WERBER_1STBRIEF; sent by 0x4e8234 */
    CHRON_MARRIAGE_CANDIDATE          = 34,  /* BRIEFSINN_WERBER_2NDBRIEF; sent by 0x4e8684 */
    CHRON_WEDDING                     = 35,  /* BRIEFSINN_HEIRAT; sent by 0x4e7c74 */
    CHRON_FEAST                       = 36,  /* BRIEFSINN_FEIER; sent by 0x4e23a4 */
    CHRON_DOWRY                       = 37,  /* BRIEFSINN_MITGIFT; sent by 0x4e7c74 */
    CHRON_LOAN_REPAID                 = 38,  /* BRIEFSINN_RUECKZAHLUNG; sent by 0x4db4e0 */
    CHRON_DIVIDEND_RECEIVED           = 39,  /* BRIEFSINN_DIVIDENDE; sent by 0x4e8804 */
    CHRON_DIVIDEND_UNPAID             = 40,  /* BRIEFSINN_DIVIDENDENIX; sent by 0x4e8804 */
    CHRON_AUCTION_NOTICE              = 46,  /* BRIEFSINN_VERSTEIGERT_NO; sent by 0x4e2cd4 */
    CHRON_CONVOY_FREIGHT_A            = 49,  /* BRIEFSINN_KONVOI_PRAEMIE; sent by 0x50a580 */
    CHRON_CONVOY_FREIGHT_B            = 50,  /* BRIEFSINN_KONVOI_BEZAHLT; sent by 0x50a580 */
    CHRON_PIRATE_FLEET_REPORT         = 61,  /* BRIEFSINN_MISSION_AMTLICH; sent by 0x4f3af0 */
    CHRON_PIRATE_ATTACK               = 65,  /* BRIEFSINN_PIRATENJAGD; sent by 0x4dfd44 */
    CHRON_PIRATE_REWARD               = 66,  /* BRIEFSINN_PIRATENJAGDEX; sent by 0x4dfd44 */
    CHRON_OFFICE_PLUNDERED            = 67,  /* BRIEFSINN_PLUENDERUNG; sent by 0x4dfd44 */
    CHRON_HANSE_MEASURE_CALL          = 72,  /* BRIEFSINN_BOYKOTTBEFEHL; sent by 0x4e09d4 */
    CHRON_TRIAL_VERDICT               = 75,  /* BRIEFSINN_URTEIL; sent by 0x4e5b84 */
    CHRON_HANSE_MEASURE_NO_SHOW       = 76,  /* BRIEFSINN_BOYKOTTVERGESSEN; sent by 0x4e09d4 */
    CHRON_CAPTAIN_78                  = 78,  /* BRIEFSINN_KAPITAEN_KEININERESSE; sent by 0x4ddf40 */
    CHRON_CAPTAIN_79                  = 79,  /* BRIEFSINN_KAPITAEN_ZUBILLIG; sent by 0x4ddf40 */
    CHRON_CAPTAIN_80                  = 80,  /* BRIEFSINN_KAPITAEN_KUENDIGUNG; sent by 0x4ddf40 */
    CHRON_CAPTAIN_81                  = 81,  /* BRIEFSINN_KAPITAEN_BEWERBUNG; sent by 0x4ddf40 */
    CHRON_PLAGUE                      = 88,  /* BRIEFSINN_PEST; sent by 0x4e9094 */
    CHRON_FIRE                        = 89,  /* BRIEFSINN_FEUER; sent by 0x4e9564 */
    CHRON_CONTRACT_FULFILLED          = 90,  /* BRIEFSINN_LIEFERUNG_OK; sent by 0x4e6744 */
    CHRON_CONTRACT_PARTIAL            = 91,  /* BRIEFSINN_LIEFERUNG_KO; sent by 0x4e6744 */
    CHRON_RANK_A                      = 94,  /* BRIEFSINN_KEINAUFSTIEG_A; sent by 0x4f7510 */
    CHRON_RANK_B                      = 95,  /* BRIEFSINN_KEINAUFSTIEG_B; sent by 0x4f7510 */
    CHRON_DIVIDEND_PAID               = 98,  /* BRIEFSINN_ZAHLEDIVIDENDE; sent by 0x4e8804 */
    CHRON_EXPEDITION                  = 99,  /* BRIEFSINN_EXPEDITIONSHANDEL; sent by 0x4e6a54 */
    CHRON_LAND_TRANSPORT_A            = 102,  /* BRIEFSINN_WAGEN_ANGEKOMMEN; sent by 0x4e38b4 */
    CHRON_LAND_TRANSPORT_B            = 103,  /* BRIEFSINN_WAGEN_UMKEHR; sent by 0x4e38b4 */
    CHRON_LAND_TRANSPORT_C            = 104,  /* BRIEFSINN_WAGEN_UEBERFALLEN; sent by 0x4e38b4 */
    CHRON_LAND_TRANSPORT_D            = 105,  /* BRIEFSINN_WAGEN_AUFGELOEST; sent by 0x4e38b4 */
    CHRON_EXTRA_TAX                   = 108,  /* BRIEFSINN_SONDERSTEUER; sent by 0x4eab94 */
    CHRON_ALDERMAN_CANDIDATE          = 109,  /* BRIEFSINN_ELDERMANNANWAERTER; sent by 0x4f75f0 */
    CHRON_PIRATE_NEST_POSITION        = 110,  /* BRIEFSINN_PIRATENNESTPOS; sent by 0x4ebf54 */
    CHRON_MISSION_DONE                = 111,  /* BRIEFSINN_AUFGABEFERTIG; sent by 0x4ec354 */
    CHRON_MISSION_FAILED              = 112,  /* BRIEFSINN_AUFGABEIST_KO; sent by 0x4eafe4 */
    CHRON_OFFICE_ROBBED               = 115,  /* BRIEFSINN_KONTORBEKLAUT; sent by 0x4ec934 */
    CHRON_OFFICE_OVERFULL             = 117,  /* BRIEFSINN_LAGERFEUER; sent by 0x500c30 */
    CHRON_BUILDING_AUCTION_A          = 118,  /* BRIEFSINN_HANSETAG_GRUND; sent by 0x4e2cd4 */
    CHRON_TOWN_EVENT                  = 119,  /* BRIEFSINN_HAUSVERSTEIGERT; sent by 0x4ea594 */
    CHRON_HANSE_DAY_CALLED            = 120,  /* BRIEFSINN_HANSETAG_ANKUENDIGUNG; sent by 0x4ea594 */
    CHRON_LOAN_DUE                    = 121,  /* BRIEFSINN_KREDIT_PFAENDEN; sent by 0x4db4e0 */
    CHRON_MONUMENT                    = 123,  /* BRIEFSINN_DENKMAL; sent by 0x4ecb14 */
    CHRON_BUILDING_AUCTION_B          = 125,  /* BRIEFSINN_HAUSERSTEIGERT_ID; sent by 0x4e2cd4 */
    CHRON_BUILDING_AUCTION_C          = 126,  /* BRIEFSINN_HAUSVERSTEIGERT_NO; sent by 0x4e2cd4 */
    CHRON_BUILDING_AUCTION_D          = 127,  /* BRIEFSINN_HAUSERSTEIGERT; sent by 0x4e2cd4 */
    CHRON_MISSION_OVERLAND            = 128,  /* BRIEFSINN_LANDHANDEL; sent by 0x4ebf54 */
    CHRON_HULK_ALLOWED                = 129,  /* BRIEFSINN_HOLKERLAUBT; sent by 0x4e2144 */
    CHRON_PIRATE_NEST_INFO            = 132,  /* BRIEFSINN_PIRATENNESTINFO; sent by 0x4ebf54 */
    CHRON_OFFICE_ALLOWED              = 130,  /* BRIEFSINN_KONTORERLAUBT; sent by 0x4f75f0 */
} letter_code_t;

typedef struct point16_t { int16_t x; int16_t y; } point16_t;
typedef struct rect_t { int32_t left; int32_t top; int32_t right; int32_t bottom; } rect_t;  /* Win32 RECT */

/* A 16.16 number; the engine reads the dword and the whole part alone */
typedef union fixed16_t {
    int32_t v;
    struct { uint16_t frac; int16_t whole; } p;
} fixed16_t;

/* MFC CPtrList */
typedef struct ptr_list_t {
    void *vtbl;
    void *head;
    void *tail;
    int32_t count;
    void *free;
    void *blocks;
    int32_t block_size;
} ptr_list_t;

/* ---- records ---- */
struct agreement_t;
struct anim2d_t;
struct anim_player_t;
struct battle_mgr_t;
struct battle_mover_t;
struct battle_pair_list_t;
struct battle_pair_t;
struct battle_shot_t;
struct battle_t;
struct battle_town_t;
struct battle_town_unit_t;
struct battle_unit_t;
struct building_t;
struct business_t;
struct captain_t;
struct chronicle_rec_t;
struct chronicle_t;
struct church_t;
struct connection_t;
struct convoy_t;
struct creature_ship_t;
struct creature_t;
struct creature_table_t;
struct creature_template_t;
struct effect_t;
struct expedition_town_t;
struct facility_t;
struct fighter_t;
struct fleet_t;
struct frame_set_t;
struct game_world_t;
struct known_towns_t;
struct loan_slot_t;
struct map_site_t;
struct merchant_t;
struct merchant_town_rep_t;
struct motion2d_t;
struct names_t;
struct nav_t;
struct notice_t;
struct office_t;
struct op_block_t;
struct overland_delivery_t;
struct overlay_anim_t;
struct presence_t;
struct price_model_t;
struct prince_agreement_t;
struct route_stop_t;
struct route_t;
struct routes_t;
struct sched_t;
struct scroll_buffer_t;
struct session_t;
struct ship_t;
struct ship_view_t;
struct ships_t;
struct siege_t;
struct siege_tower_t;
struct sprite_def_t;
struct sprite_site_t;
struct sprite_t;
struct stat_entry_t;
struct stat_merchant_t;
struct stats_t;
struct storage_t;
struct storm_t;
struct texture_cache_t;
struct texture_entry_t;
struct tile_table_t;
struct town_map_t;
struct town_node_t;
struct town_side_t;
struct town_t;
struct town_view_t;
struct ui_child_t;
struct ui_dialog_bg_t;
struct ui_menu_base_t;
struct ui_parchment_t;
struct ui_screen_list_t;
struct ui_screen_t;
struct ui_table_t;
struct ui_viper_button_t;
struct unit_set_t;
struct view_t;

/* ---- payloads of the scheduler records, one struct per type ---- */
/* SCHED_IMMIGRANTS (0) */
typedef struct sched_immigrants_t {
    uint32_t next_due;                      /* +0x0 */
    uint32_t people;                        /* +0x4 */
    uint8_t town;                           /* +0x8 */
    uint8_t gap_9[7];
} sched_immigrants_t;

/* SCHED_DEBT (1) */
typedef struct sched_debt_t {
    uint32_t amount;                        /* +0x0 */
    uint32_t taken_tick;                    /* +0x4 */
    uint8_t lender;                         /* +0x8 */
    uint8_t borrower;                       /* +0x9 */
    uint8_t interest_or_reminder;           /* +0xa */
    uint8_t weeks;                          /* +0xb */
    uint8_t town;                           /* +0xc */
    uint8_t letter_a;                       /* +0xd */
    uint8_t gap_e[1];
    uint8_t letter_b;                       /* +0xf */
} sched_debt_t;

/* SCHED_ELECTION (2) */
typedef struct sched_election_t {
    uint16_t day_of_year;                   /* +0x0 */
    uint8_t gap_2[4];
    uint8_t town;                           /* +0x6 */
    uint8_t day;                            /* +0x7 */
    uint8_t month;                          /* +0x8 */
    uint8_t gap_9[7];
} sched_election_t;

/* SCHED_WORLD10 (3) */
typedef struct sched_world10_t {
    uint32_t counter;                       /* +0x0 0..2 */
    uint8_t gap_4[12];
} sched_world10_t;

/* SCHED_MERCHANT_TURN (4) */
typedef struct sched_merchant_turn_t {
    uint16_t merchant;                      /* +0x0 */
    uint8_t gap_2[14];
} sched_merchant_turn_t;

/* SCHED_TRIAL (5) */
typedef struct sched_trial_t {
    uint8_t accused;                        /* +0x0 */
    uint8_t crime_town;                     /* +0x1 */
    uint8_t victim;                         /* +0x2 */
    uint8_t court_town;                     /* +0x3 */
    uint32_t origin_due;                    /* +0x4 */
    uint8_t crime;                          /* +0x8 */
    uint8_t stage;                          /* +0x9 */
    uint16_t roll_a;                        /* +0xa */
    uint16_t roll_b;                        /* +0xc */
    uint16_t amount;                        /* +0xe */
} sched_trial_t;

/* SCHED_FEAST (7) */
typedef struct sched_feast_t {
    uint32_t host;                          /* +0x0 */
    uint32_t town;                          /* +0x4 */
    uint32_t invitation;                    /* +0x8 */
    uint8_t gap_c[4];
} sched_feast_t;

/* SCHED_PIRATES (8) */
typedef struct sched_pirates_t {
    uint32_t town_cursor;                   /* +0x0 */
    uint32_t town_step;                     /* +0x4 */
    uint32_t captain_cursor;                /* +0x8 */
    uint32_t captain_step;                  /* +0xc */
} sched_pirates_t;

/* SCHED_HARVEST (9) */
typedef struct sched_harvest_t {
    uint32_t stage;                         /* +0x0 */
    uint8_t gap_4[4];
    uint8_t town;                           /* +0x8 */
    uint8_t gap_9[3];
    uint8_t kind;                           /* +0xc 0 / 1 */
    uint8_t gap_d[3];
} sched_harvest_t;

/* SCHED_SHIP_AUCTION (10) */
typedef struct sched_ship_auction_t {
    uint16_t lot0;                          /* +0x0 */
    uint16_t lot1;                          /* +0x2 */
    uint16_t lot2;                          /* +0x4 */
    uint16_t price;                         /* +0x6 */
    uint16_t step;                          /* +0x8 */
    uint16_t rounds;                        /* +0xa */
    uint8_t phase;                          /* +0xc */
    uint8_t town;                           /* +0xd */
    uint8_t invited;                        /* +0xe */
    uint8_t leader;                         /* +0xf */
} sched_ship_auction_t;

/* SCHED_NEW_SHIP (11) */
typedef struct sched_new_ship_t {
    uint16_t merchant;                      /* +0x0 */
    uint8_t kind;                           /* +0x2 */
    uint8_t gap_3[1];
    uint32_t town_mask;                     /* +0x4 */
    int16_t tries;                          /* +0x8 */
    uint16_t period;                        /* +0xa */
    uint8_t gap_c[4];
} sched_new_ship_t;

/* SCHED_LAND_TRANSPORT (12) */
typedef struct sched_land_transport_t {
    uint8_t from_town;                      /* +0x0 */
    uint8_t to_town;                        /* +0x1 */
    uint8_t merchant;                       /* +0x2 */
    uint8_t f_3;                            /* +0x3 */
    uint8_t gap_4[4];
    uint16_t f_8;                           /* +0x8 */
    uint16_t amount;                        /* +0xa */
    uint8_t good;                           /* +0xc */
    uint8_t stage;                          /* +0xd */
    uint8_t f_e;                            /* +0xe */
    uint8_t gap_f[1];
} sched_land_transport_t;

/* SCHED_SEASON (13) */
typedef struct sched_season_t {
    uint32_t day_counter;                   /* +0x0 */
    uint8_t gap_4[12];
} sched_season_t;

/* SCHED_GAME_GOAL (14) */
typedef struct sched_game_goal_t {
    uint16_t f_0;                           /* +0x0 */
    uint16_t goal;                          /* +0x2 0..12 years limit, 16..18 company value */
    uint8_t gap_4[12];
} sched_game_goal_t;

/* SCHED_RAID (15) */
typedef struct sched_raid_t {
    uint16_t strength;                      /* +0x0 & 0x3ff */
    uint8_t client;                         /* +0x2 */
    uint8_t town;                           /* +0x3 */
    uint8_t target;                         /* +0x4 */
    uint8_t gap_5[11];
} sched_raid_t;

/* SCHED_TRAVELLER (16) */
typedef struct sched_traveller_t {
    uint16_t ship;                          /* +0x0 */
    uint8_t code;                           /* +0x2 */
    uint8_t dest_town;                      /* +0x3 */
    uint16_t pay;                           /* +0x4 */
    uint8_t gap_6[2];
    uint32_t deadline;                      /* +0x8 */
    uint8_t gap_c[4];
} sched_traveller_t;

/* SCHED_CONTRACT (17) */
typedef struct sched_contract_t {
    uint8_t town;                           /* +0x0 */
    uint8_t good;                           /* +0x1 */
    uint8_t broker_first_name;              /* +0x2 */
    uint8_t broker_surname;                 /* +0x3 */
    uint32_t deadline;                      /* +0x4 */
    uint16_t loads_left;                    /* +0x8 */
    uint16_t loads_total;                   /* +0xa */
    uint16_t price;                         /* +0xc */
    uint8_t taker;                          /* +0xe */
    uint8_t kind;                           /* +0xf 0 price guarantee, 1 bonus */
} sched_contract_t;

/* SCHED_EXPEDITION (18) */
typedef struct sched_expedition_t {
    uint16_t convoy;                        /* +0x0 */
    uint16_t destination;                   /* +0x2 0xffff none */
    uint32_t f_4;                           /* +0x4 */
    uint8_t gap_8[8];
} sched_expedition_t;

/* SCHED_AGREEMENT (19) */
typedef struct sched_agreement_t {
    uint32_t key;                           /* +0x0 */
    uint8_t gap_4[4];
    uint32_t merchant_a;                    /* +0x8 */
    uint32_t merchant_b;                    /* +0xc */
} sched_agreement_t;

/* SCHED_REMINDER (20) */
typedef struct sched_reminder_t {
    uint32_t last_tick;                     /* +0x0 */
    uint16_t merchant;                      /* +0x4 */
    uint8_t gap_6[10];
} sched_reminder_t;

/* SCHED_WEDDING (21) */
typedef struct sched_wedding_t {
    uint32_t f_0;                           /* +0x0 */
    uint32_t spouse_age_days;               /* +0x4 */
    uint8_t spouse_a;                       /* +0x8 */
    uint8_t spouse_b;                       /* +0x9 */
    uint8_t spouse_town;                    /* +0xa */
    uint8_t dowry_ships;                    /* +0xb */
    uint8_t f_c;                            /* +0xc */
    uint8_t merchant;                       /* +0xd */
    uint8_t gap_e[2];
} sched_wedding_t;

/* SCHED_BRIDE_LETTER (23) */
typedef struct sched_bride_letter_t {
    uint8_t gap_0[4];
    uint16_t roll_a;                        /* +0x4 */
    uint16_t roll_first_name;               /* +0x6 */
    uint16_t roll_surname;                  /* +0x8 */
    uint8_t roll_town;                      /* +0xa */
    uint8_t merchant;                       /* +0xb */
    uint8_t letter_town;                    /* +0xc */
    uint8_t letter_a;                       /* +0xd */
    uint8_t letter_b;                       /* +0xe */
    uint8_t gap_f[1];
} sched_bride_letter_t;

/* SCHED_SHARE_DIVIDEND (24) */
typedef struct sched_share_dividend_t {
    uint32_t f_0;                           /* +0x0 */
    int32_t last_company_value;             /* +0x4 */
    uint8_t company;                        /* +0x8 Merchant whose company the share is in; he pays */
    uint8_t holder;                         /* +0x9 Merchant who holds the share, 0xff the market */
    uint8_t percent;                        /* +0xa Size of the share; a dividend pays growth * percent / 400 */
    uint8_t percent_listed;                 /* +0xb Part offered for sale */
    uint8_t gap_c[4];
} sched_share_dividend_t;

/* SCHED_LOAN_OFFERS (25) */
typedef struct sched_loan_offers_t {
    uint8_t town_cursor;                    /* +0x0 */
    uint8_t gap_1[15];
} sched_loan_offers_t;

/* SCHED_MISSION_SCRIPT (27) */
typedef struct sched_mission_script_t {
    void *script;                           /* +0x0 */
    void *variables;                        /* +0x4 i32 array */
    uint16_t script_id;                     /* +0x8 */
    uint16_t variable_count;                /* +0xa */
    uint16_t pc;                            /* +0xc */
    uint8_t gap_e[2];
} sched_mission_script_t;

/* SCHED_PLAGUE (28) */
typedef struct sched_plague_t {
    uint8_t steps[4];                       /* +0x0 */
    uint32_t end_tick;                      /* +0x4 */
    uint16_t deaths_today;                  /* +0x8 */
    uint16_t quota;                         /* +0xa */
    uint8_t gap_c[2];
    uint8_t town;                           /* +0xe */
    uint8_t gap_f[1];
} sched_plague_t;

/* SCHED_FIRE (29) */
typedef struct sched_fire_t {
    uint8_t gap_0[2];
    uint8_t f_2;                            /* +0x2 */
    uint8_t f_3;                            /* +0x3 */
    uint8_t gap_4[4];
    uint8_t x;                              /* +0x8 */
    uint8_t y;                              /* +0x9 */
    uint8_t town;                           /* +0xa */
    uint8_t gap_b[5];
} sched_fire_t;

/* SCHED_TOWN_OFFENCE (30) */
typedef struct sched_town_offence_t {
    uint32_t deadline_a;                    /* +0x0 */
    uint32_t deadline_b;                    /* +0x4 */
    uint8_t stage;                          /* +0x8 */
    uint8_t town;                           /* +0x9 */
    uint16_t ship_token;                    /* +0xa */
    int8_t countdown;                       /* +0xc */
    uint8_t count;                          /* +0xd */
    uint8_t ship_or_merchant;               /* +0xe */
    uint8_t level;                          /* +0xf */
} sched_town_offence_t;

/* SCHED_TOWN_OFFENCE_START (31) */
typedef struct sched_town_offence_start_t {
    uint8_t towns[8];                       /* +0x0 */
    uint8_t flags[8];                       /* +0x8 */
} sched_town_offence_start_t;

/* SCHED_DIET (32) */
typedef struct sched_diet_t {
    uint8_t candidate[4];                   /* +0x0 */
    uint8_t votes_a[4];                     /* +0x4 */
    uint8_t votes_b[4];                     /* +0x8 */
    uint8_t voters;                         /* +0xc */
    uint8_t undecided;                      /* +0xd */
    uint8_t seats;                          /* +0xe */
    uint8_t town;                           /* +0xf */
} sched_diet_t;

/* SCHED_HANSE_DAY (33) */
typedef struct sched_hanse_day_t {
    uint8_t kind;                           /* +0x0 */
    uint8_t offender;                       /* +0x1 */
    uint8_t f_2;                            /* +0x2 */
    uint8_t f_3;                            /* +0x3 */
    uint8_t gap_4[2];
    uint8_t f_6;                            /* +0x6 */
    uint8_t seats;                          /* +0x7 */
    uint8_t f_8;                            /* +0x8 */
    uint8_t f_9;                            /* +0x9 */
    uint8_t yes;                            /* +0xa */
    uint8_t no;                             /* +0xb */
    uint8_t f_c;                            /* +0xc */
    uint8_t f_d;                            /* +0xd */
    uint8_t voters;                         /* +0xe */
    uint8_t gap_f[1];
} sched_hanse_day_t;

/* SCHED_BOYCOTT (35) */
typedef struct sched_boycott_t {
    uint8_t slots[4];                       /* +0x0 */
    uint8_t f_4;                            /* +0x4 */
    uint8_t gap_5[7];
    uint8_t town;                           /* +0xc */
    uint8_t phase;                          /* +0xd */
    uint16_t convoy;                        /* +0xe */
} sched_boycott_t;

/* SCHED_BLOCKADE (36) */
typedef struct sched_blockade_t {
    uint8_t slots[4];                       /* +0x0 */
    uint8_t gap_4[8];
    uint8_t town;                           /* +0xc */
    uint8_t phase;                          /* +0xd */
    uint16_t convoy;                        /* +0xe */
} sched_blockade_t;

/* SCHED_TOWER_FIRE (37) */
typedef struct sched_tower_fire_t {
    uint16_t building;                      /* +0x0 */
    int16_t progress;                       /* +0x2 */
    uint16_t row;                           /* +0x4 */
    uint16_t column;                        /* +0x6 */
    uint8_t town;                           /* +0x8 254 - n = hideout n */
    uint8_t first_call;                     /* +0x9 */
    uint8_t gap_a[6];
} sched_tower_fire_t;

/* SCHED_SIEGE_FIRE (38) */
typedef struct sched_siege_fire_t {
    uint16_t building;                      /* +0x0 */
    int16_t progress;                       /* +0x2 */
    uint16_t row;                           /* +0x4 */
    uint16_t column;                        /* +0x6 */
    uint8_t town;                           /* +0x8 */
    uint8_t first_call;                     /* +0x9 */
    uint8_t gap_a[6];
} sched_siege_fire_t;

/* SCHED_CAPTAIN_LEAVES (39) */
typedef struct sched_captain_leaves_t {
    uint32_t ship;                          /* +0x0 */
    uint32_t captain;                       /* +0x4 */
    uint8_t gap_8[8];
} sched_captain_leaves_t;

/* SCHED_CAPTAIN_DEMAND (40) */
typedef struct sched_captain_demand_t {
    uint32_t ship;                          /* +0x0 */
    uint32_t captain;                       /* +0x4 */
    uint32_t f_8;                           /* +0x8 */
    uint32_t merchant;                      /* +0xc */
} sched_captain_demand_t;

/* SCHED_CAPTAIN_TAVERN (41) */
typedef struct sched_captain_tavern_t {
    uint32_t town;                          /* +0x0 */
    uint32_t captain;                       /* +0x4 */
    uint32_t owned;                         /* +0x8 */
    uint8_t gap_c[4];
} sched_captain_tavern_t;

/* SCHED_AI_BUILD (44) */
typedef struct sched_ai_build_t {
    uint32_t human_size;                    /* +0x0 */
    uint32_t period;                        /* +0x4 */
    uint32_t last_rescale;                  /* +0x8 */
    uint8_t gap_c[4];
} sched_ai_build_t;

/* SCHED_AUTO_BID (45) */
typedef struct sched_auto_bid_t {
    uint32_t limit;                         /* +0x0 */
    uint16_t auction;                       /* +0x4 */
    uint16_t lot;                           /* +0x6 */
    uint8_t bidder;                         /* +0x8 */
    uint8_t town;                           /* +0x9 */
    uint8_t gap_a[6];
} sched_auto_bid_t;

/* SCHED_COUNCIL_VOTE (46) */
typedef struct sched_council_vote_t {
    uint32_t sum;                           /* +0x0 */
    uint8_t town;                           /* +0x4 */
    uint8_t measure;                        /* +0x5 */
    int8_t pool_a;                          /* +0x6 */
    int8_t pool_b;                          /* +0x7 */
    uint8_t yes;                            /* +0x8 */
    uint8_t no;                             /* +0x9 */
    uint8_t f_a;                            /* +0xa */
    uint8_t voters;                         /* +0xb */
    uint8_t level;                          /* +0xc */
    uint8_t flag;                           /* +0xd */
    uint8_t proposer;                       /* +0xe */
    uint8_t gap_f[1];
} sched_council_vote_t;

/* SCHED_TOWN_GROWTH (47) */
typedef struct sched_town_growth_t {
    uint32_t f_0;                           /* +0x0 */
    uint32_t town;                          /* +0x4 */
    uint32_t flags;                         /* +0x8 1, 0x80, 0x100 */
    uint8_t gap_c[4];
} sched_town_growth_t;

/* SCHED_TOWN_EVENT (48) */
typedef struct sched_town_event_t {
    uint32_t event_tick;                    /* +0x0 */
    uint8_t advice;                         /* +0x4 */
    uint8_t gap_5[5];
    uint8_t offender;                       /* +0xa */
    uint8_t kind;                           /* +0xb */
    uint8_t arg_a;                          /* +0xc */
    uint8_t arg_b;                          /* +0xd */
    uint8_t gap_e[2];
} sched_town_event_t;

/* SCHED_EXTRA_TAX (49) */
typedef struct sched_extra_tax_t {
    uint32_t tax;                           /* +0x0 */
    uint8_t town;                           /* +0x4 */
    uint8_t gap_5[11];
} sched_extra_tax_t;

/* SCHED_ALDERMAN_MISSION (50) */
typedef struct sched_alderman_mission_t {
    uint32_t deadline;                      /* +0x0 */
    uint8_t kind;                           /* +0x4 */
    uint8_t taker;                          /* +0x5 */
    uint8_t age;                            /* +0x6 */
    uint8_t set_up;                         /* +0x7 */
    uint8_t arg_a;                          /* +0x8 u16 ship for kind 2 */
    uint8_t arg_b;                          /* +0x9 */
    uint8_t arg_c;                          /* +0xa */
    uint8_t f_b;                            /* +0xb */
    uint16_t f_c;                           /* +0xc */
    uint8_t f_e;                            /* +0xe */
    uint8_t gap_f[1];
} sched_alderman_mission_t;

/* SCHED_BURGLARY (51) */
typedef struct sched_burglary_t {
    uint8_t goods[3];                       /* +0x0 */
    uint8_t gap_3[3];
    uint8_t merchant;                       /* +0x6 */
    uint8_t town;                           /* +0x7 */
    uint8_t gap_8[8];
} sched_burglary_t;

/* SCHED_PIRATE_FLEET (52) */
typedef struct sched_pirate_fleet_t {
    void *reports;                          /* +0x0 */
    uint8_t f_4;                            /* +0x4 */
    uint8_t gap_5[1];
    uint8_t captain_a;                      /* +0x6 */
    uint8_t captain_b;                      /* +0x7 */
    uint8_t gap_8[4];
    uint8_t f_c;                            /* +0xc */
    uint8_t phase;                          /* +0xd */
    uint16_t convoy;                        /* +0xe */
} sched_pirate_fleet_t;

/* SCHED_PORT_REOPEN (53) */
typedef struct sched_port_reopen_t {
    uint32_t town;                          /* +0x0 */
    uint8_t gap_4[12];
} sched_port_reopen_t;

/* SCHED_BUILDING_AUCTION (54) */
typedef struct sched_building_auction_t {
    uint16_t lot0;                          /* +0x0 */
    uint16_t lot1;                          /* +0x2 */
    uint16_t lot2;                          /* +0x4 */
    uint16_t price;                         /* +0x6 */
    uint16_t step;                          /* +0x8 */
    uint16_t rounds;                        /* +0xa */
    uint8_t phase;                          /* +0xc */
    uint8_t town;                           /* +0xd */
    uint8_t invited;                        /* +0xe */
    uint8_t leader;                         /* +0xf */
} sched_building_auction_t;

/* SCHED_JAIL_END (55) */
typedef struct sched_jail_end_t {
    uint32_t town;                          /* +0x0 */
    uint32_t merchant;                      /* +0x4 */
    uint8_t gap_8[8];
} sched_jail_end_t;

/* SCHED_MONUMENT (56) */
typedef struct sched_monument_t {
    uint8_t town;                           /* +0x0 */
    uint8_t merchant;                       /* +0x1 */
    uint8_t gap_2[14];
} sched_monument_t;

/* SCHED_WALL_EXTENSION (57) */
typedef struct sched_wall_extension_t {
    uint8_t town;                           /* +0x0 */
    uint8_t gap_1[15];
} sched_wall_extension_t;

typedef union sched_data_t {
    uint8_t bytes[16];
    uint32_t dwords[4];
    sched_immigrants_t immigrants;
    sched_debt_t debt;
    sched_election_t election;
    sched_world10_t world10;
    sched_merchant_turn_t merchant_turn;
    sched_trial_t trial;
    sched_feast_t feast;
    sched_pirates_t pirates;
    sched_harvest_t harvest;
    sched_ship_auction_t ship_auction;
    sched_new_ship_t ai_offer;
    sched_land_transport_t land_transport;
    sched_season_t season;
    sched_game_goal_t game_goal;
    sched_raid_t raid;
    sched_traveller_t traveller_passage;
    sched_contract_t contract;
    sched_expedition_t expedition;
    sched_agreement_t agreement;
    sched_reminder_t reminder;
    sched_wedding_t wedding;
    sched_bride_letter_t bride_letter;
    sched_share_dividend_t wealth_tax;
    sched_loan_offers_t loan_offers;
    sched_mission_script_t mission_script;
    sched_plague_t plague;
    sched_fire_t fire;
    sched_town_offence_t siege;
    sched_town_offence_start_t siege_start;
    sched_diet_t diet;
    sched_hanse_day_t hanse_day;
    sched_boycott_t boycott;
    sched_blockade_t blockade;
    sched_tower_fire_t tower_fire;
    sched_siege_fire_t siege_fire;
    sched_captain_leaves_t captain_leaves;
    sched_captain_demand_t captain_demand;
    sched_captain_tavern_t captain_tavern;
    sched_ai_build_t ai_build;
    sched_auto_bid_t auto_bid;
    sched_council_vote_t council_vote;
    sched_town_growth_t town_growth;
    sched_town_event_t town_event;
    sched_extra_tax_t extra_tax;
    sched_alderman_mission_t alderman_mission;
    sched_burglary_t burglary;
    sched_pirate_fleet_t pirate_fleet;
    sched_port_reopen_t port_reopen;
    sched_building_auction_t building_auction;
    sched_jail_end_t jail_end;
    sched_monument_t monument;
    sched_wall_extension_t wall_extension;
} sched_data_t;

/* A record of the scheduler: something that happens at a tick */
typedef struct sched_rec_t {
    uint32_t due;                           /* +0x0 Tick at which the record is handled */
    uint16_t next;                          /* +0x4 Next record of the due or free list */
    uint16_t type;                          /* +0x6 sched_type_t, 0xffff when free */
    sched_data_t data;                      /* +0x8 */
} sched_rec_t;

/* ---- payloads of the operations, one struct per code ---- */
/* OP_SHIP_MOVE (0x00) */
typedef struct op_ship_move_t {
    uint32_t ship;                          /* +0x0 */
    uint32_t town;                          /* +0x4 */
    uint32_t x;                             /* +0x8 */
    uint32_t y;                             /* +0xc */
} op_ship_move_t;

/* OP_SHIP_SELL_GOODS (0x01) */
typedef struct op_ship_sell_goods_t {
    int32_t amount;                         /* +0x0 */
    uint16_t good;                          /* +0x4 */
    uint16_t ship;                          /* +0x6 */
    uint16_t merchant;                      /* +0x8 */
    uint16_t town;                          /* +0xa */
    uint8_t gap_c[4];
} op_ship_sell_goods_t;

/* OP_SHIP_BUY_GOODS (0x02) */
typedef struct op_ship_buy_goods_t {
    int32_t amount;                         /* +0x0 */
    uint16_t good;                          /* +0x4 */
    uint16_t ship;                          /* +0x6 */
    uint16_t merchant;                      /* +0x8 */
    uint16_t town;                          /* +0xa */
    uint8_t gap_c[4];
} op_ship_buy_goods_t;

/* OP_SHIP_REPAIR (0x03) */
typedef struct op_ship_repair_t {
    uint32_t ship;                          /* +0x0 */
    uint8_t gap_4[12];
} op_ship_repair_t;

/* OP_SHIP_HIRE_CREW (0x04) */
typedef struct op_ship_hire_crew_t {
    uint32_t ship;                          /* +0x0 */
    uint32_t count;                         /* +0x4 */
    uint8_t gap_8[8];
} op_ship_hire_crew_t;

/* OP_SHIP_DISMISS_CREW (0x05) */
typedef struct op_ship_dismiss_crew_t {
    uint32_t ship;                          /* +0x0 */
    uint32_t count;                         /* +0x4 */
    uint8_t gap_8[8];
} op_ship_dismiss_crew_t;

/* OP_CAPTAIN_HIRE (0x06) */
typedef struct op_captain_hire_t {
    uint32_t person;                        /* +0x0 */
    uint32_t ship;                          /* +0x4 */
    uint32_t town;                          /* +0x8 */
    uint8_t gap_c[4];
} op_captain_hire_t;

/* OP_CAPTAIN_DISMISS (0x07) */
typedef struct op_captain_dismiss_t {
    uint32_t ship;                          /* +0x0 */
    uint8_t gap_4[12];
} op_captain_dismiss_t;

/* OP_SHIP_TRANSFER_GOODS (0x08) */
typedef struct op_ship_transfer_goods_t {
    int32_t amount;                         /* +0x0 */
    uint16_t ship;                          /* +0x4 */
    uint16_t good;                          /* +0x6 */
    uint16_t merchant;                      /* +0x8 */
    uint8_t direction;                      /* +0xa */
    uint8_t gap_b[5];
} op_ship_transfer_goods_t;

/* OP_SHIP_TRANSFER_WEAPONS (0x09) */
typedef struct op_ship_transfer_weapons_t {
    int32_t kind;                           /* +0x0 */
    uint32_t town_and_remove;               /* +0x4 */
    uint16_t ship;                          /* +0x8 */
    uint8_t gap_a[2];
    uint32_t count;                         /* +0xc */
} op_ship_transfer_weapons_t;

/* OP_SHIP_FREE (0x0a) */
typedef struct op_ship_free_t {
    uint32_t ship;                          /* +0x0 */
    uint32_t owner;                         /* +0x4 */
    uint8_t gap_8[8];
} op_ship_free_t;

/* OP_SHIP_EDIT_PATH (0x0b) */
typedef struct op_ship_edit_path_t {
    uint32_t ship;                          /* +0x0 */
    int32_t index;                          /* +0x4 */
    uint16_t x;                             /* +0x8 */
    uint8_t gap_a[2];
    uint16_t y;                             /* +0xc */
    uint8_t gap_e[2];
} op_ship_edit_path_t;

/* OP_SHIP_UPGRADE (0x0c) */
typedef struct op_ship_upgrade_t {
    uint32_t ship;                          /* +0x0 */
    uint32_t levels;                        /* +0x4 */
    uint8_t gap_8[8];
} op_ship_upgrade_t;

/* OP_SHIP_SET_ATTACK_MODE (0x0d) */
typedef struct op_ship_set_attack_mode_t {
    uint32_t ship;                          /* +0x0 */
    uint32_t on;                            /* +0x4 */
    uint8_t gap_8[8];
} op_ship_set_attack_mode_t;

/* OP_SHIP_CHASE (0x0e) */
typedef struct op_ship_chase_t {
    uint32_t ship;                          /* +0x0 */
    uint32_t target;                        /* +0x4 */
    uint8_t gap_8[8];
} op_ship_chase_t;

/* OP_SHIP_SWAP_CAPTAINS (0x0f) */
typedef struct op_ship_swap_captains_t {
    uint32_t ship;                          /* +0x0 */
    uint32_t other;                         /* +0x4 */
    uint8_t gap_8[8];
} op_ship_swap_captains_t;

/* OP_SHIP_MOVE_CREW (0x10) */
typedef struct op_ship_move_crew_t {
    uint32_t from;                          /* +0x0 */
    uint32_t to;                            /* +0x4 */
    uint32_t count;                         /* +0x8 */
    uint8_t gap_c[4];
} op_ship_move_crew_t;

/* OP_SHIP_MOVE_CUTLASSES (0x11) */
typedef struct op_ship_move_cutlasses_t {
    uint32_t from;                          /* +0x0 */
    uint32_t to;                            /* +0x4 */
    uint32_t count;                         /* +0x8 */
    uint8_t gap_c[4];
} op_ship_move_cutlasses_t;

/* OP_CAPTAIN_GAIN_SKILL (0x12) */
typedef struct op_captain_gain_skill_t {
    uint32_t ship;                          /* +0x0 */
    uint8_t skill0;                         /* +0x4 */
    uint8_t gap_5[3];
    uint8_t skill12;                        /* +0x8 */
    uint8_t gap_9[7];
} op_captain_gain_skill_t;

/* OP_CAPTAIN_EVENT_39 (0x13) */
typedef struct op_captain_event_39_t {
    uint32_t ship;                          /* +0x0 */
    uint32_t person;                        /* +0x4 */
    uint8_t gap_8[8];
} op_captain_event_39_t;

/* OP_CONVOY_FORM (0x15) */
typedef struct op_convoy_form_t {
    uint32_t ship;                          /* +0x0 */
    uint32_t mode;                          /* +0x4 */
    uint32_t arg;                           /* +0x8 */
    uint32_t town;                          /* +0xc */
} op_convoy_form_t;

/* OP_CONVOY_DISBAND (0x16) */
typedef struct op_convoy_disband_t {
    uint32_t convoy;                        /* +0x0 */
    uint8_t gap_4[12];
} op_convoy_disband_t;

/* OP_CONVOY_LEAVE (0x17) */
typedef struct op_convoy_leave_t {
    uint32_t ship;                          /* +0x0 */
    uint8_t gap_4[12];
} op_convoy_leave_t;

/* OP_CONVOY_JOIN (0x18) */
typedef struct op_convoy_join_t {
    uint32_t ship;                          /* +0x0 */
    uint32_t convoy;                        /* +0x4 */
    uint8_t gap_8[8];
} op_convoy_join_t;

/* OP_CONVOY_SELL_GOODS (0x19) */
typedef struct op_convoy_sell_goods_t {
    int32_t amount;                         /* +0x0 */
    uint16_t good;                          /* +0x4 */
    uint16_t convoy;                        /* +0x6 */
    uint16_t merchant;                      /* +0x8 */
    uint16_t town;                          /* +0xa */
    uint8_t gap_c[4];
} op_convoy_sell_goods_t;

/* OP_CONVOY_BUY_GOODS (0x1a) */
typedef struct op_convoy_buy_goods_t {
    int32_t amount;                         /* +0x0 */
    uint16_t good;                          /* +0x4 */
    uint16_t convoy;                        /* +0x6 */
    uint16_t merchant;                      /* +0x8 */
    uint16_t town;                          /* +0xa */
    uint8_t gap_c[4];
} op_convoy_buy_goods_t;

/* OP_CONVOY_TRANSFER_GOODS (0x1b) */
typedef struct op_convoy_transfer_goods_t {
    int32_t amount;                         /* +0x0 */
    uint16_t convoy;                        /* +0x4 */
    uint16_t good;                          /* +0x6 */
    uint16_t merchant;                      /* +0x8 */
    uint8_t direction;                      /* +0xa */
    uint8_t gap_b[5];
} op_convoy_transfer_goods_t;

/* OP_CONVOY_MOVE (0x1c) */
typedef struct op_convoy_move_t {
    uint16_t convoy;                        /* +0x0 */
    uint16_t min_delay;                     /* +0x2 */
    uint32_t town;                          /* +0x4 */
    uint32_t x;                             /* +0x8 */
    uint32_t y;                             /* +0xc */
} op_convoy_move_t;

/* OP_CONVOY_REPAIR (0x1d) */
typedef struct op_convoy_repair_t {
    uint32_t convoy;                        /* +0x0 */
    uint8_t gap_4[12];
} op_convoy_repair_t;

/* OP_EXPEDITION_START (0x1e) */
typedef struct op_expedition_start_t {
    int32_t gold;                           /* +0x0 */
    uint16_t convoy;                        /* +0x4 */
    uint16_t order;                         /* +0x6 */
    uint8_t gap_8[8];
} op_expedition_start_t;

/* OP_EXPEDITION_SET_TARGET (0x1f) */
typedef struct op_expedition_set_target_t {
    uint16_t convoy;                        /* +0x0 */
    uint16_t slot;                          /* +0x2 */
    uint16_t x;                             /* +0x4 */
    uint16_t y;                             /* +0x6 */
    uint8_t flags;                          /* +0x8 */
    uint8_t gap_9[7];
} op_expedition_set_target_t;

/* OP_CONVOY_DEPART (0x20) */
typedef struct op_convoy_depart_t {
    uint32_t convoy;                        /* +0x0 */
    uint32_t town;                          /* +0x4 */
    uint16_t delay_days;                    /* +0x8 */
    uint8_t gap_a[6];
} op_convoy_depart_t;

/* OP_TOWN_BUILD (0x21) */
typedef struct op_town_build_t {
    uint8_t merchant;                       /* +0x0 */
    uint8_t town;                           /* +0x1 */
    uint8_t row;                            /* +0x2 */
    uint8_t column;                         /* +0x3 */
    uint8_t building;                       /* +0x4 */
    uint8_t variant;                        /* +0x5 */
    uint8_t gap_6[10];
} op_town_build_t;

/* OP_TOWN_BUILD_RAW (0x22) */
typedef struct op_town_build_raw_t {
    uint8_t merchant;                       /* +0x0 */
    uint8_t town;                           /* +0x1 */
    uint8_t row;                            /* +0x2 */
    uint8_t column;                         /* +0x3 */
    uint8_t building;                       /* +0x4 */
    uint8_t variant;                        /* +0x5 */
    uint8_t gap_6[10];
} op_town_build_raw_t;

/* OP_TOWN_WALL_START (0x23) */
typedef struct op_town_wall_start_t {
    uint32_t ring;                          /* +0x0 */
    uint32_t town;                          /* +0x4 */
    uint8_t gap_8[8];
} op_town_wall_start_t;

/* OP_BUILDING_COMPLETE (0x24) */
typedef struct op_building_complete_t {
    uint32_t building;                      /* +0x0 */
    uint32_t town;                          /* +0x4 */
    uint32_t arg;                           /* +0x8 */
    uint8_t gap_c[4];
} op_building_complete_t;

/* OP_TOWN_BUILD_FACILITY (0x25) */
typedef struct op_town_build_facility_t {
    uint32_t town;                          /* +0x0 */
    uint32_t merchant;                      /* +0x4 */
    uint8_t gap_8[8];
} op_town_build_facility_t;

/* OP_BUILDING_DEMOLISH (0x26) */
typedef struct op_building_demolish_t {
    uint32_t town;                          /* +0x0 */
    uint32_t merchant;                      /* +0x4 */
    uint32_t row;                           /* +0x8 */
    uint32_t column;                        /* +0xc */
} op_building_demolish_t;

/* OP_TOWN_ADD_BUILDING_GOODS (0x27) */
typedef struct op_town_add_building_goods_t {
    int32_t town_and_flag;                  /* +0x0 */
    int32_t good19;                         /* +0x4 */
    int32_t good11;                         /* +0x8 */
    int32_t good12;                         /* +0xc */
} op_town_add_building_goods_t;

/* OP_BUILDING_AUCTION_AT (0x28) */
typedef struct op_building_auction_at_t {
    uint32_t town;                          /* +0x0 */
    uint32_t merchant;                      /* +0x4 */
    uint32_t row;                           /* +0x8 */
    uint32_t column;                        /* +0xc */
} op_building_auction_at_t;

/* OP_LOAN_TAKE (0x29) */
typedef struct op_loan_take_t {
    int32_t repayment;                      /* +0x0 */
    uint8_t interest;                       /* +0x4 */
    uint8_t extra0;                         /* +0x5 */
    uint8_t extra1;                         /* +0x6 */
    uint8_t extra2;                         /* +0x7 */
    uint16_t principal;                     /* +0x8 */
    uint8_t weeks;                          /* +0xa */
    uint8_t extra3;                         /* +0xb */
    uint8_t lender;                         /* +0xc */
    uint8_t borrower;                       /* +0xd */
    uint8_t town;                           /* +0xe */
    uint8_t slot_and_flags;                 /* +0xf */
} op_loan_take_t;

/* OP_LOAN_REPAY (0x2a) */
typedef struct op_loan_repay_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t record;                        /* +0x4 */
    uint8_t gap_8[8];
} op_loan_repay_t;

/* OP_SCHED_ANSWER_24 (0x2b) */
typedef struct op_sched_answer_24_t {
    uint8_t merchant0;                      /* +0x0 */
    uint8_t gap_1[1];
    uint8_t merchant1;                      /* +0x2 */
    uint8_t merchant2;                      /* +0x3 */
    uint8_t gap_4[12];
} op_sched_answer_24_t;

/* OP_SHIP_ORDER (0x2c) */
typedef struct op_ship_order_t {
    uint8_t kind;                           /* +0x0 */
    uint8_t gap_1[3];
    uint8_t merchant;                       /* +0x4 */
    uint8_t gap_5[3];
    uint32_t town;                          /* +0x8 */
    uint8_t arg;                            /* +0xc */
    uint8_t gap_d[3];
} op_ship_order_t;

/* OP_SHIP_RENAME (0x2d) */
typedef struct op_ship_rename_t {
    char name[12];                          /* +0x0 */
    uint32_t ship;                          /* +0xc */
} op_ship_rename_t;

/* OP_SHIP_RENAME_APPEND (0x2e) */
typedef struct op_ship_rename_append_t {
    char name[12];                          /* +0x0 */
    uint32_t ship;                          /* +0xc */
} op_ship_rename_append_t;

/* OP_SHIP_ORDER_CANCEL (0x2f) */
typedef struct op_ship_order_cancel_t {
    uint32_t ship;                          /* +0x0 */
    uint32_t town;                          /* +0x4 */
    uint32_t merchant;                      /* +0x8 */
    uint8_t gap_c[4];
} op_ship_order_cancel_t;

/* OP_CHURCH_GIVE_FOOD (0x30) */
typedef struct op_church_give_food_t {
    uint8_t merchant;                       /* +0x0 */
    uint8_t town;                           /* +0x1 */
    uint8_t arg;                            /* +0x2 */
    uint8_t gap_3[1];
    uint16_t amounts[5];                    /* +0x4 */
    uint8_t gap_e[2];
} op_church_give_food_t;

/* OP_CHURCH_EXTEND (0x31) */
typedef struct op_church_extend_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t town;                          /* +0x4 */
    int32_t gold;                           /* +0x8 */
    uint8_t gap_c[4];
} op_church_extend_t;

/* OP_CHURCH_DONATE (0x32) */
typedef struct op_church_donate_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t town;                          /* +0x4 */
    int32_t gold;                           /* +0x8 */
    uint8_t gap_c[4];
} op_church_donate_t;

/* OP_AUCTION_BID (0x33) */
typedef struct op_auction_bid_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t record;                        /* +0x4 */
    uint32_t bid;                           /* +0x8 */
    uint8_t gap_c[4];
} op_auction_bid_t;

/* OP_AUCTION_ATTEND (0x34) */
typedef struct op_auction_attend_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t record;                        /* +0x4 */
    uint32_t on;                            /* +0x8 */
    uint8_t gap_c[4];
} op_auction_attend_t;

/* OP_AUCTION_SET_LIMIT (0x35) */
typedef struct op_auction_set_limit_t {
    uint32_t value;                         /* +0x0 */
    uint16_t record;                        /* +0x4 */
    uint8_t gap_6[2];
    uint16_t key;                           /* +0x8 */
    uint8_t gap_a[2];
    uint8_t merchant;                       /* +0xc */
    uint8_t gap_d[3];
} op_auction_set_limit_t;

/* OP_SHIP_AUCTION (0x36) */
typedef struct op_ship_auction_t {
    uint32_t ship;                          /* +0x0 */
    uint8_t gap_4[12];
} op_ship_auction_t;

/* OP_GUILD_JOIN (0x37) */
typedef struct op_guild_join_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t town;                          /* +0x4 */
    int32_t gold;                           /* +0x8 */
    uint8_t gap_c[4];
} op_guild_join_t;

/* OP_AUCTION_SCHEDULE (0x38) */
typedef struct op_auction_schedule_t {
    uint32_t due;                           /* +0x0 */
    uint32_t town;                          /* +0x4 */
    uint8_t gap_8[8];
} op_auction_schedule_t;

/* OP_MERCHANT_SET_FIELD4 (0x39) */
typedef struct op_merchant_set_field4_t {
    uint32_t merchant;                      /* +0x0 */
    int32_t value;                          /* +0x4 */
    uint8_t gap_8[8];
} op_merchant_set_field4_t;

/* OP_SCHED_EVENT_12 (0x3a) */
typedef struct op_sched_event_12_t {
    uint8_t arg0;                           /* +0x0 */
    uint8_t arg1;                           /* +0x1 */
    uint8_t arg2;                           /* +0x2 */
    uint8_t flag;                           /* +0x3 */
    uint16_t total;                         /* +0x4 */
    uint16_t arg3;                          /* +0x6 */
    uint16_t part;                          /* +0x8 */
    uint8_t arg4;                           /* +0xa */
    uint8_t arg5;                           /* +0xb */
    uint8_t gap_c[4];
} op_sched_event_12_t;

/* OP_MISSION_DELIVER (0x3b) */
typedef struct op_mission_deliver_t {
    uint16_t record;                        /* +0x0 */
    uint16_t ship;                          /* +0x2 */
    uint8_t town;                           /* +0x4 */
    uint8_t merchant;                       /* +0x5 */
    uint8_t good;                           /* +0x6 */
    uint8_t gap_7[9];
} op_mission_deliver_t;

/* OP_BUILDING_AUCTION (0x3c) */
typedef struct op_building_auction_t {
    uint8_t town;                           /* +0x0 */
    uint8_t gap_1[3];
    uint16_t building;                      /* +0x4 */
    uint8_t gap_6[10];
} op_building_auction_t;

/* OP_TRADER_CONTRACT (0x3d) */
typedef struct op_trader_contract_t {
    uint8_t town;                           /* +0x0 */
    uint8_t good;                           /* +0x1 */
    uint8_t first_name;                     /* +0x2 */
    uint8_t surname;                        /* +0x3 */
    uint32_t due;                           /* +0x4 */
    uint16_t amount;                        /* +0x8 */
    uint16_t price;                         /* +0xa */
    uint32_t arg;                           /* +0xc */
} op_trader_contract_t;

/* OP_MERCHANT_MOVE_HOME (0x3e) */
typedef struct op_merchant_move_home_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t town;                          /* +0x4 */
    int32_t cost;                           /* +0x8 */
    uint8_t gap_c[4];
} op_merchant_move_home_t;

/* OP_DIET_VOTE (0x3f) */
typedef struct op_diet_vote_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t choice;                        /* +0x4 */
    uint8_t gap_8[8];
} op_diet_vote_t;

/* OP_TOWN_MILITIA_DISMISS (0x40) */
typedef struct op_town_militia_dismiss_t {
    uint32_t kind;                          /* +0x0 */
    uint32_t town;                          /* +0x4 */
    uint8_t gap_8[8];
} op_town_militia_dismiss_t;

/* OP_TOWN_MILITIA_RECRUIT (0x41) */
typedef struct op_town_militia_recruit_t {
    uint32_t kind;                          /* +0x0 */
    uint32_t town;                          /* +0x4 */
    uint8_t gap_8[8];
} op_town_militia_recruit_t;

/* OP_COUNCILLOR_BRIBE (0x42) */
typedef struct op_councillor_bribe_t {
    uint32_t slot;                          /* +0x0 */
    uint32_t merchant;                      /* +0x4 */
    int32_t gold;                           /* +0x8 */
    uint32_t town;                          /* +0xc */
} op_councillor_bribe_t;

/* OP_COUNCILLOR_BRIBE_REFUSED (0x43) */
typedef struct op_councillor_bribe_refused_t {
    uint32_t slot;                          /* +0x0 */
    uint32_t merchant;                      /* +0x4 */
    uint8_t gap_8[4];
    uint32_t town;                          /* +0xc */
} op_councillor_bribe_refused_t;

/* OP_TOWN_SET_WATCH_SHIP (0x44) */
typedef struct op_town_set_watch_ship_t {
    uint32_t town;                          /* +0x0 */
    uint32_t ship;                          /* +0x4 */
    int32_t value;                          /* +0x8 */
    uint8_t gap_c[4];
} op_town_set_watch_ship_t;

/* OP_MERCHANT_SET_CANDIDATURE (0x45) */
typedef struct op_merchant_set_candidature_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t on;                            /* +0x4 */
    uint8_t gap_8[8];
} op_merchant_set_candidature_t;

/* OP_TOWN_SET_MAYOR (0x46) */
typedef struct op_town_set_mayor_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t town;                          /* +0x4 */
    uint8_t gap_8[4];
    uint32_t force_key;                     /* +0xc */
} op_town_set_mayor_t;

/* OP_TOWN_COFFERS_TRANSFER (0x47) */
typedef struct op_town_coffers_transfer_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t town;                          /* +0x4 */
    uint32_t deposit;                       /* +0x8 */
    int32_t gold;                           /* +0xc */
} op_town_coffers_transfer_t;

/* OP_COUNCIL_MOTION (0x48) */
typedef struct op_council_motion_t {
    uint32_t due;                           /* +0x0 */
    uint32_t arg;                           /* +0x4 */
    uint8_t town;                           /* +0x8 */
    uint8_t kind;                           /* +0x9 */
    uint8_t value;                          /* +0xa */
    uint8_t extra0;                         /* +0xb */
    uint8_t extra1;                         /* +0xc */
    uint8_t gap_d[3];
} op_council_motion_t;

/* OP_COUNCIL_VOTE (0x49) */
typedef struct op_council_vote_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t town;                          /* +0x4 */
    uint32_t choice;                        /* +0x8 */
    uint8_t gap_c[4];
} op_council_vote_t;

/* OP_DIET_CALL_RESULT (0x4a) */
typedef struct op_diet_call_result_t {
    uint32_t due;                           /* +0x0 */
    uint32_t record;                        /* +0x4 */
    uint32_t choice;                        /* +0x8 */
    uint8_t gap_c[4];
} op_diet_call_result_t;

/* OP_MISSION_ACCEPT (0x4b) */
typedef struct op_mission_accept_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t record;                        /* +0x4 */
    uint8_t gap_8[8];
} op_mission_accept_t;

/* OP_INFORMER_PAY (0x4c) */
typedef struct op_informer_pay_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t town;                          /* +0x4 */
    int32_t gold;                           /* +0x8 */
    uint32_t about_town;                    /* +0xc */
} op_informer_pay_t;

/* OP_GOODS_RECEIVE (0x4d) */
typedef struct op_goods_receive_t {
    uint8_t gap_0[4];
    int32_t value;                          /* +0x4 */
    uint16_t amount;                        /* +0x8 */
    uint16_t ship;                          /* +0xa */
    uint8_t town;                           /* +0xc */
    uint8_t merchant;                       /* +0xd */
    uint8_t good;                           /* +0xe */
    uint8_t arg;                            /* +0xf */
} op_goods_receive_t;

/* OP_PIRATE_HIRE (0x4e) */
typedef struct op_pirate_hire_t {
    uint32_t person;                        /* +0x0 */
    uint32_t ship;                          /* +0x4 */
    uint32_t crew;                          /* +0x8 */
    uint32_t target;                        /* +0xc */
} op_pirate_hire_t;

/* OP_BURGLARY_ORDER (0x4f) */
typedef struct op_burglary_order_t {
    uint32_t due;                           /* +0x0 */
    uint16_t arg;                           /* +0x4 */
    uint16_t town;                          /* +0x6 */
    uint16_t merchant;                      /* +0x8 */
    uint16_t victim;                        /* +0xa */
    uint8_t flag;                           /* +0xc */
    uint8_t gap_d[3];
} op_burglary_order_t;

/* OP_WEAPONS_DEALER_BUY (0x50) */
typedef struct op_weapons_dealer_buy_t {
    int32_t price;                          /* +0x0 */
    int32_t amount;                         /* +0x4 */
    uint8_t town;                           /* +0x8 */
    uint8_t merchant;                       /* +0x9 */
    uint8_t kind;                           /* +0xa */
    uint8_t arg;                            /* +0xb */
    uint16_t ship;                          /* +0xc */
    uint8_t gap_e[2];
} op_weapons_dealer_buy_t;

/* OP_TRADER_CONTRACT_DELIVER (0x51) */
typedef struct op_trader_contract_deliver_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t ship;                          /* +0x4 */
    uint32_t record;                        /* +0x8 */
    uint32_t amount;                        /* +0xc */
} op_trader_contract_deliver_t;

/* OP_TAVERN_TALK (0x52) */
typedef struct op_tavern_talk_t {
    uint32_t person;                        /* +0x0 */
    uint32_t merchant;                      /* +0x4 */
    uint32_t town;                          /* +0x8 */
    uint32_t kind;                          /* +0xc */
} op_tavern_talk_t;

/* OP_TRAVELLER_BOARD (0x53) */
typedef struct op_traveller_board_t {
    uint16_t ship;                          /* +0x0 */
    uint16_t pay;                           /* +0x2 */
    uint32_t due;                           /* +0x4 */
    uint8_t town;                           /* +0x8 */
    uint8_t destination;                    /* +0x9 */
    uint8_t gap_a[6];
} op_traveller_board_t;

/* OP_MISSION_PASSENGER_BOARD (0x54) */
typedef struct op_mission_passenger_board_t {
    uint16_t ship;                          /* +0x0 */
    uint8_t gap_2[6];
    uint8_t town;                           /* +0x8 */
    uint8_t destination;                    /* +0x9 */
    uint16_t record;                        /* +0xa */
    uint8_t gap_c[4];
} op_mission_passenger_board_t;

/* OP_INFORMER_MISSION (0x55) */
typedef struct op_informer_mission_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t arg0;                          /* +0x4 */
    int32_t gold;                           /* +0x8 */
    uint32_t town_and_arg;                  /* +0xc */
} op_informer_mission_t;

/* OP_TOWN_ARMOURY_MOVE (0x56) */
typedef struct op_town_armoury_move_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t kind;                          /* +0x4 */
    int32_t gold;                           /* +0x8 */
    uint32_t town_and_direction;            /* +0xc */
} op_town_armoury_move_t;

/* OP_TOWN_SET_SMITH_WARE (0x57) */
typedef struct op_town_set_smith_ware_t {
    uint32_t town;                          /* +0x0 */
    uint32_t good;                          /* +0x4 */
    uint8_t gap_8[8];
} op_town_set_smith_ware_t;

/* OP_OFFICE_SELL_GOODS (0x58) */
typedef struct op_office_sell_goods_t {
    int32_t amount;                         /* +0x0 */
    uint16_t good;                          /* +0x4 */
    uint16_t partner;                       /* +0x6 */
    uint16_t merchant;                      /* +0x8 */
    uint16_t town;                          /* +0xa */
    uint8_t gap_c[4];
} op_office_sell_goods_t;

/* OP_OFFICE_BUY_GOODS (0x59) */
typedef struct op_office_buy_goods_t {
    int32_t amount;                         /* +0x0 */
    uint16_t good;                          /* +0x4 */
    uint16_t partner;                       /* +0x6 */
    uint16_t merchant;                      /* +0x8 */
    uint16_t town;                          /* +0xa */
    uint8_t gap_c[4];
} op_office_buy_goods_t;

/* OP_BUSINESS_SET_LOAD (0x5a) */
typedef struct op_business_set_load_t {
    uint16_t merchant;                      /* +0x0 */
    uint8_t gap_2[2];
    uint16_t town;                          /* +0x4 */
    uint8_t gap_6[2];
    uint32_t type;                          /* +0x8 */
    uint32_t percent;                       /* +0xc */
} op_business_set_load_t;

/* OP_MANAGER_SET_ORDER (0x5b) */
typedef struct op_manager_set_order_t {
    int32_t quantity;                       /* +0x0 */
    int32_t price_limit;                    /* +0x4 */
    uint32_t office;                        /* +0x8 */
    uint32_t good;                          /* +0xc */
} op_manager_set_order_t;

/* OP_ARMS_TRADE (0x5c) */
typedef struct op_arms_trade_t {
    int32_t gold;                           /* +0x0 */
    uint16_t merchant;                      /* +0x4 */
    uint16_t town;                          /* +0x6 */
    uint16_t kind;                          /* +0x8 */
    uint16_t count;                         /* +0xa */
    uint8_t direction;                      /* +0xc */
    uint8_t gap_d[3];
} op_arms_trade_t;

/* OP_OFFICE_FOUND (0x5d) */
typedef struct op_office_found_t {
    uint16_t merchant;                      /* +0x0 */
    uint8_t gap_2[2];
    uint32_t town;                          /* +0x4 */
    uint8_t gap_8[8];
} op_office_found_t;

/* OP_MANAGER_HIRE (0x5e) */
typedef struct op_manager_hire_t {
    uint16_t merchant;                      /* +0x0 */
    uint8_t gap_2[2];
    uint16_t town;                          /* +0x4 */
    uint8_t gap_6[2];
    uint32_t dismiss;                       /* +0x8 */
    uint8_t gap_c[4];
} op_manager_hire_t;

/* OP_AGREEMENT_ADD (0x5f) */
typedef struct op_agreement_add_t {
    uint32_t key;                           /* +0x0 */
    uint32_t amount;                        /* +0x4 */
    uint8_t merchant0;                      /* +0x8 */
    uint8_t merchant1;                      /* +0x9 */
    uint8_t arg0;                           /* +0xa */
    uint8_t arg1;                           /* +0xb */
    uint32_t arg2;                          /* +0xc */
} op_agreement_add_t;

/* OP_WEDDING_SCHEDULE (0x60) */
typedef struct op_wedding_schedule_t {
    uint32_t due;                           /* +0x0 */
    uint16_t arg0;                          /* +0x4 */
    uint8_t arg1;                           /* +0x6 */
    uint8_t arg2;                           /* +0x7 */
    uint8_t arg3;                           /* +0x8 */
    uint8_t arg4;                           /* +0x9 */
    uint8_t arg5;                           /* +0xa */
    uint8_t arg6;                           /* +0xb */
    uint8_t arg7;                           /* +0xc */
    uint8_t merchant;                       /* +0xd */
    uint8_t gap_e[2];
} op_wedding_schedule_t;

/* OP_MERCHANT_PAY_SCHEDULE_7 (0x61) */
typedef struct op_merchant_pay_schedule_7_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t due;                           /* +0x4 */
    uint32_t town;                          /* +0x8 */
    int32_t gold;                           /* +0xc */
} op_merchant_pay_schedule_7_t;

/* OP_OFFICE_SET_BYTE_2E4 (0x62) */
typedef struct op_office_set_byte_2e4_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t town;                          /* +0x4 */
    uint32_t value;                         /* +0x8 */
    uint32_t slot;                          /* +0xc */
} op_office_set_byte_2e4_t;

/* OP_OFFICE_SET_BYTE_2C7 (0x63) */
typedef struct op_office_set_byte_2c7_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t town;                          /* +0x4 */
    uint8_t value;                          /* +0x8 */
    uint8_t gap_9[7];
} op_office_set_byte_2c7_t;

/* OP_SCHED_ADD_51 (0x64) */
typedef struct op_sched_add_51_t {
    uint8_t payload[14];                    /* +0x0 */
    uint16_t delay;                         /* +0xe */
} op_sched_add_51_t;

/* OP_MERCHANT_REMOVE (0x65) */
typedef struct op_merchant_remove_t {
    uint32_t merchant;                      /* +0x0 */
    uint8_t gap_4[12];
} op_merchant_remove_t;

/* OP_OFFICE_LOCK_STOCK (0x66) */
typedef struct op_office_lock_stock_t {
    uint32_t good;                          /* +0x0 */
    uint16_t merchant;                      /* +0x4 */
    uint8_t gap_6[2];
    uint16_t town;                          /* +0x8 */
    uint8_t gap_a[2];
    uint32_t on;                            /* +0xc */
} op_office_lock_stock_t;

/* OP_MANAGER_SET_SKILL (0x67) */
typedef struct op_manager_set_skill_t {
    uint32_t person;                        /* +0x0 */
    uint32_t merchant;                      /* +0x4 */
    uint32_t town;                          /* +0x8 */
    uint8_t skill;                          /* +0xc */
    uint8_t gap_d[3];
} op_manager_set_skill_t;

/* OP_ROUTE_ACTIVATE (0x68) */
typedef struct op_route_activate_t {
    uint32_t ship;                          /* +0x0 */
    uint32_t on;                            /* +0x4 */
    uint8_t gap_8[8];
} op_route_activate_t;

/* OP_ROUTE_SET_ORDER (0x69) */
typedef struct op_route_set_order_t {
    uint16_t stop;                          /* +0x0 */
    uint16_t merchant;                      /* +0x2 */
    uint16_t good;                          /* +0x4 */
    uint16_t position;                      /* +0x6 */
    int32_t quantity;                       /* +0x8 */
    int32_t price_limit;                    /* +0xc */
} op_route_set_order_t;

/* OP_ROUTE_EDIT_STOP (0x6a) */
typedef struct op_route_edit_stop_t {
    uint32_t stop;                          /* +0x0 */
    uint32_t insert;                        /* +0x4 */
    uint32_t town;                          /* +0x8 */
    uint32_t ship;                          /* +0xc */
} op_route_edit_stop_t;

/* OP_ROUTE_REMOVE_STOP (0x6b) */
typedef struct op_route_remove_stop_t {
    uint32_t ship;                          /* +0x0 */
    uint32_t arg0;                          /* +0x4 */
    uint32_t arg1;                          /* +0x8 */
    uint32_t mode;                          /* +0xc */
} op_route_remove_stop_t;

/* OP_ROUTE_CREATE (0x6c) */
typedef struct op_route_create_t {
    uint32_t ship;                          /* +0x0 */
    uint32_t town;                          /* +0x4 */
    uint32_t count;                         /* +0x8 */
    uint8_t gap_c[4];
} op_route_create_t;

/* OP_ROUTE_SET_STOP_FLAGS (0x6d) */
typedef struct op_route_set_stop_flags_t {
    uint32_t stop;                          /* +0x0 */
    uint32_t flags;                         /* +0x4 */
    uint8_t gap_8[8];
} op_route_set_stop_flags_t;

/* OP_LETTER_OP_6E (0x6e) */
typedef struct op_letter_op_6e_t {
    uint32_t arg0;                          /* +0x0 */
    uint32_t arg1;                          /* +0x4 */
    uint8_t gap_8[8];
} op_letter_op_6e_t;

/* OP_LETTER_REMOVE (0x6f) */
typedef struct op_letter_remove_t {
    uint32_t merchant;                      /* +0x0 */
    uint32_t record;                        /* +0x4 */
    uint8_t gap_8[8];
} op_letter_remove_t;

/* OP_LETTER_OP_70 (0x70) */
typedef struct op_letter_op_70_t {
    uint16_t merchant;                      /* +0x0 */
    uint8_t payload[8];                     /* +0x2 */
    uint8_t count;                          /* +0xa */
    uint8_t gap_b[5];
} op_letter_op_70_t;

/* OP_LETTER_FREE (0x71) */
typedef struct op_letter_free_t {
    uint32_t record;                        /* +0x0 */
    uint32_t compact;                       /* +0x4 */
    uint8_t gap_8[8];
} op_letter_free_t;

/* OP_SCHED_TRAVEL_23 (0x72) */
typedef struct op_sched_travel_23_t {
    uint16_t cost;                          /* +0x0 */
    uint16_t arg0;                          /* +0x2 */
    uint32_t arg1;                          /* +0x4 */
    uint8_t arg2[3];                        /* +0x8 */
    uint8_t merchant;                       /* +0xb */
    uint8_t town;                           /* +0xc */
    uint8_t arg3;                           /* +0xd */
    uint8_t arg4;                           /* +0xe */
    uint8_t delayed;                        /* +0xf */
} op_sched_travel_23_t;

/* OP_MISSION_ANSWER (0x74) */
typedef struct op_mission_answer_t {
    uint32_t record;                        /* +0x0 */
    uint32_t variable;                      /* +0x4 */
    uint32_t value;                         /* +0x8 */
    uint32_t letter;                        /* +0xc */
} op_mission_answer_t;

/* OP_AGREEMENT_END (0x75) */
typedef struct op_agreement_end_t {
    uint32_t key;                           /* +0x0 */
    uint32_t merchant0;                     /* +0x4 */
    uint32_t merchant1;                     /* +0x8 */
    uint32_t broken;                        /* +0xc */
} op_agreement_end_t;

/* OP_MISSION_TAKE (0x76) */
typedef struct op_mission_take_t {
    uint32_t record;                        /* +0x0 */
    uint32_t variables;                     /* +0x4 */
    uint32_t value;                         /* +0x8 */
    uint32_t merchant;                      /* +0xc */
} op_mission_take_t;

/* OP_LOAN_DEFAULT_CHOICE (0x77) */
typedef struct op_loan_default_choice_t {
    uint32_t record;                        /* +0x0 */
    uint32_t letter;                        /* +0x4 */
    uint32_t choice;                        /* +0x8 */
    uint8_t gap_c[4];
} op_loan_default_choice_t;

/* OP_STORM_SPAWN (0x78) */
typedef struct op_storm_spawn_t {
    uint8_t storm[16];                      /* +0x0 */
} op_storm_spawn_t;

/* OP_INFORMERS_MOVE (0x79) */
typedef struct op_informers_move_t {
    uint16_t town_and_informer[8];          /* +0x0 */
} op_informers_move_t;

/* OP_TRAVELLER_SPAWN (0x7a) */
typedef struct op_traveller_spawn_t {
    uint32_t town;                          /* +0x0 */
    uint8_t destination;                    /* +0x4 */
    uint8_t gap_5[3];
    uint32_t deadline;                      /* +0x8 */
    uint16_t pay;                           /* +0xc */
    uint8_t gap_e[2];
} op_traveller_spawn_t;

/* OP_LOAN_OFFER_SET (0x7b) */
typedef struct op_loan_offer_set_t {
    uint8_t offer[6];                       /* +0x0 */
    uint8_t gap_6[6];
    uint32_t town_and_slot;                 /* +0xc */
} op_loan_offer_set_t;

/* OP_SCHED_ADD_28 (0x7c) */
typedef struct op_sched_add_28_t {
    uint8_t payload[12];                    /* +0x0 */
    uint16_t day_of_year;                   /* +0xc */
    uint8_t gap_e[2];
} op_sched_add_28_t;

/* OP_SCHED_ADD_29 (0x7d) */
typedef struct op_sched_add_29_t {
    uint32_t due;                           /* +0x0 */
    uint8_t payload[12];                    /* +0x4 */
} op_sched_add_29_t;

/* OP_DIET_SCHEDULE (0x7e) */
typedef struct op_diet_schedule_t {
    uint32_t random;                        /* +0x0 */
    uint8_t arg;                            /* +0x4 */
    uint8_t gap_5[11];
} op_diet_schedule_t;

/* OP_PORTS_FREEZE (0x7f) */
typedef struct op_ports_freeze_t {
    uint32_t towns[3];                      /* +0x0 */
    uint32_t due;                           /* +0xc */
} op_ports_freeze_t;

/* OP_INDICTMENT_SET (0x80) */
typedef struct op_indictment_set_t {
    uint32_t record;                        /* +0x0 */
    uint16_t value0;                        /* +0x4 */
    uint8_t gap_6[2];
    uint16_t value1;                        /* +0x8 */
    uint8_t gap_a[6];
} op_indictment_set_t;

/* OP_INDICTMENT_ADD (0x81) */
typedef struct op_indictment_add_t {
    uint32_t merchant;                      /* +0x0 */
    uint8_t crime;                          /* +0x4 */
    uint8_t gap_5[3];
    uint32_t delay;                         /* +0x8 */
    uint8_t town;                           /* +0xc */
    uint8_t gap_d[3];
} op_indictment_add_t;

/* OP_PIRATE_SPAWN (0x82) */
typedef struct op_pirate_spawn_t {
    uint16_t ship;                          /* +0x0 */
    uint8_t first_name;                     /* +0x2 */
    uint8_t surname;                        /* +0x3 */
    uint16_t record;                        /* +0x4 */
    uint8_t arg;                            /* +0x6 */
    uint8_t kind;                           /* +0x7 */
    uint8_t town;                           /* +0x8 */
    uint8_t gap_9[7];
} op_pirate_spawn_t;

/* OP_SCHED_ADD_0 (0x83) */
typedef struct op_sched_add_0_t {
    uint32_t due;                           /* +0x0 */
    uint32_t arg0;                          /* +0x4 */
    uint8_t arg1;                           /* +0x8 */
    uint8_t gap_9[7];
} op_sched_add_0_t;

/* OP_DIET_CALL_SPECIAL (0x84) */
typedef struct op_diet_call_special_t {
    uint32_t due;                           /* +0x0 */
    uint8_t payload[10];                    /* +0x4 */
    uint8_t gap_e[2];
} op_diet_call_special_t;

/* OP_MISSION_OFFER_ADD (0x85) */
typedef struct op_mission_offer_add_t {
    uint32_t arg0;                          /* +0x0 */
    uint8_t kind;                           /* +0x4 */
    uint8_t arg1[3];                        /* +0x5 */
    uint8_t arg2[4];                        /* +0x8 */
    uint32_t arg3;                          /* +0xc */
} op_mission_offer_add_t;

/* OP_CHILD_BIRTH (0x87) */
typedef struct op_child_birth_t {
    uint8_t merchant;                       /* +0x0 */
    uint8_t name;                           /* +0x1 */
    uint8_t arg0;                           /* +0x2 */
    uint8_t arg1;                           /* +0x3 */
    uint8_t arg2;                           /* +0x4 */
    uint8_t arg3;                           /* +0x5 */
    uint8_t gap_6[10];
} op_child_birth_t;

/* OP_TOWN_PAY_PRINCE (0x88) */
typedef struct op_town_pay_prince_t {
    uint32_t town;                          /* +0x0 */
    uint32_t gold;                          /* +0x4 */
    uint8_t gap_8[8];
} op_town_pay_prince_t;

/* OP_TOWNEXT_GIVE_GOODS (0x89) */
typedef struct op_townext_give_goods_t {
    int32_t amount;                         /* +0x0 */
    uint32_t arg;                           /* +0x4 */
    uint8_t good;                           /* +0x8 */
    uint8_t merchant;                       /* +0x9 */
    uint8_t town;                           /* +0xa */
    uint8_t gap_b[5];
} op_townext_give_goods_t;

/* OP_TOWNEXT_OP_8A (0x8a) */
typedef struct op_townext_op_8a_t {
    uint16_t arg0;                          /* +0x0 */
    uint8_t gap_2[2];
    uint16_t arg1;                          /* +0x4 */
    uint8_t gap_6[2];
    uint8_t arg2;                           /* +0x8 */
    uint8_t arg3;                           /* +0x9 */
    uint8_t town;                           /* +0xa */
    uint8_t arg4;                           /* +0xb */
    uint8_t gap_c[4];
} op_townext_op_8a_t;

/* OP_TOWN_REQUEST_ADD (0x8b) */
typedef struct op_town_request_add_t {
    uint8_t arg0;                           /* +0x0 */
    uint8_t arg1;                           /* +0x1 */
    uint8_t arg2;                           /* +0x2 */
    uint8_t arg3;                           /* +0x3 */
    uint8_t arg4;                           /* +0x4 */
    uint8_t town;                           /* +0x5 */
    uint8_t arg5;                           /* +0x6 */
    uint8_t arg6;                           /* +0x7 */
    uint32_t arg7;                          /* +0x8 */
    uint8_t gap_c[4];
} op_town_request_add_t;

/* OP_TOWN_REQUEST_REMOVE (0x8c) */
typedef struct op_town_request_remove_t {
    uint32_t town;                          /* +0x0 */
    uint8_t key0;                           /* +0x4 */
    uint8_t gap_5[3];
    uint8_t key1;                           /* +0x8 */
    uint8_t gap_9[3];
    uint32_t letter;                        /* +0xc */
} op_town_request_remove_t;

/* OP_TOWN_REQUEST_FULFIL (0x8d) */
typedef struct op_town_request_fulfil_t {
    uint32_t town;                          /* +0x0 */
    uint8_t merchant;                       /* +0x4 */
    uint8_t gap_5[3];
    uint8_t key;                            /* +0x8 */
    uint8_t gap_9[3];
    uint32_t arg;                           /* +0xc */
} op_town_request_fulfil_t;

/* OP_SIEGE_START (0x8e) */
typedef struct op_siege_start_t {
    uint32_t town;                          /* +0x0 */
    uint8_t arg0;                           /* +0x4 */
    uint8_t gap_5[3];
    uint8_t arg1;                           /* +0x8 */
    uint8_t gap_9[3];
    uint32_t flag;                          /* +0xc */
} op_siege_start_t;

/* OP_TOWN_EXTRA_TAX (0x8f) */
typedef struct op_town_extra_tax_t {
    int32_t total;                          /* +0x0 */
    uint16_t arg0;                          /* +0x4 */
    uint16_t arg1;                          /* +0x6 */
    uint16_t arg2;                          /* +0x8 */
    uint16_t arg3;                          /* +0xa */
    uint8_t town;                           /* +0xc */
    uint8_t gap_d[3];
} op_town_extra_tax_t;

/* OP_SIEGE_CONTROL (0x90) */
typedef struct op_siege_control_t {
    int32_t value;                          /* +0x0 */
    uint8_t town;                           /* +0x4 */
    uint8_t set;                            /* +0x5 */
    uint8_t clear;                          /* +0x6 */
    uint8_t end;                            /* +0x7 */
    uint8_t gap_8[8];
} op_siege_control_t;

/* OP_SHIP_BOARDED (0x91) */
typedef struct op_ship_boarded_t {
    uint32_t winner;                        /* +0x0 */
    uint32_t loser;                         /* +0x4 */
    uint8_t gap_8[8];
} op_ship_boarded_t;

/* OP_BATTLE_ORDER_TARGET (0x92) */
typedef struct op_battle_order_target_t {
    uint8_t battle;                         /* +0x0 */
    uint8_t target;                         /* +0x1 */
    uint8_t group;                          /* +0x2 */
    uint8_t gap_3[1];
    uint32_t mask_high;                     /* +0x4 */
    uint32_t mask_low;                      /* +0x8 */
    uint8_t gap_c[4];
} op_battle_order_target_t;

/* OP_BATTLE_ORDER_HEADING (0x93) */
typedef struct op_battle_order_heading_t {
    uint8_t battle;                         /* +0x0 */
    uint8_t group;                          /* +0x1 */
    uint16_t value;                         /* +0x2 */
    uint32_t mask_high;                     /* +0x4 */
    uint32_t mask_low;                      /* +0x8 */
    uint8_t gap_c[4];
} op_battle_order_heading_t;

/* OP_BATTLE_STEP (0x94) */
typedef struct op_battle_step_t {
    uint16_t arg;                           /* +0x0 */
    uint8_t gap_2[14];
} op_battle_step_t;

/* OP_BATTLE_ORDER_MOVE (0x95) */
typedef struct op_battle_order_move_t {
    uint8_t battle;                         /* +0x0 */
    uint8_t group;                          /* +0x1 */
    uint16_t x;                             /* +0x2 */
    uint16_t y;                             /* +0x4 */
    uint8_t gap_6[2];
    uint32_t mask_high;                     /* +0x8 */
    uint32_t mask_low;                      /* +0xc */
} op_battle_order_move_t;

/* OP_BATTLE_LEAVE (0x96) */
typedef struct op_battle_leave_t {
    uint32_t battle;                        /* +0x0 */
    uint16_t merchant;                      /* +0x4 */
    uint8_t gap_6[2];
    uint32_t flag;                          /* +0x8 */
    uint8_t gap_c[4];
} op_battle_leave_t;

/* OP_BATTLE_ORDER_BYTE_13E (0x97) */
typedef struct op_battle_order_byte_13e_t {
    uint8_t battle;                         /* +0x0 */
    uint8_t value;                          /* +0x1 */
    uint8_t flag80;                         /* +0x2 */
    uint8_t group;                          /* +0x3 */
    uint32_t mask_high;                     /* +0x4 */
    uint32_t mask_low;                      /* +0x8 */
    uint8_t gap_c[4];
} op_battle_order_byte_13e_t;

/* OP_BATTLE_ORDER_BYTE_148 (0x98) */
typedef struct op_battle_order_byte_148_t {
    uint8_t battle;                         /* +0x0 */
    uint8_t value;                          /* +0x1 */
    uint8_t group;                          /* +0x2 */
    uint8_t gap_3[1];
    uint32_t mask_high;                     /* +0x4 */
    uint32_t mask_low;                      /* +0x8 */
    uint8_t gap_c[4];
} op_battle_order_byte_148_t;

/* OP_BATTLE_START (0x99) */
typedef struct op_battle_start_t {
    uint32_t attacker;                      /* +0x0 */
    uint32_t defender;                      /* +0x4 */
    uint8_t gap_8[8];
} op_battle_start_t;

/* OP_BATTLE_ORDER_FLAG_20 (0x9a) */
typedef struct op_battle_order_flag_20_t {
    uint8_t battle;                         /* +0x0 */
    uint8_t group;                          /* +0x1 */
    uint8_t gap_2[2];
    uint32_t mask_high;                     /* +0x4 */
    uint32_t mask_low;                      /* +0x8 */
    uint8_t gap_c[4];
} op_battle_order_flag_20_t;

/* OP_BATTLE_ORDER_FLAG_1 (0x9b) */
typedef struct op_battle_order_flag_1_t {
    uint8_t battle;                         /* +0x0 */
    uint8_t on;                             /* +0x1 */
    uint8_t group;                          /* +0x2 */
    uint8_t gap_3[1];
    uint32_t mask_high;                     /* +0x4 */
    uint32_t mask_low;                      /* +0x8 */
    uint8_t gap_c[4];
} op_battle_order_flag_1_t;

/* OP_BATTLE_CALL_611309 (0x9f) */
typedef struct op_battle_call_611309_t {
    uint32_t battle;                        /* +0x0 */
    uint16_t mask;                          /* +0x4 */
    uint8_t gap_6[10];
} op_battle_call_611309_t;

/* OP_BATTLE_CALL_6116A9 (0xa0) */
typedef struct op_battle_call_6116a9_t {
    uint32_t battle;                        /* +0x0 */
    uint8_t arg;                            /* +0x4 */
    uint8_t gap_5[11];
} op_battle_call_6116a9_t;

/* OP_LOBBY_SET_PLAYER (0xa2) */
typedef struct op_lobby_set_player_t {
    uint8_t player;                         /* +0x0 */
    uint8_t town_and_ready;                 /* +0x1 */
    uint8_t gender;                         /* +0x2 */
    uint8_t gap_3[1];
    uint32_t arg;                           /* +0x4 */
    uint8_t gap_8[8];
} op_lobby_set_player_t;

/* OP_LOBBY_SET_NAME (0xa3) */
typedef struct op_lobby_set_name_t {
    uint8_t player;                         /* +0x0 */
    uint8_t part;                           /* +0x1 */
    char text[14];                          /* +0x2 */
} op_lobby_set_name_t;

/* OP_LOBBY_SET_SLOTS (0xa4) */
typedef struct op_lobby_set_slots_t {
    uint32_t free_mask;                     /* +0x0 */
    uint32_t arg;                           /* +0x4 */
    uint8_t gap_8[8];
} op_lobby_set_slots_t;

/* OP_LOBBY_PLAYER_LEFT (0xa5) */
typedef struct op_lobby_player_left_t {
    uint32_t player;                        /* +0x0 */
    uint8_t gap_4[12];
} op_lobby_player_left_t;

/* OP_LOBBY_SET_MERCHANTS (0xa6) */
typedef struct op_lobby_set_merchants_t {
    uint8_t merchants[8];                   /* +0x0 */
    uint8_t gap_8[8];
} op_lobby_set_merchants_t;

/* OP_MERCHANT_CREATE_PLAYER (0xa7) */
typedef struct op_merchant_create_player_t {
    uint32_t player;                        /* +0x0 */
    uint8_t difficulty;                     /* +0x4 */
    uint8_t town;                           /* +0x5 */
    uint8_t money_class;                    /* +0x6 */
    uint8_t arg0;                           /* +0x7 */
    uint8_t gender;                         /* +0x8 */
    uint8_t day;                            /* +0x9 */
    uint16_t random;                        /* +0xa */
    uint8_t start_rank;                     /* +0xc */
    uint8_t gap_d[3];
} op_merchant_create_player_t;

/* OP_LOBBY_TAKE_MERCHANT (0xa8) */
typedef struct op_lobby_take_merchant_t {
    uint32_t player;                        /* +0x0 */
    uint32_t merchant;                      /* +0x4 */
    uint8_t gap_8[8];
} op_lobby_take_merchant_t;

/* OP_LOBBY_START_GAME (0xa9) */
typedef struct op_lobby_start_game_t {
    uint8_t town_count_arg;                 /* +0x0 */
    uint8_t gap_1[3];
    uint8_t money_class;                    /* +0x4 */
    uint8_t gap_5[3];
    uint8_t difficulty;                     /* +0x8 */
    uint8_t gap_9[3];
    uint8_t start_rank;                     /* +0xc */
    uint8_t gap_d[3];
} op_lobby_start_game_t;

/* OP_MERCHANT_SET_FIRST_NAME (0xaa) */
typedef struct op_merchant_set_first_name_t {
    uint16_t merchant;                      /* +0x0 */
    uint8_t gap_2[2];
    char text[12];                          /* +0x4 */
} op_merchant_set_first_name_t;

/* OP_MERCHANT_SET_SURNAME (0xab) */
typedef struct op_merchant_set_surname_t {
    uint16_t merchant;                      /* +0x0 */
    uint8_t gap_2[2];
    char text[12];                          /* +0x4 */
} op_merchant_set_surname_t;

/* OP_WORLD_INIT_MAP (0xac) */
typedef struct op_world_init_map_t {
    uint16_t arg0;                          /* +0x0 */
    uint16_t arg1;                          /* +0x2 */
    uint8_t map_size;                       /* +0x4 */
    uint8_t gap_5[11];
} op_world_init_map_t;

/* OP_EXPEDITION_TOWN_INIT (0xad) */
typedef struct op_expedition_town_init_t {
    uint8_t random[12];                     /* +0x0 */
    uint32_t slot;                          /* +0xc */
} op_expedition_town_init_t;

/* OP_TOWN_NODE_ADD (0xae) */
typedef struct op_town_node_add_t {
    uint32_t town;                          /* +0x0 */
    uint8_t arg0;                           /* +0x4 */
    uint8_t gap_5[3];
    uint16_t arg1;                          /* +0x8 */
    uint8_t gap_a[6];
} op_town_node_add_t;

/* OP_TOWN_INIT (0xaf) */
typedef struct op_town_init_t {
    uint8_t params[16];                     /* +0x0 */
} op_town_init_t;

/* OP_NAMES_SET_TOWN (0xb0) */
typedef struct op_names_set_town_t {
    char text[13];                          /* +0x0 */
    uint8_t town;                           /* +0xd */
    uint8_t position;                       /* +0xe */
    uint8_t unused;                         /* +0xf */
} op_names_set_town_t;

/* OP_MERCHANTS_CREATE_AI (0xb1) */
typedef struct op_merchants_create_ai_t {
    uint8_t gap_0[8];
    uint16_t mean0;                         /* +0x8 */
    uint16_t mean1;                         /* +0xa */
    uint16_t mult0;                         /* +0xc */
    uint16_t mult1;                         /* +0xe */
} op_merchants_create_ai_t;

/* OP_MERCHANTS_CREATE_AI_TOWN (0xb2) */
typedef struct op_merchants_create_ai_town_t {
    uint16_t town;                          /* +0x0 */
    uint8_t gap_2[6];
    int32_t money;                          /* +0x8 */
    uint16_t arg;                           /* +0xc */
    uint8_t gap_e[2];
} op_merchants_create_ai_town_t;

/* OP_MERCHANTS_CREATE_EXTRA (0xb3) */
typedef struct op_merchants_create_extra_t {
    uint16_t count;                         /* +0x0 */
    uint16_t arg0;                          /* +0x2 */
    uint32_t arg1;                          /* +0x4 */
    uint16_t money_mean;                    /* +0x8 */
    uint16_t arg2;                          /* +0xa */
    uint16_t money_mult;                    /* +0xc */
    uint16_t arg3;                          /* +0xe */
} op_merchants_create_extra_t;

/* OP_FLEET_CREATE (0xb4) */
typedef struct op_fleet_create_t {
    uint32_t slot;                          /* +0x0 */
    uint32_t arg0;                          /* +0x4 */
    uint32_t arg1;                          /* +0x8 */
    uint32_t arg2;                          /* +0xc */
} op_fleet_create_t;

/* OP_FLEET_CALL_514D40 (0xb5) */
typedef struct op_fleet_call_514d40_t {
    uint32_t slot;                          /* +0x0 */
    uint16_t arg0;                          /* +0x4 */
    uint8_t gap_6[2];
    uint16_t arg1;                          /* +0x8 */
    uint8_t gap_a[6];
} op_fleet_call_514d40_t;

/* OP_MERCHANT_PICK_NAME (0xb6) */
typedef struct op_merchant_pick_name_t {
    uint8_t merchant;                       /* +0x0 */
    uint8_t gap_1[15];
} op_merchant_pick_name_t;

/* OP_WORLD_RESET (0xb7) */
typedef struct op_world_reset_t {
    int32_t start_tick;                     /* +0x0 */
    uint32_t arg0;                          /* +0x4 */
    uint16_t arg1;                          /* +0x8 */
    uint8_t gap_a[2];
    uint8_t difficulty;                     /* +0xc */
    uint8_t gap_d[3];
} op_world_reset_t;

/* OP_SYNC_REQUEST_CHECK (0xb8) */
typedef struct op_sync_request_check_t {
    uint32_t part;                          /* +0x0 */
    uint32_t arg0;                          /* +0x4 */
    uint32_t arg1;                          /* +0x8 */
    uint32_t arg2;                          /* +0xc */
} op_sync_request_check_t;

/* OP_MERCHANT_SET_SHIP_GROUP (0xbf) */
typedef struct op_merchant_set_ship_group_t {
    uint8_t merchant_and_flag;              /* +0x0 */
    uint8_t group;                          /* +0x1 */
    uint16_t ships[7];                      /* +0x2 */
} op_merchant_set_ship_group_t;

/* OP_SAVE_GAME (0xc2) */
typedef struct op_save_game_t {
    uint8_t name[16];                       /* +0x0 */
} op_save_game_t;

/* OP_WORLD_ADVANCE (0xc4) */
typedef struct op_world_advance_t {
    uint8_t gap_0[4];
    uint32_t target_tick;                   /* +0x4 */
    uint32_t arg;                           /* +0x8 */
    uint8_t gap_c[4];
} op_world_advance_t;

/* OP_SESSION_PLAYER_LOADED (0xc5) */
typedef struct op_session_player_loaded_t {
    uint32_t player;                        /* +0x0 */
    uint8_t gap_4[12];
} op_session_player_loaded_t;

/* OP_SESSION_PLAYER_LEFT (0xc7) */
typedef struct op_session_player_left_t {
    uint32_t player;                        /* +0x0 */
    uint32_t merchant;                      /* +0x4 */
    uint32_t reconnect;                     /* +0x8 */
    uint8_t gap_c[4];
} op_session_player_left_t;

/* OP_SPEED_SET (0xc8) */
typedef struct op_speed_set_t {
    int32_t ms_per_tick;                    /* +0x0 */
    int32_t ff_ms_per_tick;                 /* +0x4 */
    int32_t mode;                           /* +0x8 */
    int32_t arg;                            /* +0xc */
} op_speed_set_t;

/* OP_SPEED_STEP (0xc9) */
typedef struct op_speed_step_t {
    uint32_t step;                          /* +0x0 */
    uint8_t gap_4[12];
} op_speed_step_t;

/* OP_CAMPAIGN_SET_ENTRY (0xcb) */
typedef struct op_campaign_set_entry_t {
    uint32_t count;                         /* +0x0 */
    uint8_t index;                          /* +0x4 */
    uint8_t arg0;                           /* +0x5 */
    uint8_t arg1;                           /* +0x6 */
    uint8_t flags;                          /* +0x7 */
    uint32_t arg2;                          /* +0x8 */
    uint32_t arg3;                          /* +0xc */
} op_campaign_set_entry_t;

/* OP_CAMPAIGN_SET_TEXT (0xcc) */
typedef struct op_campaign_set_text_t {
    uint8_t index;                          /* +0x0 */
    uint8_t append;                         /* +0x1 */
    char text[14];                          /* +0x2 */
} op_campaign_set_text_t;

/* OP_CHAT_TEXT (0xcd) */
typedef struct op_chat_text_t {
    uint8_t player;                         /* +0x0 */
    uint8_t merchant;                       /* +0x1 */
    char text[14];                          /* +0x2 */
} op_chat_text_t;

/* OP_SESSION_REFUSED (0xd0) */
typedef struct op_session_refused_t {
    uint32_t player;                        /* +0x0 */
    uint32_t reason;                        /* +0x4 */
    uint8_t gap_8[8];
} op_session_refused_t;

/* OP_PING (0xd1) */
typedef struct op_ping_t {
    uint32_t sender;                        /* +0x0 */
    uint8_t gap_4[12];
} op_ping_t;

/* OP_PONG (0xd2) */
typedef struct op_pong_t {
    uint32_t player;                        /* +0x0 */
    uint32_t merchant;                      /* +0x4 */
    uint32_t arg;                           /* +0x8 */
    uint32_t sender;                        /* +0xc */
} op_pong_t;

/* OP_DEBUG_TEXT (0xd3) */
typedef struct op_debug_text_t {
    uint32_t value;                         /* +0x0 */
    uint8_t gap_4[12];
} op_debug_text_t;

/* OP_SYNC_CHECK (0xd4) */
typedef struct op_sync_check_t {
    uint16_t number;                        /* +0x0 */
    uint8_t gap_2[2];
    uint32_t sums[3];                       /* +0x4 */
} op_sync_check_t;

typedef union op_data_t {
    uint8_t bytes[16];
    uint32_t dwords[4];
    op_ship_move_t ship_move;
    op_ship_sell_goods_t ship_sell_goods;
    op_ship_buy_goods_t ship_buy_goods;
    op_ship_repair_t ship_repair;
    op_ship_hire_crew_t ship_hire_crew;
    op_ship_dismiss_crew_t ship_dismiss_crew;
    op_captain_hire_t captain_hire;
    op_captain_dismiss_t captain_dismiss;
    op_ship_transfer_goods_t ship_transfer_goods;
    op_ship_transfer_weapons_t ship_transfer_weapons;
    op_ship_free_t ship_free;
    op_ship_edit_path_t ship_edit_path;
    op_ship_upgrade_t ship_upgrade;
    op_ship_set_attack_mode_t ship_set_attack_mode;
    op_ship_chase_t ship_chase;
    op_ship_swap_captains_t ship_swap_captains;
    op_ship_move_crew_t ship_move_crew;
    op_ship_move_cutlasses_t ship_move_cutlasses;
    op_captain_gain_skill_t captain_gain_skill;
    op_captain_event_39_t captain_event_39;
    op_convoy_form_t convoy_form;
    op_convoy_disband_t convoy_disband;
    op_convoy_leave_t convoy_leave;
    op_convoy_join_t convoy_join;
    op_convoy_sell_goods_t convoy_sell_goods;
    op_convoy_buy_goods_t convoy_buy_goods;
    op_convoy_transfer_goods_t convoy_transfer_goods;
    op_convoy_move_t convoy_move;
    op_convoy_repair_t convoy_repair;
    op_expedition_start_t expedition_start;
    op_expedition_set_target_t expedition_set_target;
    op_convoy_depart_t convoy_depart;
    op_town_build_t town_build;
    op_town_build_raw_t town_build_raw;
    op_town_wall_start_t town_wall_start;
    op_building_complete_t building_complete;
    op_town_build_facility_t town_build_facility;
    op_building_demolish_t building_demolish;
    op_town_add_building_goods_t town_add_building_goods;
    op_building_auction_at_t building_auction_at;
    op_loan_take_t loan_take;
    op_loan_repay_t loan_repay;
    op_sched_answer_24_t sched_answer_24;
    op_ship_order_t ship_order;
    op_ship_rename_t ship_rename;
    op_ship_rename_append_t ship_rename_append;
    op_ship_order_cancel_t ship_order_cancel;
    op_church_give_food_t church_give_food;
    op_church_extend_t church_extend;
    op_church_donate_t church_donate;
    op_auction_bid_t auction_bid;
    op_auction_attend_t auction_attend;
    op_auction_set_limit_t auction_set_limit;
    op_ship_auction_t ship_auction;
    op_guild_join_t guild_join;
    op_auction_schedule_t auction_schedule;
    op_merchant_set_field4_t merchant_set_field4;
    op_sched_event_12_t sched_event_12;
    op_mission_deliver_t mission_deliver;
    op_building_auction_t building_auction;
    op_trader_contract_t trader_contract;
    op_merchant_move_home_t merchant_move_home;
    op_diet_vote_t diet_vote;
    op_town_militia_dismiss_t town_militia_dismiss;
    op_town_militia_recruit_t town_militia_recruit;
    op_councillor_bribe_t councillor_bribe;
    op_councillor_bribe_refused_t councillor_bribe_refused;
    op_town_set_watch_ship_t town_set_watch_ship;
    op_merchant_set_candidature_t merchant_set_candidature;
    op_town_set_mayor_t town_set_mayor;
    op_town_coffers_transfer_t town_coffers_transfer;
    op_council_motion_t council_motion;
    op_council_vote_t council_vote;
    op_diet_call_result_t diet_call_result;
    op_mission_accept_t mission_accept;
    op_informer_pay_t informer_pay;
    op_goods_receive_t goods_receive;
    op_pirate_hire_t pirate_hire;
    op_burglary_order_t burglary_order;
    op_weapons_dealer_buy_t weapons_dealer_buy;
    op_trader_contract_deliver_t trader_contract_deliver;
    op_tavern_talk_t tavern_talk;
    op_traveller_board_t traveller_board;
    op_mission_passenger_board_t mission_passenger_board;
    op_informer_mission_t informer_mission;
    op_town_armoury_move_t town_armoury_move;
    op_town_set_smith_ware_t town_set_smith_ware;
    op_office_sell_goods_t office_sell_goods;
    op_office_buy_goods_t office_buy_goods;
    op_business_set_load_t business_set_load;
    op_manager_set_order_t manager_set_order;
    op_arms_trade_t arms_trade;
    op_office_found_t office_found;
    op_manager_hire_t manager_hire;
    op_agreement_add_t agreement_add;
    op_wedding_schedule_t wedding_schedule;
    op_merchant_pay_schedule_7_t merchant_pay_schedule_7;
    op_office_set_byte_2e4_t office_set_byte_2e4;
    op_office_set_byte_2c7_t office_set_byte_2c7;
    op_sched_add_51_t sched_add_51;
    op_merchant_remove_t merchant_remove;
    op_office_lock_stock_t office_lock_stock;
    op_manager_set_skill_t manager_set_skill;
    op_route_activate_t route_activate;
    op_route_set_order_t route_set_order;
    op_route_edit_stop_t route_edit_stop;
    op_route_remove_stop_t route_remove_stop;
    op_route_create_t route_create;
    op_route_set_stop_flags_t route_set_stop_flags;
    op_letter_op_6e_t letter_op_6e;
    op_letter_remove_t letter_remove;
    op_letter_op_70_t letter_op_70;
    op_letter_free_t letter_free;
    op_sched_travel_23_t sched_travel_23;
    op_mission_answer_t mission_answer;
    op_agreement_end_t agreement_end;
    op_mission_take_t mission_take;
    op_loan_default_choice_t loan_default_choice;
    op_storm_spawn_t storm_spawn;
    op_informers_move_t informers_move;
    op_traveller_spawn_t traveller_spawn;
    op_loan_offer_set_t loan_offer_set;
    op_sched_add_28_t sched_add_28;
    op_sched_add_29_t sched_add_29;
    op_diet_schedule_t diet_schedule;
    op_ports_freeze_t ports_freeze;
    op_indictment_set_t indictment_set;
    op_indictment_add_t indictment_add;
    op_pirate_spawn_t pirate_spawn;
    op_sched_add_0_t sched_add_0;
    op_diet_call_special_t diet_call_special;
    op_mission_offer_add_t mission_offer_add;
    op_child_birth_t child_birth;
    op_town_pay_prince_t town_pay_prince;
    op_townext_give_goods_t townext_give_goods;
    op_townext_op_8a_t townext_op_8a;
    op_town_request_add_t town_request_add;
    op_town_request_remove_t town_request_remove;
    op_town_request_fulfil_t town_request_fulfil;
    op_siege_start_t siege_start;
    op_town_extra_tax_t town_extra_tax;
    op_siege_control_t siege_control;
    op_ship_boarded_t ship_boarded;
    op_battle_order_target_t battle_order_target;
    op_battle_order_heading_t battle_order_heading;
    op_battle_step_t battle_step;
    op_battle_order_move_t battle_order_move;
    op_battle_leave_t battle_leave;
    op_battle_order_byte_13e_t battle_order_byte_13e;
    op_battle_order_byte_148_t battle_order_byte_148;
    op_battle_start_t battle_start;
    op_battle_order_flag_20_t battle_order_flag_20;
    op_battle_order_flag_1_t battle_order_flag_1;
    op_battle_call_611309_t battle_call_611309;
    op_battle_call_6116a9_t battle_call_6116a9;
    op_lobby_set_player_t lobby_set_player;
    op_lobby_set_name_t lobby_set_name;
    op_lobby_set_slots_t lobby_set_slots;
    op_lobby_player_left_t lobby_player_left;
    op_lobby_set_merchants_t lobby_set_merchants;
    op_merchant_create_player_t merchant_create_player;
    op_lobby_take_merchant_t lobby_take_merchant;
    op_lobby_start_game_t lobby_start_game;
    op_merchant_set_first_name_t merchant_set_first_name;
    op_merchant_set_surname_t merchant_set_surname;
    op_world_init_map_t world_init_map;
    op_expedition_town_init_t expedition_town_init;
    op_town_node_add_t town_node_add;
    op_town_init_t town_init;
    op_names_set_town_t names_set_town;
    op_merchants_create_ai_t merchants_create_ai;
    op_merchants_create_ai_town_t merchants_create_ai_town;
    op_merchants_create_extra_t merchants_create_extra;
    op_fleet_create_t fleet_create;
    op_fleet_call_514d40_t fleet_call_514d40;
    op_merchant_pick_name_t merchant_pick_name;
    op_world_reset_t world_reset;
    op_sync_request_check_t sync_request_check;
    op_merchant_set_ship_group_t merchant_set_ship_group;
    op_save_game_t save_game;
    op_world_advance_t world_advance;
    op_session_player_loaded_t session_player_loaded;
    op_session_player_left_t session_player_left;
    op_speed_set_t speed_set;
    op_speed_step_t speed_step;
    op_campaign_set_entry_t campaign_set_entry;
    op_campaign_set_text_t campaign_set_text;
    op_chat_text_t chat_text;
    op_session_refused_t session_refused;
    op_ping_t ping;
    op_pong_t pong;
    op_debug_text_t debug_text;
    op_sync_check_t sync_check;
} op_data_t;

/* An operation: 20 bytes, submitted to the queue and run by every player's machine */
typedef struct op_t {
    uint32_t code;                          /* +0x0 op_code_t */
    op_data_t data;                         /* +0x4 */
} op_t;

/* Payload of a letter; which view applies depends on the code */
typedef union chronicle_data_t {
    uint8_t bytes[8];
    uint16_t words[4];
    uint32_t dwords[2];
} chronicle_data_t;

/* ---- classes: method tables. The number of arguments comes from the ret of the methods; a return value is
 * declared int32_t even where the method returns only al or nothing ---- */
/* CDrawable, 70 methods; every view class starts with them */
typedef struct view_vtbl_t {
    int32_t (__thiscall *delete)(struct view_t *self, int32_t a1);  /* +0x0 */
    int32_t (__thiscall *class_name)(struct view_t *self, int32_t a1);  /* +0x4 */
    int32_t (__thiscall *load)(struct view_t *self, int32_t a1, int32_t a2);  /* +0x8 */
    int32_t (__thiscall *load_section)(struct view_t *self, int32_t a1);  /* +0xc */
    int32_t (__thiscall *slot_10)(struct view_t *self, int32_t a1);  /* +0x10 */
    int32_t (__thiscall *get_link)(struct view_t *self);  /* +0x14 */
    int32_t (__thiscall *on_mouse)(struct view_t *self, int32_t a1, int32_t a2);  /* +0x18 */
    int32_t (__thiscall *on_key_down)(struct view_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x1c */
    int32_t (__thiscall *hit_test_point)(struct view_t *self, int32_t a1);  /* +0x20 */
    int32_t (__thiscall *hit_test)(struct view_t *self, int32_t a1);  /* +0x24 */
    int32_t (__thiscall *get_state)(struct view_t *self);  /* +0x28 */
    int32_t (__thiscall *set_state)(struct view_t *self, int32_t a1);  /* +0x2c */
    int32_t (__thiscall *get_previous_state)(struct view_t *self);  /* +0x30 */
    int32_t (__thiscall *set_enabled)(struct view_t *self, int32_t a1);  /* +0x34 */
    int32_t (__thiscall *is_enabled)(struct view_t *self);  /* +0x38 */
    int32_t (__thiscall *get_local_rect)(struct view_t *self, int32_t a1);  /* +0x3c */
    int32_t (__thiscall *get_size)(struct view_t *self, int32_t a1);  /* +0x40 */
    int32_t (__thiscall *get_width)(struct view_t *self);  /* +0x44 */
    int32_t (__thiscall *get_height)(struct view_t *self);  /* +0x48 */
    int32_t (__thiscall *set_size_xyz)(struct view_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x4c */
    int32_t (__thiscall *set_size_rect)(struct view_t *self, int32_t a1);  /* +0x50 */
    int32_t (__thiscall *set_size)(struct view_t *self, int32_t a1);  /* +0x54 */
    int32_t (__thiscall *set_width)(struct view_t *self, int32_t a1);  /* +0x58 */
    int32_t (__thiscall *set_height)(struct view_t *self, int32_t a1);  /* +0x5c */
    int32_t (__thiscall *get_position)(struct view_t *self, int32_t a1);  /* +0x60 */
    int32_t (__thiscall *set_position_xyz)(struct view_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x64 */
    int32_t (__thiscall *set_position)(struct view_t *self, int32_t a1);  /* +0x68 */
    int32_t (__thiscall *get_x)(struct view_t *self);  /* +0x6c */
    int32_t (__thiscall *get_y)(struct view_t *self);  /* +0x70 */
    int32_t (__thiscall *get_z)(struct view_t *self);  /* +0x74 */
    int32_t (__thiscall *set_offset_xy)(struct view_t *self, int32_t a1, int32_t a2);  /* +0x78 */
    int32_t (__thiscall *set_offset)(struct view_t *self, int32_t a1);  /* +0x7c */
    int32_t (__thiscall *get_offset_xy)(struct view_t *self, int32_t a1, int32_t a2);  /* +0x80 */
    int32_t (__thiscall *get_offset)(struct view_t *self, int32_t a1);  /* +0x84 */
    int32_t (__thiscall *get_offset_x)(struct view_t *self);  /* +0x88 */
    int32_t (__thiscall *get_offset_y)(struct view_t *self);  /* +0x8c */
    int32_t (__thiscall *get_tag)(struct view_t *self);  /* +0x90 */
    int32_t (__thiscall *set_tag)(struct view_t *self, int32_t a1);  /* +0x94 */
    int32_t (__thiscall *draw_at_origin)(struct view_t *self, int32_t a1);  /* +0x98 */
    int32_t (__thiscall *draw)(struct view_t *self, int32_t a1, int32_t a2, int32_t a3, int32_t a4);  /* +0x9c */
    int32_t (__thiscall *add_clip)(struct view_t *self, int32_t a1);  /* +0xa0 */
    int32_t (__thiscall *press)(struct view_t *self, int32_t a1);  /* +0xa4 */
    int32_t (__thiscall *release)(struct view_t *self, int32_t a1);  /* +0xa8 */
    int32_t (__thiscall *is_pressed)(struct view_t *self);  /* +0xac */
    int32_t (__thiscall *mouse_enter)(struct view_t *self, int32_t a1);  /* +0xb0 */
    int32_t (__thiscall *mouse_leave)(struct view_t *self, int32_t a1);  /* +0xb4 */
    int32_t (__thiscall *get_mouse_flags)(struct view_t *self);  /* +0xb8 */
    int32_t (__thiscall *take_focus)(struct view_t *self);  /* +0xbc */
    int32_t (__thiscall *drop_focus)(struct view_t *self);  /* +0xc0 */
    int32_t (__thiscall *has_focus)(struct view_t *self);  /* +0xc4 */
    int32_t (__thiscall *is_visible)(struct view_t *self);  /* +0xc8 */
    int32_t (__thiscall *set_visible)(struct view_t *self, int32_t a1);  /* +0xcc */
    int32_t (__thiscall *is_clean)(struct view_t *self);  /* +0xd0 */
    int32_t (__thiscall *invalidate)(struct view_t *self);  /* +0xd4 */
    int32_t (__thiscall *invalidate_rect)(struct view_t *self, int32_t a1);  /* +0xd8 */
    int32_t (__thiscall *post_draw)(struct view_t *self);  /* +0xdc */
    int32_t (__thiscall *set_dirty_rect)(struct view_t *self, int32_t a1);  /* +0xe0 */
    int32_t (__thiscall *get_dirty_rect)(struct view_t *self, int32_t a1);  /* +0xe4 */
    int32_t (__thiscall *get_flag_4a)(struct view_t *self);  /* +0xe8 */
    int32_t (__thiscall *set_flag_4a)(struct view_t *self, int32_t a1);  /* +0xec */
    int32_t (__thiscall *slot_f0)(struct view_t *self, int32_t a1);  /* +0xf0 */
    int32_t (__thiscall *tick)(struct view_t *self);  /* +0xf4 */
    int32_t (__thiscall *post_tick)(struct view_t *self);  /* +0xf8 */
    int32_t (__thiscall *get_tooltip_for_state)(struct view_t *self, int32_t a1, int32_t a2);  /* +0xfc */
    int32_t (__thiscall *get_tooltip)(struct view_t *self, int32_t a1);  /* +0x100 */
    int32_t (__thiscall *set_tooltip_id)(struct view_t *self, int32_t a1, int32_t a2);  /* +0x104 */
    int32_t (__thiscall *get_tooltip_id)(struct view_t *self, int32_t a1);  /* +0x108 */
    int32_t (__thiscall *get_current_tooltip_id)(struct view_t *self);  /* +0x10c */
    int32_t (__thiscall *get_tooltip_changed)(struct view_t *self);  /* +0x110 */
    int32_t (__thiscall *set_tooltip_changed)(struct view_t *self, int32_t a1);  /* +0x114 */
} view_vtbl_t;

/* CScreen */
typedef struct ui_screen_vtbl_t {
    int32_t (__thiscall *delete)(struct ui_screen_t *self, int32_t a1);  /* +0x0 */
    int32_t (__thiscall *class_name)(struct ui_screen_t *self, int32_t a1);  /* +0x4 */
    int32_t (__thiscall *load)(struct ui_screen_t *self, int32_t a1, int32_t a2);  /* +0x8 */
    int32_t (__thiscall *load_section)(struct ui_screen_t *self, int32_t a1);  /* +0xc */
    int32_t (__thiscall *slot_10)(struct ui_screen_t *self, int32_t a1);  /* +0x10 */
    int32_t (__thiscall *get_link)(struct ui_screen_t *self);  /* +0x14 */
    int32_t (__thiscall *on_mouse)(struct ui_screen_t *self, int32_t a1, int32_t a2);  /* +0x18 */
    int32_t (__thiscall *on_key_down)(struct ui_screen_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x1c */
    int32_t (__thiscall *hit_test_point)(struct ui_screen_t *self, int32_t a1);  /* +0x20 */
    int32_t (__thiscall *hit_test)(struct ui_screen_t *self, int32_t a1);  /* +0x24 */
    int32_t (__thiscall *get_state)(struct ui_screen_t *self);  /* +0x28 */
    int32_t (__thiscall *set_state)(struct ui_screen_t *self, int32_t a1);  /* +0x2c */
    int32_t (__thiscall *get_previous_state)(struct ui_screen_t *self);  /* +0x30 */
    int32_t (__thiscall *set_enabled)(struct ui_screen_t *self, int32_t a1);  /* +0x34 */
    int32_t (__thiscall *is_enabled)(struct ui_screen_t *self);  /* +0x38 */
    int32_t (__thiscall *get_local_rect)(struct ui_screen_t *self, int32_t a1);  /* +0x3c */
    int32_t (__thiscall *get_size)(struct ui_screen_t *self, int32_t a1);  /* +0x40 */
    int32_t (__thiscall *get_width)(struct ui_screen_t *self);  /* +0x44 */
    int32_t (__thiscall *get_height)(struct ui_screen_t *self);  /* +0x48 */
    int32_t (__thiscall *set_size_xyz)(struct ui_screen_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x4c */
    int32_t (__thiscall *set_size_rect)(struct ui_screen_t *self, int32_t a1);  /* +0x50 */
    int32_t (__thiscall *set_size)(struct ui_screen_t *self, int32_t a1);  /* +0x54 */
    int32_t (__thiscall *set_width)(struct ui_screen_t *self, int32_t a1);  /* +0x58 */
    int32_t (__thiscall *set_height)(struct ui_screen_t *self, int32_t a1);  /* +0x5c */
    int32_t (__thiscall *get_position)(struct ui_screen_t *self, int32_t a1);  /* +0x60 */
    int32_t (__thiscall *set_position_xyz)(struct ui_screen_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x64 */
    int32_t (__thiscall *set_position)(struct ui_screen_t *self, int32_t a1);  /* +0x68 */
    int32_t (__thiscall *get_x)(struct ui_screen_t *self);  /* +0x6c */
    int32_t (__thiscall *get_y)(struct ui_screen_t *self);  /* +0x70 */
    int32_t (__thiscall *get_z)(struct ui_screen_t *self);  /* +0x74 */
    int32_t (__thiscall *set_offset_xy)(struct ui_screen_t *self, int32_t a1, int32_t a2);  /* +0x78 */
    int32_t (__thiscall *set_offset)(struct ui_screen_t *self, int32_t a1);  /* +0x7c */
    int32_t (__thiscall *get_offset_xy)(struct ui_screen_t *self, int32_t a1, int32_t a2);  /* +0x80 */
    int32_t (__thiscall *get_offset)(struct ui_screen_t *self, int32_t a1);  /* +0x84 */
    int32_t (__thiscall *get_offset_x)(struct ui_screen_t *self);  /* +0x88 */
    int32_t (__thiscall *get_offset_y)(struct ui_screen_t *self);  /* +0x8c */
    int32_t (__thiscall *get_tag)(struct ui_screen_t *self);  /* +0x90 */
    int32_t (__thiscall *set_tag)(struct ui_screen_t *self, int32_t a1);  /* +0x94 */
    int32_t (__thiscall *draw_at_origin)(struct ui_screen_t *self, int32_t a1);  /* +0x98 */
    int32_t (__thiscall *draw)(struct ui_screen_t *self, int32_t a1, int32_t a2, int32_t a3, int32_t a4);  /* +0x9c */
    int32_t (__thiscall *add_clip)(struct ui_screen_t *self, int32_t a1);  /* +0xa0 */
    int32_t (__thiscall *press)(struct ui_screen_t *self, int32_t a1);  /* +0xa4 */
    int32_t (__thiscall *release)(struct ui_screen_t *self, int32_t a1);  /* +0xa8 */
    int32_t (__thiscall *is_pressed)(struct ui_screen_t *self);  /* +0xac */
    int32_t (__thiscall *mouse_enter)(struct ui_screen_t *self, int32_t a1);  /* +0xb0 */
    int32_t (__thiscall *mouse_leave)(struct ui_screen_t *self, int32_t a1);  /* +0xb4 */
    int32_t (__thiscall *get_mouse_flags)(struct ui_screen_t *self);  /* +0xb8 */
    int32_t (__thiscall *take_focus)(struct ui_screen_t *self);  /* +0xbc */
    int32_t (__thiscall *drop_focus)(struct ui_screen_t *self);  /* +0xc0 */
    int32_t (__thiscall *has_focus)(struct ui_screen_t *self);  /* +0xc4 */
    int32_t (__thiscall *is_visible)(struct ui_screen_t *self);  /* +0xc8 */
    int32_t (__thiscall *set_visible)(struct ui_screen_t *self, int32_t a1);  /* +0xcc */
    int32_t (__thiscall *is_clean)(struct ui_screen_t *self);  /* +0xd0 */
    int32_t (__thiscall *invalidate)(struct ui_screen_t *self);  /* +0xd4 */
    int32_t (__thiscall *invalidate_rect)(struct ui_screen_t *self, int32_t a1);  /* +0xd8 */
    int32_t (__thiscall *post_draw)(struct ui_screen_t *self);  /* +0xdc */
    int32_t (__thiscall *set_dirty_rect)(struct ui_screen_t *self, int32_t a1);  /* +0xe0 */
    int32_t (__thiscall *get_dirty_rect)(struct ui_screen_t *self, int32_t a1);  /* +0xe4 */
    int32_t (__thiscall *get_flag_4a)(struct ui_screen_t *self);  /* +0xe8 */
    int32_t (__thiscall *set_flag_4a)(struct ui_screen_t *self, int32_t a1);  /* +0xec */
    int32_t (__thiscall *slot_f0)(struct ui_screen_t *self, int32_t a1);  /* +0xf0 */
    int32_t (__thiscall *tick)(struct ui_screen_t *self);  /* +0xf4 */
    int32_t (__thiscall *post_tick)(struct ui_screen_t *self);  /* +0xf8 */
    int32_t (__thiscall *get_tooltip_for_state)(struct ui_screen_t *self, int32_t a1, int32_t a2);  /* +0xfc */
    int32_t (__thiscall *get_tooltip)(struct ui_screen_t *self, int32_t a1);  /* +0x100 */
    int32_t (__thiscall *set_tooltip_id)(struct ui_screen_t *self, int32_t a1, int32_t a2);  /* +0x104 */
    int32_t (__thiscall *get_tooltip_id)(struct ui_screen_t *self, int32_t a1);  /* +0x108 */
    int32_t (__thiscall *get_current_tooltip_id)(struct ui_screen_t *self);  /* +0x10c */
    int32_t (__thiscall *get_tooltip_changed)(struct ui_screen_t *self);  /* +0x110 */
    int32_t (__thiscall *set_tooltip_changed)(struct ui_screen_t *self, int32_t a1);  /* +0x114 */
    int32_t (__thiscall *enter)(struct ui_screen_t *self);  /* +0x118 */
    int32_t (__thiscall *run_modal)(struct ui_screen_t *self);  /* +0x11c */
    int32_t (__thiscall *message_loop)(struct ui_screen_t *self);  /* +0x120 */
    int32_t (__thiscall *clear_backbuffer)(struct ui_screen_t *self);  /* +0x124 */
    int32_t (__thiscall *leave)(struct ui_screen_t *self);  /* +0x128 */
    int32_t (__thiscall *on_frame)(struct ui_screen_t *self);  /* +0x12c */
    int32_t (__thiscall *render_3d)(struct ui_screen_t *self, int32_t a1);  /* +0x130 */
    int32_t (__thiscall *draw_tooltip)(struct ui_screen_t *self, int32_t a1);  /* +0x134 */
    int32_t (__thiscall *draw_tooltip_at)(struct ui_screen_t *self, int32_t a1, int32_t a2);  /* +0x138 */
    int32_t (__thiscall *on_left_down)(struct ui_screen_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x13c */
    int32_t (__thiscall *on_left_up)(struct ui_screen_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x140 */
    int32_t (__thiscall *on_right_down)(struct ui_screen_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x144 */
    int32_t (__thiscall *on_right_up)(struct ui_screen_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x148 */
    int32_t (__thiscall *on_mouse_move)(struct ui_screen_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x14c */
    int32_t (__thiscall *on_mouse_wheel)(struct ui_screen_t *self, int32_t a1, int32_t a2);  /* +0x150 */
    int32_t (__thiscall *focus_child_at)(struct ui_screen_t *self, int32_t a1, int32_t a2);  /* +0x154 */
    int32_t (__thiscall *clear_focus_child)(struct ui_screen_t *self, int32_t a1, int32_t a2);  /* +0x158 */
    int32_t (__thiscall *reset_input)(struct ui_screen_t *self);  /* +0x15c */
    int32_t (__thiscall *reset_input_b)(struct ui_screen_t *self);  /* +0x160 */
} ui_screen_vtbl_t;

/* CParchmentBase */
typedef struct ui_parchment_vtbl_t {
    int32_t (__thiscall *delete)(struct ui_parchment_t *self, int32_t a1);  /* +0x0 */
    int32_t (__thiscall *class_name)(struct ui_parchment_t *self, int32_t a1);  /* +0x4 */
    int32_t (__thiscall *load)(struct ui_parchment_t *self, int32_t a1, int32_t a2);  /* +0x8 */
    int32_t (__thiscall *load_section)(struct ui_parchment_t *self, int32_t a1);  /* +0xc */
    int32_t (__thiscall *slot_10)(struct ui_parchment_t *self, int32_t a1);  /* +0x10 */
    int32_t (__thiscall *get_link)(struct ui_parchment_t *self);  /* +0x14 */
    int32_t (__thiscall *on_mouse)(struct ui_parchment_t *self, int32_t a1, int32_t a2);  /* +0x18 */
    int32_t (__thiscall *on_key_down)(struct ui_parchment_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x1c */
    int32_t (__thiscall *hit_test_point)(struct ui_parchment_t *self, int32_t a1);  /* +0x20 */
    int32_t (__thiscall *hit_test)(struct ui_parchment_t *self, int32_t a1);  /* +0x24 */
    int32_t (__thiscall *get_state)(struct ui_parchment_t *self);  /* +0x28 */
    int32_t (__thiscall *set_state)(struct ui_parchment_t *self, int32_t a1);  /* +0x2c */
    int32_t (__thiscall *get_previous_state)(struct ui_parchment_t *self);  /* +0x30 */
    int32_t (__thiscall *set_enabled)(struct ui_parchment_t *self, int32_t a1);  /* +0x34 */
    int32_t (__thiscall *is_enabled)(struct ui_parchment_t *self);  /* +0x38 */
    int32_t (__thiscall *get_local_rect)(struct ui_parchment_t *self, int32_t a1);  /* +0x3c */
    int32_t (__thiscall *get_size)(struct ui_parchment_t *self, int32_t a1);  /* +0x40 */
    int32_t (__thiscall *get_width)(struct ui_parchment_t *self);  /* +0x44 */
    int32_t (__thiscall *get_height)(struct ui_parchment_t *self);  /* +0x48 */
    int32_t (__thiscall *set_size_xyz)(struct ui_parchment_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x4c */
    int32_t (__thiscall *set_size_rect)(struct ui_parchment_t *self, int32_t a1);  /* +0x50 */
    int32_t (__thiscall *set_size)(struct ui_parchment_t *self, int32_t a1);  /* +0x54 */
    int32_t (__thiscall *set_width)(struct ui_parchment_t *self, int32_t a1);  /* +0x58 */
    int32_t (__thiscall *set_height)(struct ui_parchment_t *self, int32_t a1);  /* +0x5c */
    int32_t (__thiscall *get_position)(struct ui_parchment_t *self, int32_t a1);  /* +0x60 */
    int32_t (__thiscall *set_position_xyz)(struct ui_parchment_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x64 */
    int32_t (__thiscall *set_position)(struct ui_parchment_t *self, int32_t a1);  /* +0x68 */
    int32_t (__thiscall *get_x)(struct ui_parchment_t *self);  /* +0x6c */
    int32_t (__thiscall *get_y)(struct ui_parchment_t *self);  /* +0x70 */
    int32_t (__thiscall *get_z)(struct ui_parchment_t *self);  /* +0x74 */
    int32_t (__thiscall *set_offset_xy)(struct ui_parchment_t *self, int32_t a1, int32_t a2);  /* +0x78 */
    int32_t (__thiscall *set_offset)(struct ui_parchment_t *self, int32_t a1);  /* +0x7c */
    int32_t (__thiscall *get_offset_xy)(struct ui_parchment_t *self, int32_t a1, int32_t a2);  /* +0x80 */
    int32_t (__thiscall *get_offset)(struct ui_parchment_t *self, int32_t a1);  /* +0x84 */
    int32_t (__thiscall *get_offset_x)(struct ui_parchment_t *self);  /* +0x88 */
    int32_t (__thiscall *get_offset_y)(struct ui_parchment_t *self);  /* +0x8c */
    int32_t (__thiscall *get_tag)(struct ui_parchment_t *self);  /* +0x90 */
    int32_t (__thiscall *set_tag)(struct ui_parchment_t *self, int32_t a1);  /* +0x94 */
    int32_t (__thiscall *draw_at_origin)(struct ui_parchment_t *self, int32_t a1);  /* +0x98 */
    int32_t (__thiscall *draw)(struct ui_parchment_t *self, int32_t a1, int32_t a2, int32_t a3, int32_t a4);  /* +0x9c */
    int32_t (__thiscall *add_clip)(struct ui_parchment_t *self, int32_t a1);  /* +0xa0 */
    int32_t (__thiscall *press)(struct ui_parchment_t *self, int32_t a1);  /* +0xa4 */
    int32_t (__thiscall *release)(struct ui_parchment_t *self, int32_t a1);  /* +0xa8 */
    int32_t (__thiscall *is_pressed)(struct ui_parchment_t *self);  /* +0xac */
    int32_t (__thiscall *mouse_enter)(struct ui_parchment_t *self, int32_t a1);  /* +0xb0 */
    int32_t (__thiscall *mouse_leave)(struct ui_parchment_t *self, int32_t a1);  /* +0xb4 */
    int32_t (__thiscall *get_mouse_flags)(struct ui_parchment_t *self);  /* +0xb8 */
    int32_t (__thiscall *take_focus)(struct ui_parchment_t *self);  /* +0xbc */
    int32_t (__thiscall *drop_focus)(struct ui_parchment_t *self);  /* +0xc0 */
    int32_t (__thiscall *has_focus)(struct ui_parchment_t *self);  /* +0xc4 */
    int32_t (__thiscall *is_visible)(struct ui_parchment_t *self);  /* +0xc8 */
    int32_t (__thiscall *set_visible)(struct ui_parchment_t *self, int32_t a1);  /* +0xcc */
    int32_t (__thiscall *is_clean)(struct ui_parchment_t *self);  /* +0xd0 */
    int32_t (__thiscall *invalidate)(struct ui_parchment_t *self);  /* +0xd4 */
    int32_t (__thiscall *invalidate_rect)(struct ui_parchment_t *self, int32_t a1);  /* +0xd8 */
    int32_t (__thiscall *post_draw)(struct ui_parchment_t *self);  /* +0xdc */
    int32_t (__thiscall *set_dirty_rect)(struct ui_parchment_t *self, int32_t a1);  /* +0xe0 */
    int32_t (__thiscall *get_dirty_rect)(struct ui_parchment_t *self, int32_t a1);  /* +0xe4 */
    int32_t (__thiscall *get_flag_4a)(struct ui_parchment_t *self);  /* +0xe8 */
    int32_t (__thiscall *set_flag_4a)(struct ui_parchment_t *self, int32_t a1);  /* +0xec */
    int32_t (__thiscall *slot_f0)(struct ui_parchment_t *self, int32_t a1);  /* +0xf0 */
    int32_t (__thiscall *tick)(struct ui_parchment_t *self);  /* +0xf4 */
    int32_t (__thiscall *post_tick)(struct ui_parchment_t *self);  /* +0xf8 */
    int32_t (__thiscall *get_tooltip_for_state)(struct ui_parchment_t *self, int32_t a1, int32_t a2);  /* +0xfc */
    int32_t (__thiscall *get_tooltip)(struct ui_parchment_t *self, int32_t a1);  /* +0x100 */
    int32_t (__thiscall *set_tooltip_id)(struct ui_parchment_t *self, int32_t a1, int32_t a2);  /* +0x104 */
    int32_t (__thiscall *get_tooltip_id)(struct ui_parchment_t *self, int32_t a1);  /* +0x108 */
    int32_t (__thiscall *get_current_tooltip_id)(struct ui_parchment_t *self);  /* +0x10c */
    int32_t (__thiscall *get_tooltip_changed)(struct ui_parchment_t *self);  /* +0x110 */
    int32_t (__thiscall *set_tooltip_changed)(struct ui_parchment_t *self, int32_t a1);  /* +0x114 */
    int32_t (__thiscall *close)(struct ui_parchment_t *self);  /* +0x118 */
    int32_t (__thiscall *can_close)(struct ui_parchment_t *self);  /* +0x11c */
    int32_t (__thiscall *show)(struct ui_parchment_t *self);  /* +0x120 */
    int32_t (__thiscall *sub_clip)(struct ui_parchment_t *self);  /* +0x124 */
} ui_parchment_vtbl_t;

/* CMenuBase */
typedef struct ui_menu_base_vtbl_t {
    int32_t (__thiscall *delete)(struct ui_menu_base_t *self, int32_t a1);  /* +0x0 */
    int32_t (__thiscall *class_name)(struct ui_menu_base_t *self, int32_t a1);  /* +0x4 */
    int32_t (__thiscall *load)(struct ui_menu_base_t *self, int32_t a1, int32_t a2);  /* +0x8 */
    int32_t (__thiscall *load_section)(struct ui_menu_base_t *self, int32_t a1);  /* +0xc */
    int32_t (__thiscall *slot_10)(struct ui_menu_base_t *self, int32_t a1);  /* +0x10 */
    int32_t (__thiscall *get_link)(struct ui_menu_base_t *self);  /* +0x14 */
    int32_t (__thiscall *on_mouse)(struct ui_menu_base_t *self, int32_t a1, int32_t a2);  /* +0x18 */
    int32_t (__thiscall *on_key_down)(struct ui_menu_base_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x1c */
    int32_t (__thiscall *hit_test_point)(struct ui_menu_base_t *self, int32_t a1);  /* +0x20 */
    int32_t (__thiscall *hit_test)(struct ui_menu_base_t *self, int32_t a1);  /* +0x24 */
    int32_t (__thiscall *get_state)(struct ui_menu_base_t *self);  /* +0x28 */
    int32_t (__thiscall *set_state)(struct ui_menu_base_t *self, int32_t a1);  /* +0x2c */
    int32_t (__thiscall *get_previous_state)(struct ui_menu_base_t *self);  /* +0x30 */
    int32_t (__thiscall *set_enabled)(struct ui_menu_base_t *self, int32_t a1);  /* +0x34 */
    int32_t (__thiscall *is_enabled)(struct ui_menu_base_t *self);  /* +0x38 */
    int32_t (__thiscall *get_local_rect)(struct ui_menu_base_t *self, int32_t a1);  /* +0x3c */
    int32_t (__thiscall *get_size)(struct ui_menu_base_t *self, int32_t a1);  /* +0x40 */
    int32_t (__thiscall *get_width)(struct ui_menu_base_t *self);  /* +0x44 */
    int32_t (__thiscall *get_height)(struct ui_menu_base_t *self);  /* +0x48 */
    int32_t (__thiscall *set_size_xyz)(struct ui_menu_base_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x4c */
    int32_t (__thiscall *set_size_rect)(struct ui_menu_base_t *self, int32_t a1);  /* +0x50 */
    int32_t (__thiscall *set_size)(struct ui_menu_base_t *self, int32_t a1);  /* +0x54 */
    int32_t (__thiscall *set_width)(struct ui_menu_base_t *self, int32_t a1);  /* +0x58 */
    int32_t (__thiscall *set_height)(struct ui_menu_base_t *self, int32_t a1);  /* +0x5c */
    int32_t (__thiscall *get_position)(struct ui_menu_base_t *self, int32_t a1);  /* +0x60 */
    int32_t (__thiscall *set_position_xyz)(struct ui_menu_base_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x64 */
    int32_t (__thiscall *set_position)(struct ui_menu_base_t *self, int32_t a1);  /* +0x68 */
    int32_t (__thiscall *get_x)(struct ui_menu_base_t *self);  /* +0x6c */
    int32_t (__thiscall *get_y)(struct ui_menu_base_t *self);  /* +0x70 */
    int32_t (__thiscall *get_z)(struct ui_menu_base_t *self);  /* +0x74 */
    int32_t (__thiscall *set_offset_xy)(struct ui_menu_base_t *self, int32_t a1, int32_t a2);  /* +0x78 */
    int32_t (__thiscall *set_offset)(struct ui_menu_base_t *self, int32_t a1);  /* +0x7c */
    int32_t (__thiscall *get_offset_xy)(struct ui_menu_base_t *self, int32_t a1, int32_t a2);  /* +0x80 */
    int32_t (__thiscall *get_offset)(struct ui_menu_base_t *self, int32_t a1);  /* +0x84 */
    int32_t (__thiscall *get_offset_x)(struct ui_menu_base_t *self);  /* +0x88 */
    int32_t (__thiscall *get_offset_y)(struct ui_menu_base_t *self);  /* +0x8c */
    int32_t (__thiscall *get_tag)(struct ui_menu_base_t *self);  /* +0x90 */
    int32_t (__thiscall *set_tag)(struct ui_menu_base_t *self, int32_t a1);  /* +0x94 */
    int32_t (__thiscall *draw_at_origin)(struct ui_menu_base_t *self, int32_t a1);  /* +0x98 */
    int32_t (__thiscall *draw)(struct ui_menu_base_t *self, int32_t a1, int32_t a2, int32_t a3, int32_t a4);  /* +0x9c */
    int32_t (__thiscall *add_clip)(struct ui_menu_base_t *self, int32_t a1);  /* +0xa0 */
    int32_t (__thiscall *press)(struct ui_menu_base_t *self, int32_t a1);  /* +0xa4 */
    int32_t (__thiscall *release)(struct ui_menu_base_t *self, int32_t a1);  /* +0xa8 */
    int32_t (__thiscall *is_pressed)(struct ui_menu_base_t *self);  /* +0xac */
    int32_t (__thiscall *mouse_enter)(struct ui_menu_base_t *self, int32_t a1);  /* +0xb0 */
    int32_t (__thiscall *mouse_leave)(struct ui_menu_base_t *self, int32_t a1);  /* +0xb4 */
    int32_t (__thiscall *get_mouse_flags)(struct ui_menu_base_t *self);  /* +0xb8 */
    int32_t (__thiscall *take_focus)(struct ui_menu_base_t *self);  /* +0xbc */
    int32_t (__thiscall *drop_focus)(struct ui_menu_base_t *self);  /* +0xc0 */
    int32_t (__thiscall *has_focus)(struct ui_menu_base_t *self);  /* +0xc4 */
    int32_t (__thiscall *is_visible)(struct ui_menu_base_t *self);  /* +0xc8 */
    int32_t (__thiscall *set_visible)(struct ui_menu_base_t *self, int32_t a1);  /* +0xcc */
    int32_t (__thiscall *is_clean)(struct ui_menu_base_t *self);  /* +0xd0 */
    int32_t (__thiscall *invalidate)(struct ui_menu_base_t *self);  /* +0xd4 */
    int32_t (__thiscall *invalidate_rect)(struct ui_menu_base_t *self, int32_t a1);  /* +0xd8 */
    int32_t (__thiscall *post_draw)(struct ui_menu_base_t *self);  /* +0xdc */
    int32_t (__thiscall *set_dirty_rect)(struct ui_menu_base_t *self, int32_t a1);  /* +0xe0 */
    int32_t (__thiscall *get_dirty_rect)(struct ui_menu_base_t *self, int32_t a1);  /* +0xe4 */
    int32_t (__thiscall *get_flag_4a)(struct ui_menu_base_t *self);  /* +0xe8 */
    int32_t (__thiscall *set_flag_4a)(struct ui_menu_base_t *self, int32_t a1);  /* +0xec */
    int32_t (__thiscall *slot_f0)(struct ui_menu_base_t *self, int32_t a1);  /* +0xf0 */
    int32_t (__thiscall *tick)(struct ui_menu_base_t *self);  /* +0xf4 */
    int32_t (__thiscall *post_tick)(struct ui_menu_base_t *self);  /* +0xf8 */
    int32_t (__thiscall *get_tooltip_for_state)(struct ui_menu_base_t *self, int32_t a1, int32_t a2);  /* +0xfc */
    int32_t (__thiscall *get_tooltip)(struct ui_menu_base_t *self, int32_t a1);  /* +0x100 */
    int32_t (__thiscall *set_tooltip_id)(struct ui_menu_base_t *self, int32_t a1, int32_t a2);  /* +0x104 */
    int32_t (__thiscall *get_tooltip_id)(struct ui_menu_base_t *self, int32_t a1);  /* +0x108 */
    int32_t (__thiscall *get_current_tooltip_id)(struct ui_menu_base_t *self);  /* +0x10c */
    int32_t (__thiscall *get_tooltip_changed)(struct ui_menu_base_t *self);  /* +0x110 */
    int32_t (__thiscall *set_tooltip_changed)(struct ui_menu_base_t *self, int32_t a1);  /* +0x114 */
    int32_t (__thiscall *open)(struct ui_menu_base_t *self, int32_t a1);  /* +0x118 */
    int32_t (__thiscall *render_offscreen)(struct ui_menu_base_t *self);  /* +0x11c */
    int32_t (__thiscall *roll_close)(struct ui_menu_base_t *self);  /* +0x120 */
    int32_t (__thiscall *roll_open)(struct ui_menu_base_t *self);  /* +0x124 */
    int32_t (__thiscall *on_closed)(struct ui_menu_base_t *self);  /* +0x128 */
    int32_t (__thiscall *on_opened)(struct ui_menu_base_t *self);  /* +0x12c */
    int32_t (__thiscall *place)(struct ui_menu_base_t *self);  /* +0x130 */
} ui_menu_base_vtbl_t;

/* CViperButton */
typedef struct ui_viper_button_vtbl_t {
    int32_t (__thiscall *delete)(struct ui_viper_button_t *self, int32_t a1);  /* +0x0 */
    int32_t (__thiscall *class_name)(struct ui_viper_button_t *self, int32_t a1);  /* +0x4 */
    int32_t (__thiscall *load)(struct ui_viper_button_t *self, int32_t a1, int32_t a2);  /* +0x8 */
    int32_t (__thiscall *load_section)(struct ui_viper_button_t *self, int32_t a1);  /* +0xc */
    int32_t (__thiscall *slot_10)(struct ui_viper_button_t *self, int32_t a1);  /* +0x10 */
    int32_t (__thiscall *get_link)(struct ui_viper_button_t *self);  /* +0x14 */
    int32_t (__thiscall *on_mouse)(struct ui_viper_button_t *self, int32_t a1, int32_t a2);  /* +0x18 */
    int32_t (__thiscall *on_key_down)(struct ui_viper_button_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x1c */
    int32_t (__thiscall *hit_test_point)(struct ui_viper_button_t *self, int32_t a1);  /* +0x20 */
    int32_t (__thiscall *hit_test)(struct ui_viper_button_t *self, int32_t a1);  /* +0x24 */
    int32_t (__thiscall *get_state)(struct ui_viper_button_t *self);  /* +0x28 */
    int32_t (__thiscall *set_state)(struct ui_viper_button_t *self, int32_t a1);  /* +0x2c */
    int32_t (__thiscall *get_previous_state)(struct ui_viper_button_t *self);  /* +0x30 */
    int32_t (__thiscall *set_enabled)(struct ui_viper_button_t *self, int32_t a1);  /* +0x34 */
    int32_t (__thiscall *is_enabled)(struct ui_viper_button_t *self);  /* +0x38 */
    int32_t (__thiscall *get_local_rect)(struct ui_viper_button_t *self, int32_t a1);  /* +0x3c */
    int32_t (__thiscall *get_size)(struct ui_viper_button_t *self, int32_t a1);  /* +0x40 */
    int32_t (__thiscall *get_width)(struct ui_viper_button_t *self);  /* +0x44 */
    int32_t (__thiscall *get_height)(struct ui_viper_button_t *self);  /* +0x48 */
    int32_t (__thiscall *set_size_xyz)(struct ui_viper_button_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x4c */
    int32_t (__thiscall *set_size_rect)(struct ui_viper_button_t *self, int32_t a1);  /* +0x50 */
    int32_t (__thiscall *set_size)(struct ui_viper_button_t *self, int32_t a1);  /* +0x54 */
    int32_t (__thiscall *set_width)(struct ui_viper_button_t *self, int32_t a1);  /* +0x58 */
    int32_t (__thiscall *set_height)(struct ui_viper_button_t *self, int32_t a1);  /* +0x5c */
    int32_t (__thiscall *get_position)(struct ui_viper_button_t *self, int32_t a1);  /* +0x60 */
    int32_t (__thiscall *set_position_xyz)(struct ui_viper_button_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x64 */
    int32_t (__thiscall *set_position)(struct ui_viper_button_t *self, int32_t a1);  /* +0x68 */
    int32_t (__thiscall *get_x)(struct ui_viper_button_t *self);  /* +0x6c */
    int32_t (__thiscall *get_y)(struct ui_viper_button_t *self);  /* +0x70 */
    int32_t (__thiscall *get_z)(struct ui_viper_button_t *self);  /* +0x74 */
    int32_t (__thiscall *set_offset_xy)(struct ui_viper_button_t *self, int32_t a1, int32_t a2);  /* +0x78 */
    int32_t (__thiscall *set_offset)(struct ui_viper_button_t *self, int32_t a1);  /* +0x7c */
    int32_t (__thiscall *get_offset_xy)(struct ui_viper_button_t *self, int32_t a1, int32_t a2);  /* +0x80 */
    int32_t (__thiscall *get_offset)(struct ui_viper_button_t *self, int32_t a1);  /* +0x84 */
    int32_t (__thiscall *get_offset_x)(struct ui_viper_button_t *self);  /* +0x88 */
    int32_t (__thiscall *get_offset_y)(struct ui_viper_button_t *self);  /* +0x8c */
    int32_t (__thiscall *get_tag)(struct ui_viper_button_t *self);  /* +0x90 */
    int32_t (__thiscall *set_tag)(struct ui_viper_button_t *self, int32_t a1);  /* +0x94 */
    int32_t (__thiscall *draw_at_origin)(struct ui_viper_button_t *self, int32_t a1);  /* +0x98 */
    int32_t (__thiscall *draw)(struct ui_viper_button_t *self, int32_t a1, int32_t a2, int32_t a3, int32_t a4);  /* +0x9c */
    int32_t (__thiscall *add_clip)(struct ui_viper_button_t *self, int32_t a1);  /* +0xa0 */
    int32_t (__thiscall *press)(struct ui_viper_button_t *self, int32_t a1);  /* +0xa4 */
    int32_t (__thiscall *release)(struct ui_viper_button_t *self, int32_t a1);  /* +0xa8 */
    int32_t (__thiscall *is_pressed)(struct ui_viper_button_t *self);  /* +0xac */
    int32_t (__thiscall *mouse_enter)(struct ui_viper_button_t *self, int32_t a1);  /* +0xb0 */
    int32_t (__thiscall *mouse_leave)(struct ui_viper_button_t *self, int32_t a1);  /* +0xb4 */
    int32_t (__thiscall *get_mouse_flags)(struct ui_viper_button_t *self);  /* +0xb8 */
    int32_t (__thiscall *take_focus)(struct ui_viper_button_t *self);  /* +0xbc */
    int32_t (__thiscall *drop_focus)(struct ui_viper_button_t *self);  /* +0xc0 */
    int32_t (__thiscall *has_focus)(struct ui_viper_button_t *self);  /* +0xc4 */
    int32_t (__thiscall *is_visible)(struct ui_viper_button_t *self);  /* +0xc8 */
    int32_t (__thiscall *set_visible)(struct ui_viper_button_t *self, int32_t a1);  /* +0xcc */
    int32_t (__thiscall *is_clean)(struct ui_viper_button_t *self);  /* +0xd0 */
    int32_t (__thiscall *invalidate)(struct ui_viper_button_t *self);  /* +0xd4 */
    int32_t (__thiscall *invalidate_rect)(struct ui_viper_button_t *self, int32_t a1);  /* +0xd8 */
    int32_t (__thiscall *post_draw)(struct ui_viper_button_t *self);  /* +0xdc */
    int32_t (__thiscall *set_dirty_rect)(struct ui_viper_button_t *self, int32_t a1);  /* +0xe0 */
    int32_t (__thiscall *get_dirty_rect)(struct ui_viper_button_t *self, int32_t a1);  /* +0xe4 */
    int32_t (__thiscall *get_flag_4a)(struct ui_viper_button_t *self);  /* +0xe8 */
    int32_t (__thiscall *set_flag_4a)(struct ui_viper_button_t *self, int32_t a1);  /* +0xec */
    int32_t (__thiscall *slot_f0)(struct ui_viper_button_t *self, int32_t a1);  /* +0xf0 */
    int32_t (__thiscall *tick)(struct ui_viper_button_t *self);  /* +0xf4 */
    int32_t (__thiscall *post_tick)(struct ui_viper_button_t *self);  /* +0xf8 */
    int32_t (__thiscall *get_tooltip_for_state)(struct ui_viper_button_t *self, int32_t a1, int32_t a2);  /* +0xfc */
    int32_t (__thiscall *get_tooltip)(struct ui_viper_button_t *self, int32_t a1);  /* +0x100 */
    int32_t (__thiscall *set_tooltip_id)(struct ui_viper_button_t *self, int32_t a1, int32_t a2);  /* +0x104 */
    int32_t (__thiscall *get_tooltip_id)(struct ui_viper_button_t *self, int32_t a1);  /* +0x108 */
    int32_t (__thiscall *get_current_tooltip_id)(struct ui_viper_button_t *self);  /* +0x10c */
    int32_t (__thiscall *get_tooltip_changed)(struct ui_viper_button_t *self);  /* +0x110 */
    int32_t (__thiscall *set_tooltip_changed)(struct ui_viper_button_t *self, int32_t a1);  /* +0x114 */
    int32_t (__thiscall *reset)(struct ui_viper_button_t *self);  /* +0x118 */
    int32_t (__thiscall *get_draw_state)(struct ui_viper_button_t *self);  /* +0x11c */
    int32_t (__thiscall *is_checked)(struct ui_viper_button_t *self);  /* +0x120 */
    int32_t (__thiscall *set_checked)(struct ui_viper_button_t *self, int32_t a1);  /* +0x124 */
    int32_t (__thiscall *get_text)(struct ui_viper_button_t *self);  /* +0x128 */
    int32_t (__thiscall *set_text_id)(struct ui_viper_button_t *self, int32_t a1);  /* +0x12c */
    int32_t (__thiscall *set_text)(struct ui_viper_button_t *self, int32_t a1);  /* +0x130 */
} ui_viper_button_vtbl_t;

/* Creatures of the town view, 20 methods; citizens add is_active (+0x50) */
typedef struct creature_vtbl_t {
    int32_t (__thiscall *delete)(struct creature_t *self, int32_t a1);  /* +0x0 */
    int32_t (__thiscall *unload)(struct creature_t *self);  /* +0x4 */
    int32_t (__thiscall *draw)(struct creature_t *self, int32_t a1);  /* +0x8 */
    int32_t (__thiscall *draw_shadow)(struct creature_t *self, int32_t a1);  /* +0xc */
    int32_t (__thiscall *load)(struct creature_t *self, int32_t a1);  /* +0x10 */
    int32_t (__thiscall *update)(struct creature_t *self);  /* +0x14 */
    int32_t (__thiscall *is_on_screen)(struct creature_t *self);  /* +0x18 */
    int32_t (__thiscall *invalidate)(struct creature_t *self);  /* +0x1c */
    int32_t (__thiscall *get_type)(struct creature_t *self);  /* +0x20 */
    int32_t (__thiscall *get_texture)(struct creature_t *self);  /* +0x24 */
    int32_t (__thiscall *get_frame)(struct creature_t *self, int32_t a1);  /* +0x28 */
    int32_t (__thiscall *get_position)(struct creature_t *self, int32_t a1);  /* +0x2c */
    int32_t (__thiscall *get_sort_y)(struct creature_t *self);  /* +0x30 */
    int32_t (__thiscall *get_height)(struct creature_t *self);  /* +0x34 */
    int32_t (__thiscall *slot_38)(struct creature_t *self);  /* +0x38 */
    int32_t (__thiscall *slot_3c)(struct creature_t *self);  /* +0x3c */
    int32_t (__thiscall *spawn)(struct creature_t *self, int32_t a1, int32_t a2, int32_t a3, int32_t a4, int32_t a5);  /* +0x40 */
    int32_t (__thiscall *despawn)(struct creature_t *self);  /* +0x44 */
    int32_t (__thiscall *set_position)(struct creature_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x48 */
    int32_t (__thiscall *get_template)(struct creature_t *self);  /* +0x4c */
} creature_vtbl_t;

/* Fighting creatures, 27 methods */
typedef struct fighter_vtbl_t {
    int32_t (__thiscall *delete)(struct creature_t *self, int32_t a1);  /* +0x0 */
    int32_t (__thiscall *unload)(struct creature_t *self);  /* +0x4 */
    int32_t (__thiscall *draw)(struct creature_t *self, int32_t a1);  /* +0x8 */
    int32_t (__thiscall *draw_shadow)(struct creature_t *self, int32_t a1);  /* +0xc */
    int32_t (__thiscall *load)(struct creature_t *self, int32_t a1);  /* +0x10 */
    int32_t (__thiscall *update)(struct creature_t *self);  /* +0x14 */
    int32_t (__thiscall *is_on_screen)(struct creature_t *self);  /* +0x18 */
    int32_t (__thiscall *invalidate)(struct creature_t *self);  /* +0x1c */
    int32_t (__thiscall *get_type)(struct creature_t *self);  /* +0x20 */
    int32_t (__thiscall *get_texture)(struct creature_t *self);  /* +0x24 */
    int32_t (__thiscall *get_frame)(struct creature_t *self, int32_t a1);  /* +0x28 */
    int32_t (__thiscall *get_position)(struct creature_t *self, int32_t a1);  /* +0x2c */
    int32_t (__thiscall *get_sort_y)(struct creature_t *self);  /* +0x30 */
    int32_t (__thiscall *get_height)(struct creature_t *self);  /* +0x34 */
    int32_t (__thiscall *slot_38)(struct creature_t *self);  /* +0x38 */
    int32_t (__thiscall *slot_3c)(struct creature_t *self);  /* +0x3c */
    int32_t (__thiscall *spawn)(struct creature_t *self, int32_t a1, int32_t a2, int32_t a3, int32_t a4, int32_t a5);  /* +0x40 */
    int32_t (__thiscall *despawn)(struct creature_t *self);  /* +0x44 */
    int32_t (__thiscall *set_position)(struct creature_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x48 */
    int32_t (__thiscall *get_template)(struct creature_t *self);  /* +0x4c */
    int32_t (__thiscall *draw_shadow_with)(struct creature_t *self, int32_t a1, int32_t a2);  /* +0x50 */
    int32_t (__thiscall *draw_with)(struct creature_t *self, int32_t a1, int32_t a2);  /* +0x54 */
    int32_t (__thiscall *choose_target)(struct creature_t *self, int32_t a1);  /* +0x58 */
    int32_t (__thiscall *can_enter_cell)(struct creature_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x5c */
    int32_t (__thiscall *is_visible)(struct creature_t *self, int32_t a1);  /* +0x60 */
    int32_t (__thiscall *filter_sequence)(struct creature_t *self, int32_t a1);  /* +0x64 */
    int32_t (__thiscall *get_fighter_kind)(struct creature_t *self);  /* +0x68 */
} fighter_vtbl_t;

/* Building sprites; terrain ends after free_overlays (32 methods), buildings after is_dimmed (34), farms have all 36 */
typedef struct sprite_vtbl_t {
    int32_t (__thiscall *delete)(struct sprite_t *self, int32_t a1);  /* +0x0 */
    int32_t (__thiscall *load_def_data)(struct sprite_t *self, int32_t a1, int32_t a2);  /* +0x4 */
    int32_t (__thiscall *load_overlay)(struct sprite_t *self, int32_t a1, int32_t a2);  /* +0x8 */
    int32_t (__thiscall *draw)(struct sprite_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0xc */
    int32_t (__thiscall *free_def)(struct sprite_t *self);  /* +0x10 */
    int32_t (__thiscall *draw_silhouette)(struct sprite_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x14 */
    int32_t (__thiscall *draw_ground)(struct sprite_t *self, int32_t a1, int32_t a2, int32_t a3, int32_t a4);  /* +0x18 */
    int32_t (__thiscall *draw_tinted)(struct sprite_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x1c */
    int32_t (__thiscall *invalidate)(struct sprite_t *self, int32_t a1, int32_t a2);  /* +0x20 */
    int32_t (__thiscall *get_shadow)(struct sprite_t *self);  /* +0x24 */
    int32_t (__thiscall *draw_shadow)(struct sprite_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x28 */
    int32_t (__thiscall *invalidate_shadow)(struct sprite_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x2c */
    int32_t (__thiscall *invalidate_frame)(struct sprite_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x30 */
    int32_t (__thiscall *load)(struct sprite_t *self, int32_t a1);  /* +0x34 */
    int32_t (__thiscall *animate)(struct sprite_t *self, int32_t a1, int32_t a2, int32_t a3);  /* +0x38 */
    int32_t (__thiscall *get_def_ref)(struct sprite_t *self);  /* +0x3c */
    int32_t (__thiscall *get_width)(struct sprite_t *self);  /* +0x40 */
    int32_t (__thiscall *get_height)(struct sprite_t *self);  /* +0x44 */
    int32_t (__thiscall *get_rows)(struct sprite_t *self);  /* +0x48 */
    int32_t (__thiscall *get_cols)(struct sprite_t *self);  /* +0x4c */
    int32_t (__thiscall *get_type)(struct sprite_t *self);  /* +0x50 */
    int32_t (__thiscall *get_frames)(struct sprite_t *self);  /* +0x54 */
    int32_t (__thiscall *get_tile_id)(struct sprite_t *self);  /* +0x58 */
    int32_t (__thiscall *get_texture)(struct sprite_t *self);  /* +0x5c */
    int32_t (__thiscall *get_construction_image)(struct sprite_t *self, int32_t a1);  /* +0x60 */
    int32_t (__thiscall *is_under_construction)(struct sprite_t *self);  /* +0x64 */
    int32_t (__thiscall *set_build_progress)(struct sprite_t *self, int32_t a1, int32_t a2, int32_t a3, int32_t a4, int32_t a5);  /* +0x68 */
    int32_t (__thiscall *get_built_height)(struct sprite_t *self);  /* +0x6c */
    int32_t (__thiscall *set_season)(struct sprite_t *self, int32_t a1);  /* +0x70 */
    int32_t (__thiscall *get_def)(struct sprite_t *self);  /* +0x74 */
    int32_t (__thiscall *alloc_overlays)(struct sprite_t *self, int32_t a1);  /* +0x78 */
    int32_t (__thiscall *free_overlays)(struct sprite_t *self, int32_t a1);  /* +0x7c */
    int32_t (__thiscall *is_animated)(struct sprite_t *self);  /* +0x80 */
    int32_t (__thiscall *is_dimmed)(struct sprite_t *self);  /* +0x84 */
    int32_t (__thiscall *set_variant)(struct sprite_t *self, int32_t a1);  /* +0x88 */
    int32_t (__thiscall *get_defs)(struct sprite_t *self, int32_t a1);  /* +0x8c */
} sprite_vtbl_t;

/* ---- records of the simulation ---- */
/* Goods and weapons of a town or an office, first member of both (ctor 0x52de70) */
typedef struct storage_t {
    uint16_t short_of_input;                /* +0x0 1 after a producer's inputs were cut by the stock */
    uint16_t f_2;                           /* +0x2 */
    int32_t stock[24];                      /* +0x4 Stock per good; 200 units per barrel, 2000 per load */
    int32_t consumption[24];                /* +0x64 Daily use by the businesses, per good, in units */
    int32_t production[24];                 /* +0xc4 Daily output of the businesses, per good, in units */
    int32_t ship_weapons[6];                /* +0x124 Ship weapons by type, in weight units (1000 light, 2000 heavy) */
    uint8_t gap_13c[384];
    int32_t cutlasses;                      /* +0x2bc Number of cutlasses */
} storage_t;

/* One of the 21 entries at town +0x840, one per kind of business (writer 0x50fff0) */
typedef struct facility_t {
    uint32_t f_0;                           /* +0x0 */
    uint16_t workers;                       /* +0x4 Workers per business of this kind ? */
    uint16_t f_6;                           /* +0x6 */
    uint16_t productivity;                  /* +0x8 Productivity factor, 1024 = normal */
    uint16_t f_a;                           /* +0xa */
    uint32_t f_c;                           /* +0xc */
} facility_t;

/* A building or wall piece of a town (array town +0x75c) */
typedef struct building_t {
    uint8_t row;                            /* +0x0 Map row: the first index of the tiles, drawn along the screen x */
    uint8_t column;                         /* +0x1 Map column: the second index, along the screen y */
    uint8_t owner;                          /* +0x2 Merchant index, 0xff and 0xfe for the town */
    uint8_t type;                           /* +0x3 Building type */
    uint16_t next;                          /* +0x4 Next entry of the chain, past the capacity at the end */
    uint8_t days_left;                      /* +0x6 Construction still to do, 0 when finished */
    uint8_t variant;                        /* +0x7 Direction or variant of the building */
} building_t;

/* Production modifier of a town, list at town +0x9b4 (writer 0x50fce0) */
typedef struct town_node_t {
    struct town_node_t *next;               /* +0x0 */
    uint32_t f_4;                           /* +0x4 */
    uint32_t f_8;                           /* +0x8 */
    uint16_t f_c;                           /* +0xc */
    uint16_t f_e;                           /* +0xe Compared with the shortage of the good, 0..1024 */
    uint8_t type;                           /* +0x10 Kind of business */
    uint8_t town;                           /* +0x11 */
    int16_t f_12;                           /* +0x12 */
} town_node_t;

/* Church of a town, town +0x794 (writer 0x4fe1e0) */
typedef struct church_t {
    int32_t donations;                      /* +0x0 Donation pool in gold */
    int32_t extension;                      /* +0x4 Gold given for the next extension */
    uint32_t f_8;                           /* +0x8 Gifts for the extension are taken only above 100 */
    uint8_t gap_c[3];
    uint8_t level;                          /* +0xf Extensions built, 0..3 */
} church_t;

/* Site map of a town or pirate nest (town +0x7a4; writer 0x4f9680) */
typedef struct town_map_t {
    uint8_t gap_0[4];
    int32_t rows;                           /* +0x4 */
    int32_t columns;                        /* +0x8 Row length of tiles */
    uint8_t ring_start[4][2];               /* +0xc Start (row, column) of the wall rings; outside the map = no such ring */
    uint8_t gap_14[72];
    uint8_t centers[4][2];                  /* +0x5c (x, y) pairs, the first the town centre: byte 0 is the screen column (0x58a4f0) and the first index of tiles (up to rows), byte 1 the second */
    uint8_t gap_64[4];
    uint8_t *tiles;                         /* +0x68 A byte of flags per map position, rows * columns */
} town_map_t;

/* An offer or application at the money lender (town +0x9c6) */
typedef struct loan_slot_t {
    uint8_t gap_0[3];
    uint8_t weeks;                          /* +0x3 Term in weeks, 0 = empty slot */
    uint16_t amount;                        /* +0x4 Base amount */
} loan_slot_t;

/* A town (array game_world.towns) */
typedef struct town_t {
    storage_t storage;                      /* +0x0 */
    uint8_t index;                          /* +0x2c0 The town's own index */
    uint8_t site;                           /* +0x2c1 Map site number of the town */
    uint8_t site_class;                     /* +0x2c2 Kind of the town (copy of game_world.town_class) */
    uint8_t f_2c3;                          /* +0x2c3 */
    uint8_t f_2c4;                          /* +0x2c4 Read and written as u16 with gap_2c5 at 0x4db7c0 */
    uint8_t gap_2c5[1];
    uint16_t f_2c6;                         /* +0x2c6 */
    uint32_t state_flags;                   /* +0x2c8 TOWN_F_* bits; bits 18..22 = the good the town asks for */
    uint32_t f_2cc;                         /* +0x2cc */
    uint32_t last_feast_tick;               /* +0x2d0 Tick of the last celebration with two or more goods */
    int32_t population;                     /* +0x2d4 All citizens */
    int32_t citizens_rich;                  /* +0x2d8 */
    int32_t citizens_wealthy;               /* +0x2dc */
    int32_t citizens_poor;                  /* +0x2e0 */
    int32_t citizens_beggars;               /* +0x2e4 Beggars, the source of ship crews and workers */
    uint8_t gap_2e8[12];
    uint32_t f_2f4;                         /* +0x2f4 Not identified */
    uint16_t f_2f8;                         /* +0x2f8 Not identified */
    uint8_t gap_2fa[2];
    uint16_t f_2fc;                         /* +0x2fc Not identified */
    uint8_t gap_2fe[2];
    int16_t mood_rich;                      /* +0x300 Satisfaction of the class ? */
    int16_t mood_wealthy;                   /* +0x302 Satisfaction of the class ? */
    int16_t mood_poor;                      /* +0x304 Satisfaction of the class ? */
    int16_t f_306;                          /* +0x306 */
    int16_t f_308;                          /* +0x308 */
    uint16_t f_30a;                         /* +0x30a Not identified */
    uint16_t f_30c;                         /* +0x30c Not identified */
    uint8_t gap_30e[2];
    int32_t citizen_demand[24];             /* +0x310 Daily use by the citizens per good, in units */
    int32_t f_370[24];                      /* +0x370 Per good */
    int32_t f_3d0[24];                      /* +0x3d0 Per good */
    int32_t f_430[24];                      /* +0x430 Per good */
    int32_t f_490[24];                      /* +0x490 Per good */
    int32_t price_threshold[24][4];         /* +0x4f0 Four rising stock levels per good, the corners of the price curve */
    int32_t departed_cargo[24];             /* +0x670 Goods taken away by ships, per good ? */
    uint32_t smith_ware;                    /* +0x6d0 Hand weapon (good 20..23) the smith makes, 0 none */
    uint8_t citizen_name_a[4];              /* +0x6d4 First name numbers of the four citizens of the council ? */
    uint8_t citizen_name_b[4];              /* +0x6d8 Surname numbers of the four citizens ? */
    uint8_t bribed_by[4];                   /* +0x6dc Merchant who has bribed each councillor, 0xff none */
    uint8_t citizen_f_6e0[4];               /* +0x6e0 */
    uint8_t citizen_rank[4];                /* +0x6e4 Rank of the four citizens */
    uint8_t f_6e8;                          /* +0x6e8 */
    uint8_t gap_6e9[3];
    uint8_t f_6ec;                          /* +0x6ec */
    uint8_t gap_6ed[3];
    uint8_t specialty;                      /* +0x6f0 Good sold with a surcharge of 15 %, 0xff none; also the good of a boycott */
    uint8_t mayor;                          /* +0x6f1 Merchant index of the mayor; an index past the merchants means a citizen */
    uint8_t f_6f2;                          /* +0x6f2 */
    uint8_t reelections;                    /* +0x6f3 Re-elections of the same mayor in a row */
    uint32_t trade_window_sum;              /* +0x6f4 Sum of the third coffer line over about 84 days */
    uint8_t head_tax;                       /* +0x6f8 Tax per head in percent; low byte of the dword whose upper 24 bits are the day stamp of trade_window_sum */
    uint8_t trade_window_stamp[3];          /* +0x6f9 */
    uint32_t next_council_tick;             /* +0x6fc Tick from which the council may put a motion of its own */
    int32_t coffers;                        /* +0x700 Gold in the town coffers */
    int32_t coffer_lines[11];               /* +0x704 Income (0..4) and expenses (5..10) of this month */
    int32_t coffer_lines_last[11];          /* +0x730 The same for the last month */
    struct building_t *buildings;           /* +0x75c Building entries */
    uint16_t building_free;                 /* +0x760 Head of the free entries */
    uint16_t building_head;                 /* +0x762 Head of the town's own buildings */
    uint16_t house_head;                    /* +0x764 Head of the chain searched for types 31 and 47 */
    uint16_t wall_site_head;                /* +0x766 Head of the wall pieces under construction */
    uint16_t wall_head;                     /* +0x768 Head of the wall pieces and towers */
    uint16_t f_76a;                         /* +0x76a */
    uint32_t build_flags;                   /* +0x76c Which town buildings exist; bit 0x100 = the town trades */
    uint8_t f_770;                          /* +0x770 */
    uint8_t f_771;                          /* +0x771 Finished chapels (building type 44) */
    uint8_t f_772;                          /* +0x772 */
    uint8_t f_773;                          /* +0x773 Finished hospitals (building type 41) */
    uint8_t f_774;                          /* +0x774 */
    uint8_t f_775;                          /* +0x775 */
    uint16_t building_cap;                  /* +0x776 Capacity of the building array */
    uint8_t f_778[6];                       /* +0x778 */
    uint8_t f_77e[6];                       /* +0x77e */
    uint16_t office_head;                   /* +0x784 First office in the town, linked by office.next_in_town */
    uint16_t f_786;                         /* +0x786 */
    uint8_t hospitals;                      /* +0x788 Despite the name the finished defence towers, building types 48..51 (0x524b70) */
    uint8_t f_789;                          /* +0x789 Finished wells (building type 40) */
    uint8_t f_78a;                          /* +0x78a */
    uint8_t f_78b;                          /* +0x78b */
    uint16_t f_78c;                         /* +0x78c */
    uint16_t f_78e;                         /* +0x78e */
    uint16_t f_790;                         /* +0x790 */
    uint16_t f_792;                         /* +0x792 */
    church_t church;                        /* +0x794 */
    town_map_t map;                         /* +0x7a4 */
    uint32_t yard_experience;               /* +0x810 Experience of the shipyard */
    uint32_t yard_work;                     /* +0x814 Hull points restored since the last weekly step */
    float yard_quality;                     /* +0x818 Running average of the value of the ships in the yard ? */
    uint16_t yard_build_head;               /* +0x81c Ships under construction, linked by ship.next */
    uint16_t yard_repair_head;              /* +0x81e Ships in repair, linked by ship.next */
    uint16_t yard_convoy_head;              /* +0x820 Convoys in the yard, linked by convoy.next */
    uint8_t gap_822[2];
    int8_t yard_level[8];                   /* +0x824 Highest ship level the yard builds, per ship type; negative = not at all ? */
    uint8_t informer;                       /* +0x82c Informer in the tavern: id 0..19, 0xff none */
    uint8_t f_82d;                          /* +0x82d */
    uint16_t tavern_head;                   /* +0x82e First person in the tavern, linked by captain.next */
    uint16_t trader_contracts[2];           /* +0x830 Scheduler indices of two delivery contracts, 0xffff none */
    uint8_t traveller_town;                 /* +0x834 Destination of the traveller */
    uint8_t f_835;                          /* +0x835 */
    uint16_t traveller_pay;                 /* +0x836 Gold the traveller pays */
    uint32_t traveller_deadline;            /* +0x838 Tick by which the traveller must arrive */
    uint8_t burglar;                        /* +0x83c 0xff present, the merchant while he talks, 0 none */
    uint8_t weapons_dealer;                 /* +0x83d 0xff present */
    uint8_t trader;                         /* +0x83e 0xff present, the merchant while he talks */
    uint8_t traveller;                      /* +0x83f 0xff present, the merchant while he talks or sails */
    facility_t facilities[21];              /* +0x840 One entry per kind of business */
    int32_t patrol_ship_value;              /* +0x990 Value of the patrol ship ? */
    uint16_t patrol_ship;                   /* +0x994 Ship in the town's service, 0xffff none ? */
    uint16_t arrivals;                      /* +0x996 Citizens who came since the last statistics entry */
    uint8_t militia[4];                     /* +0x998 Militia units of each kind */
    uint8_t militia_ordered[4];             /* +0x99c Militia units of each kind in training */
    uint16_t militia_allowed;               /* +0x9a0 Units the council has authorised */
    uint16_t auction;                       /* +0x9a2 Scheduler index of the open auction, 0xffff none */
    int16_t f_9a4[8];                       /* +0x9a4 */
    struct town_node_t *modifiers;          /* +0x9b4 Production modifiers */
    uint32_t ice;                           /* +0x9b8 Amount of ice in the harbour */
    uint8_t ice_level_last;                 /* +0x9bc Ice level of the day before */
    uint8_t ice_level;                      /* +0x9bd 1 open water, 2..5 rising, bit 0x80 frozen solid */
    uint8_t gap_9be[2];
    uint32_t ice_warning;                   /* +0x9c0 Ticks until the ice warning ends */
    uint8_t weather_flags;                  /* +0x9c4 1 chosen town of the rotation, 2 storm near, 4 ice warning */
    uint8_t gap_9c5[1];
    loan_slot_t loan_slots[6];              /* +0x9c6 0..2 offers to the player, 3..5 people who ask for a loan */
    uint8_t gap_9ea[2];
    uint32_t f_9ec;                         /* +0x9ec Not identified */
    uint8_t gap_9f0[8];
} town_t;

/* A trading office (array game_world.offices) */
typedef struct office_t {
    storage_t storage;                      /* +0x0 */
    uint32_t founded_tick;                  /* +0x2c0 Tick of the foundation */
    uint16_t merchant;                      /* +0x2c4 Owner, 0xffff = free slot */
    uint8_t town;                           /* +0x2c6 */
    uint8_t f_2c7;                          /* +0x2c7 */
    uint16_t next;                          /* +0x2c8 Next office of the merchant, or of the free list */
    uint16_t next_in_town;                  /* +0x2ca Next office of the town */
    uint16_t business_head;                 /* +0x2cc First business, linked by business.next */
    uint16_t building_head;                 /* +0x2ce First business building */
    uint16_t house_head;                    /* +0x2d0 First building of the second chain */
    uint16_t building_count;                /* +0x2d2 Business buildings */
    uint16_t house_count;                   /* +0x2d4 Buildings of the second chain */
    uint16_t manager_flags;                 /* +0x2d6 1 the administrator has orders */
    uint8_t f_2d8[6];                       /* +0x2d8 */
    uint16_t workers[3];                    /* +0x2de Staff of three kinds ? */
    uint8_t f_2e4[4];                       /* +0x2e4 */
    uint32_t other_goods;                   /* +0x2e8 Weapons and other wares in store, in units: "other goods" of the warehouse page */
    uint16_t capacity;                      /* +0x2ec Storage in loads; 0 while under construction */
    uint16_t f_2ee;                         /* +0x2ee */
    uint16_t f_2f0;                         /* +0x2f0 */
    uint16_t manager;                       /* +0x2f2 Administrator, an index into ships.captains; past the pool for none */
    int32_t manager_price_limit[24];        /* +0x2f4 Per good: < 0 buy at most, > 0 sell at least, 0 no action */
    int32_t manager_quantity[24];           /* +0x354 Per good: amount to buy up to or sell down to, in units */
    uint32_t locked_goods;                  /* +0x3b4 Bit per good: minimum store kept from automatic trade ships */
    float avg_price[24];                    /* +0x3b8 Average purchase price per good */
    int32_t f_418;                          /* +0x418 */
    int32_t f_41c;                          /* +0x41c */
    int32_t manager_balance;                /* +0x420 Purchases minus sales of the administrator in this week */
    int32_t manager_balance_last;           /* +0x424 */
    int32_t f_428;                          /* +0x428 */
    int32_t f_42c;                          /* +0x42c */
    int32_t f_430;                          /* +0x430 */
    int32_t f_434;                          /* +0x434 */
    int32_t rent;                           /* +0x438 Despite the name the property tax of this week */
    int32_t rent_last;                      /* +0x43c Property tax of last week */
    int32_t f_440;                          /* +0x440 */
    int32_t f_444;                          /* +0x444 */
    uint16_t staff;                         /* +0x448 Workers of all businesses here and of the office, as its page Total shows them */
    uint16_t staff_max;                     /* +0x44a The most there can be */
} office_t;

/* Reputation parts of a merchant in one town */
typedef struct merchant_town_rep_t {
    float stable;                           /* +0x0 From buildings; does not fade */
    float social;                           /* +0x4 From gifts and feasts; fades by 1 % a day */
    float favour;                           /* +0x8 From trade; fades by 1 % a day */
} merchant_town_rep_t;

/* Expedition knowledge of a merchant, merchant +0x4d8 (reset 0x534890) */
typedef struct known_towns_t {
    uint8_t f_0[48];                        /* +0x0 */
    uint8_t f_30[48];                       /* +0x30 */
    uint32_t known_mask;                    /* +0x60 Known Mediterranean towns, a bit per record */
} known_towns_t;

/* A merchant (array game_world.merchants) */
typedef struct merchant_t {
    int32_t gold;                           /* +0x0 */
    uint16_t f_4;                           /* +0x4 */
    uint8_t f_6;                            /* +0x6 */
    uint8_t f_7;                            /* +0x7 */
    uint16_t ai_flags;                      /* +0x8 0 for a human player; bit 4: never stands as mayor */
    uint16_t letter_head;                   /* +0xa First letter, an index into the chronicle pool */
    uint16_t office_head;                   /* +0xc First office, linked by office.next */
    uint16_t ship_head;                     /* +0xe First ship, linked by ship.next_of_merchant */
    int32_t birth_day;                      /* +0x10 Birth date as a day number ? */
    uint16_t title_points;                  /* +0x14 The high byte is read as a title level */
    int16_t notoriety;                      /* +0x16 Rises with crimes; the high byte lowers the reliability */
    uint8_t f_18;                           /* +0x18 */
    uint8_t home_town;                      /* +0x19 */
    uint8_t gender;                         /* +0x1a Bit 0 the sex (bit 7 of the saved rank byte) */
    uint8_t title_b;                        /* +0x1b Despite the name the number of captured ships he holds (0x5409eb, 0x5407f9) */
    uint8_t first_name;                     /* +0x1c First name number, bit 7 = a woman's name */
    uint8_t surname;                        /* +0x1d Surname number */
    uint8_t f_1e;                           /* +0x1e */
    uint8_t f_1f;                           /* +0x1f */
    int8_t escorted;                        /* +0x20 Foreign ships escorted to their port, -127..127 */
    uint8_t f_21;                           /* +0x21 Not identified */
    int16_t reliability;                    /* +0x22 Standing for contracts; the town hall refuses below 20 */
    uint8_t f_24;                           /* +0x24 */
    uint8_t f_25;                           /* +0x25 */
    uint8_t f_26;                           /* +0x26 Letter settings: bits 0..2 a sound, bits 3..5 a line for official, personal, trade letters */
    uint8_t f_27;                           /* +0x27 */
    uint32_t married_tick;                  /* +0x28 ? */
    uint32_t last_child_tick;               /* +0x2c ? */
    uint8_t f_30;                           /* +0x30 */
    uint8_t spouse_town;                    /* +0x31 Home town of the spouse, 0xff when single */
    uint8_t f_32;                           /* +0x32 */
    uint8_t f_33;                           /* +0x33 */
    uint16_t child_head;                    /* +0x34 First child, a captain index */
    uint8_t child_count;                    /* +0x36 */
    uint8_t alderman_score;                 /* +0x37 Candidate counter for the office of the Alderman */
    uint8_t f_38[8];                        /* +0x38 Letter settings: how long official, personal, trade letters are kept (0..5, k_letter_keep); [3] sound of events */
    uint8_t f_40[160];                      /* +0x40 */
    uint8_t f_e0;                           /* +0xe0 */
    uint8_t hideout;                        /* +0xe1 Pirate hideout found, 0xff none */
    uint8_t gap_e2[2];
    char *surname_text;                     /* +0xe4 */
    char *first_name_text;                  /* +0xe8 */
    uint16_t *path;                         /* +0xec Hand-set waypoints: capacity, count, then coordinate pairs ? */
    uint8_t town_sailors[40];               /* +0xf0 Sailors who would sign on, per town ? */
    uint32_t candidate;                     /* +0x118 Stands as mayor of the home town */
    merchant_town_rep_t town_rep[40];       /* +0x11c Reputation parts per town */
    float reputation[40];                   /* +0x2fc Reputation per town, rebuilt every day */
    uint8_t rank[40];                       /* +0x39c Social rank per town (rank_t) */
    float reputation_last[40];              /* +0x3c4 Reputation of the day before */
    float reputation_factor;                /* +0x464 Difficulty factor of reputation gains */
    uint32_t guild_mask;                    /* +0x468 Guild membership, bit per town */
    int32_t company_value;                  /* +0x46c Rebuilt every day */
    int32_t f_470;                          /* +0x470 Hold capacity of all his ships */
    int32_t f_474;                          /* +0x474 Sailors on all his ships */
    uint16_t f_478;                         /* +0x478 */
    uint16_t f_47a;                         /* +0x47a */
    int32_t ship_count;                     /* +0x47c Number of ships ? */
    int32_t week_wages;                     /* +0x480 Wages paid this week */
    int32_t f_484;                          /* +0x484 */
    int32_t week_rent;                      /* +0x488 Rent income of this week */
    int32_t f_48c;                          /* +0x48c */
    int32_t week_ship_costs;                /* +0x490 Ship costs of this week */
    int32_t f_494;                          /* +0x494 */
    int32_t f_498;                          /* +0x498 Debt still open, rebuilt each day (0x4d9080) */
    int32_t sales;                          /* +0x49c Goods sold by hand, in gold */
    int32_t purchases;                      /* +0x4a0 Goods bought by hand, in gold */
    int32_t f_4a4;                          /* +0x4a4 */
    int32_t f_4a8;                          /* +0x4a8 */
    int32_t repairs;                        /* +0x4ac Ship repairs, in gold */
    int32_t auto_sales;                     /* +0x4b0 Goods sold by administrators, routes and expeditions */
    int32_t auto_purchases;                 /* +0x4b4 Goods bought by administrators, routes and expeditions */
    int32_t misc_income;                    /* +0x4b8 */
    int32_t misc_spending;                  /* +0x4bc */
    int32_t f_4c0;                          /* +0x4c0 */
    int32_t f_4c4;                          /* +0x4c4 */
    int32_t escort_income;                  /* +0x4c8 Freight paid by foreign ships in his convoys */
    int32_t f_4cc;                          /* +0x4cc */
    int32_t f_4d0;                          /* +0x4d0 */
    int32_t office_wages;                   /* +0x4d4 Rent or wages booked per office and day ? */
    known_towns_t known_towns;              /* +0x4d8 Mediterranean towns he knows */
    int32_t f_53c;                          /* +0x53c */
    float load_factor_sum;                  /* +0x540 Sum of the load factors of all departures */
    uint16_t voyages;                       /* +0x544 Number of departures */
    uint8_t f_546;                          /* +0x546 */
    uint8_t f_547;                          /* +0x547 */
    uint16_t f_548[24][2];                  /* +0x548 Two values per good, start from the base price ? */
    uint16_t f_5a8[24][2];                  /* +0x5a8 Two values per good ? */
    uint32_t jailed_mask;                   /* +0x608 Towns where he may not trade, bit per town */
    uint16_t ship_group_len[10];            /* +0x60c Ships in each group (low 15 bits); bit 15 is a flag */
    uint8_t gap_620[4];
    uint16_t *ship_groups[10];              /* +0x624 Ship indices of each group */
    uint8_t gap_64c[4];
} merchant_t;

/* The businesses of one kind of an office (array game_world.businesses) */
typedef struct business_t {
    uint32_t productivity;                  /* +0x0 Factor, 1024 = normal */
    uint16_t workers;                       /* +0x4 Workers employed */
    uint8_t type;                           /* +0x6 Kind of business */
    uint8_t town;                           /* +0x7 */
    uint16_t next;                          /* +0x8 Next business of the office */
    uint16_t worker_cap;                    /* +0xa Workers that fit in the finished buildings */
    uint16_t worker_cap_all;                /* +0xc Workers that fit in all buildings */
    uint16_t f_e;                           /* +0xe */
    float load;                             /* +0x10 Capacity in use, 1.0 = 100 percent */
} business_t;

/* A person: captain, administrator, pirate or child (pool ships.captains) */
typedef struct captain_t {
    uint16_t next;                          /* +0x0 Next person of the list */
    uint8_t first_name;                     /* +0x2 First name number */
    uint8_t surname;                        /* +0x3 Surname number */
    uint32_t birth_tick;                    /* +0x4 */
    uint8_t kind;                           /* +0x8 Above 0x20 for a pirate */
    uint8_t skills[3];                      /* +0x9 Three skills */
    uint16_t wage;                          /* +0xc Daily wage in gold */
    uint8_t f_e;                            /* +0xe */
    uint8_t owner;                          /* +0xf Merchant he works for, 0xff when free */
} captain_t;

/* A solved sea route */
typedef struct route_t {
    point16_t *points;                      /* +0x0 */
    int32_t count;                          /* +0x4 */
} route_t;

/* A ship, or a storm in the same array (ships.ships) */
typedef struct ship_t {
    uint8_t merchant;                       /* +0x0 Owner, 0xff none, past the merchants for pirate fleets */
    uint8_t heading;                        /* +0x1 Sprite direction 0..15 */
    uint16_t storm_detour;                  /* +0x2 Waypoint of the last storm detour */
    uint16_t next_of_merchant;              /* +0x4 Next ship of the owner */
    uint16_t next;                          /* +0x6 Next ship of the list it is in (port, sea, convoy, yard, free) */
    uint16_t convoy;                        /* +0x8 Convoy index, 0xffff none */
    uint16_t order_prev;                    /* +0xa Previous entry of the list sorted by x */
    uint16_t order_next;                    /* +0xc Next entry of the list sorted by x */
    uint8_t type;                           /* +0xe ship_type_t */
    uint8_t level;                          /* +0xf Improvement level 0..2 */
    int32_t capacity;                       /* +0x10 Hold in units (200 per barrel) */
    int32_t max_health;                     /* +0x14 Hull points when whole */
    int32_t health;                         /* +0x18 Hull points; the build progress while under construction */
    fixed16_t x;                            /* +0x1c Sea position */
    fixed16_t y;                            /* +0x20 Sea position */
    struct route_t *route;                  /* +0x24 Current route, null for none */
    int32_t vx;                             /* +0x28 Speed per tick, 16.16 */
    int32_t vy;                             /* +0x2c Speed per tick, 16.16 */
    int32_t speed;                          /* +0x30 Speed, also the animation rate */
    uint16_t waypoint;                      /* +0x34 Current point of the route */
    uint8_t route_owned;                    /* +0x36 The route belongs to the ship and is freed with it */
    uint8_t prev_town;                      /* +0x37 */
    uint8_t dest_town;                      /* +0x38 */
    uint8_t town;                           /* +0x39 Current town, 0xff at sea */
    uint16_t chase_target;                  /* +0x3a Ship that this one follows, 0xffff none */
    uint16_t dirty;                         /* +0x3c Changes for the view (SHIP_DIRTY_*) */
    int16_t idle_age;                       /* +0x3e Grows by 256 per day in port up to 0x700, falls slowly at sea; scales how many sailors leave ?; the high byte is also the crew mood in boarding (0x61f1bf) */
    uint16_t crew;                          /* +0x40 Sailors on board */
    uint16_t captain;                       /* +0x42 Captain, an index into ships.captains; 0xffff none */
    uint32_t depart_tick;                   /* +0x44 Tick of the last departure */
    uint32_t eta_tick;                      /* +0x48 Tick of arrival; the price paid while under construction */
    int32_t f_4c;                           /* +0x4c */
    uint16_t target;                        /* +0x50 Ship marked for an attack, 0xffff none */
    uint16_t target_b;                      /* +0x52 Second mark */
    int32_t cargo[24];                      /* +0x54 Per good, in units */
    float avg_price[24];                    /* +0xb4 Average purchase price per good */
    int32_t cargo_value;                    /* +0x114 Cargo at purchase prices */
    int32_t load;                           /* +0x118 Cargo rounded up to whole barrels, in units */
    int32_t hold_used;                      /* +0x11c Hold taken by weapons, cutlasses and surplus crew, in units */
    int32_t weapon_strength;                /* +0x120 */
    int32_t route_income;                   /* +0x124 Income since the last route report */
    int32_t f_128;                          /* +0x128 */
    float load_factor_sum;                  /* +0x12c Sum of the load factors of the departures */
    uint16_t voyages;                       /* +0x130 Number of departures */
    uint16_t route_stop;                    /* +0x132 Current stop of the automatic route, an index into routes.stops */
    uint16_t status;                        /* +0x134 ship_status_t */
    uint8_t flags;                          /* +0x136 1 = the automatic route is on */
    uint8_t f_137;                          /* +0x137 */
    uint16_t delay;                         /* +0x138 Countdown of the current status in ticks */
    uint8_t f_13a;                          /* +0x13a */
    uint8_t ai_dest;                        /* +0x13b Destination chosen by the AI or a route */
    uint8_t weapon_slots[24];               /* +0x13c 0..5 weapon type, 6 second half of a heavy one, 7 no mount, 0xff empty */
    uint16_t cutlasses;                     /* +0x154 */
    uint8_t packages;                       /* +0x156 Packages of a delivery job, in loads */
    uint8_t passengers;                     /* +0x157 Travellers aboard */
    uint8_t pirate_fleet;                   /* +0x158 Index into ships.fleets for ships of a pirate fleet */
    uint8_t f_159;                          /* +0x159 */
    uint16_t f_15a;                         /* +0x15a */
    uint8_t attack_mode;                    /* +0x15c */
    uint8_t f_15d;                          /* +0x15d */
    uint16_t name;                          /* +0x15e Name number */
    char name_text[32];                     /* +0x160 Shown name, zero-terminated */
} ship_t;

/* A convoy (array ships.convoys) */
typedef struct convoy_t {
    uint8_t merchant;                       /* +0x0 Owner */
    uint8_t type_mask;                      /* +0x1 Kinds of ships in it, a bit each */
    uint16_t mission;                       /* +0x2 Scheduler index of the event the convoy belongs to, 0xffff none ? */
    int32_t capacity;                       /* +0x4 Hold of the owner's ships, in units */
    uint16_t next;                          /* +0x8 Next convoy of the list it is in */
    uint16_t ship_head;                     /* +0xa First ship, linked by ship.next */
    int32_t speed;                          /* +0xc Speed of the slowest ship */
    uint16_t leader;                        /* +0x10 The leading ship */
    uint16_t status;                        /* +0x12 ship_status_t */
    uint16_t flags;                         /* +0x14 2 all ships of one owner, 0x10 disband at the next port, 0x40 looks for a fight */
    uint16_t delay;                         /* +0x16 Countdown of the current status in ticks */
    uint32_t dirty;                         /* +0x18 Changes for the view; 0x100 hit by a storm */
    uint16_t town;                          /* +0x1c Current town */
    uint8_t prev_town;                      /* +0x1e */
    uint8_t dest_town;                      /* +0x1f */
    int32_t expedition_gold;                /* +0x20 Gold on board during an expedition, paid to the owner on docking */
    point16_t targets[4];                   /* +0x24 Destinations of an expedition, 0xffff unused */
    uint8_t target_flags[4];                /* +0x34 */
    uint16_t expedition_order;              /* +0x38 */
    uint8_t gap_3a[2];
} convoy_t;

/* A storm (ships.storms) */
typedef struct storm_t {
    uint16_t ship;                          /* +0x0 Entity in the ship array, 0xffff = free */
    uint16_t duration;                      /* +0x2 Ticks left; 8 per storm step */
    int16_t x;                              /* +0x4 Sea position */
    int16_t y;                              /* +0x6 */
    uint16_t type;                          /* +0x8 0, 1 summer (1 on days divisible by 9: it does nothing, quirk #147), 2 winter */
    uint16_t fade;                          /* +0xa Countdown of the storm's symbol */
} storm_t;

/* One of the five pirate fleets with its hideout (ships.fleets; writer 0x5137e0) */
typedef struct fleet_t {
    void *map;                              /* +0x0 Site map of the hideout, null for none ? */
    struct building_t *entries;             /* +0x4 Buildings of the hideout ? */
    uint16_t entry_count;                   /* +0x8 */
    uint16_t f_a;                           /* +0xa */
    uint16_t f_c;                           /* +0xc */
    uint8_t f_e;                            /* +0xe */
    uint8_t hideout_map;                    /* +0xf Low 2 bits: hideout map 0..3, the files 254.town .. 251.town */
    uint16_t f_10;                          /* +0x10 */
    uint16_t f_12;                          /* +0x12 */
    uint8_t f_14;                           /* +0x14 */
    uint8_t f_15;                           /* +0x15 */
    uint16_t f_16;                          /* +0x16 */
} fleet_t;

/* The container of all ships (0x6dd7a0) */
typedef struct ships_t {
    struct captain_t *captains;             /* +0x0 */
    struct ship_t *ships;                   /* +0x4 */
    struct convoy_t *convoys;               /* +0x8 */
    struct fleet_t *fleets[5];              /* +0xc The five pirate fleets */
    storm_t storms[16];                     /* +0x20 */
    uint16_t captain_free;                  /* +0xe0 First free person */
    uint16_t ship_free;                     /* +0xe2 First free ship */
    uint16_t convoy_free;                   /* +0xe4 First free convoy */
    uint16_t ship_free_b;                   /* +0xe6 Free ships that are used last */
    uint16_t port_head;                     /* +0xe8 Ships in port, linked by ship.next */
    uint16_t sea_head;                      /* +0xea Ships at sea, linked by ship.next */
    uint16_t convoy_head;                   /* +0xec Active convoys, linked by convoy.next */
    uint16_t f_ee;                          /* +0xee */
    uint16_t f_f0;                          /* +0xf0 */
    uint16_t captain_count;                 /* +0xf2 Allocated persons */
    uint16_t ship_count;                    /* +0xf4 Allocated ships */
    uint16_t convoy_count;                  /* +0xf6 Allocated convoys */
    uint16_t f_f8;                          /* +0xf8 */
    uint16_t f_fa;                          /* +0xfa */
    uint16_t f_fc;                          /* +0xfc */
    uint16_t f_fe;                          /* +0xfe */
    uint16_t player_ships_port;             /* +0x100 Ships of the local player in port */
    uint16_t player_ships_sea;              /* +0x102 */
    uint16_t player_convoys_port;           /* +0x104 */
    uint16_t player_convoys_sea;            /* +0x106 */
} ships_t;

/* A stop of an automatic route; the stops of a route form a ring */
typedef struct route_stop_t {
    uint16_t next;                          /* +0x0 Next stop */
    uint8_t town;                           /* +0x2 */
    uint8_t flags;                          /* +0x3 1 repair here, 4 report */
    uint8_t goods[24];                      /* +0x4 Order in which the goods are handled */
    int32_t price_limit[24];                /* +0x1c < 0 buy at most, > 0 sell at least, 0 no action */
    int32_t quantity[24];                   /* +0x7c Amount per good, in units */
} route_stop_t;

/* The pool of route stops (0x6dd728) */
typedef struct routes_t {
    uint16_t free_head;                     /* +0x0 */
    uint16_t count;                         /* +0x2 Allocated stops */
    struct route_stop_t *stops;             /* +0x4 */
} routes_t;

/* A letter or an entry of the chronicle */
typedef struct chronicle_rec_t {
    uint8_t day;                            /* +0x0 Day of the month */
    uint8_t month;                          /* +0x1 Month; bit 7 = unread, bit 6 = hot seat: not announced yet */
    uint16_t year;                          /* +0x2 */
    uint8_t code;                           /* +0x4 Letter code */
    uint8_t town;                           /* +0x5 Town the letter is about */
    uint16_t next;                          /* +0x6 Next letter of the merchant */
    chronicle_data_t data;                  /* +0x8 */
} chronicle_rec_t;

/* The pool of letters (0x6dd730) */
typedef struct chronicle_t {
    struct chronicle_rec_t *recs;           /* +0x0 */
    uint16_t free_head;                     /* +0x4 */
    uint16_t count;                         /* +0x6 Allocated records */
    uint16_t trim_age;                      /* +0x8 ? */
    uint16_t f_a;                           /* +0xa */
} chronicle_t;

/* The scheduler (0x6dd73c) */
typedef struct sched_t {
    sched_rec_t *recs;                      /* +0x0 */
    int32_t running;                        /* +0x4 1 while events are handled; a handler clears it around an insertion */
    uint16_t due_head;                      /* +0x8 Record that is due next */
    uint16_t free_head;                     /* +0xa */
    uint16_t count;                         /* +0xc Allocated records */
    uint8_t gap_e[2];
} sched_t;

/* A notice at the town hall */
typedef struct notice_t {
    uint8_t town;                           /* +0x0 Town that offers, past the towns = empty */
    uint8_t good;                           /* +0x1 */
    uint8_t kind;                           /* +0x2 0 price guarantee, 1 bonus */
    uint8_t amount;                         /* +0x3 Loads */
    uint32_t deadline;                      /* +0x4 Tick by which the goods must arrive */
    uint16_t price;                         /* +0x8 Gold per load */
    uint8_t gap_a[2];
} notice_t;

/* Which merchants have an office where, and the state of the towns in the last 16 days (0x6de588) */
typedef struct presence_t {
    uint32_t town_flags[40][16];            /* +0x0 town.state_flags of the last 16 days per town, the source of news that travel */
    uint8_t merchant[8];                    /* +0xa00 Merchant in each of the eight slots, 0xff free */
    uint8_t *news_age[8];                   /* +0xa08 Per slot the age of the news from each of 40 towns in days, 0..15 */
} presence_t;

/* State of a Mediterranean town (game_world.expedition_towns) */
typedef struct expedition_town_t {
    uint8_t offered[2];                     /* +0x0 Goods it sells */
    uint8_t wanted[2];                      /* +0x2 Goods it buys */
    uint8_t chart_slot;                     /* +0x4 */
    uint8_t kind;                           /* +0x5 */
    uint8_t discoverer;                     /* +0x6 Merchant who found it, 0xff none */
    uint8_t gap_7[1];
    uint32_t discovery_tick;                /* +0x8 */
    int32_t offered_stock[2];               /* +0xc */
    int32_t demand_filled[2];               /* +0x14 */
    uint32_t contract_count;                /* +0x1c */
    uint32_t contracts_alloc;               /* +0x20 */
    void *contracts;                        /* +0x24 List of the delivery contracts */
    uint32_t contracts_size;                /* +0x28 */
} expedition_town_t;

/* An agreement between two merchants (list game_world.agreements) */
typedef struct agreement_t {
    struct agreement_t *next;               /* +0x0 */
    uint32_t key;                           /* +0x4 */
    int32_t gold;                           /* +0x8 Gold to be paid */
    uint8_t merchant_a;                     /* +0xc */
    uint8_t merchant_b;                     /* +0xd */
    uint8_t f_e;                            /* +0xe */
    uint8_t kind;                           /* +0xf What the agreement moves */
    uint16_t ship;                          /* +0x10 Ship of an agreement of kind 1 (kind 2 reads the dword, kind 0 the word at +0x12) */
    uint16_t amount;                        /* +0x12 */
} agreement_t;

/* The game world (0x6de4a0) */
typedef struct game_world_t {
    uint8_t day;                            /* +0x0 Day of the month, 1-based; the first four bytes are also read as one date dword */
    uint8_t month;                          /* +0x1 0 = January */
    uint16_t year;                          /* +0x2 */
    uint16_t day_of_year;                   /* +0x4 0-based */
    uint16_t business_count;                /* +0x6 Allocated businesses */
    uint16_t office_count;                  /* +0x8 Allocated offices, the end marker of the office chains */
    uint16_t merchant_count;                /* +0xa */
    uint32_t start_date;                    /* +0xc ? */
    int32_t town_count;                     /* +0x10 */
    uint32_t tick;                          /* +0x14 Game clock, 256 ticks a day */
    uint8_t town_site[40];                  /* +0x18 Map site number of every town */
    uint8_t town_class[40];                 /* +0x40 Kind of every town */
    struct town_t *towns;                   /* +0x68 */
    uint8_t *town_distance;                 /* +0x6c Matrix town_count x town_count */
    struct business_t *businesses;          /* +0x70 */
    struct office_t *offices;               /* +0x74 */
    struct merchant_t *merchants;           /* +0x78 */
    uint16_t business_free;                 /* +0x7c First free business */
    uint16_t office_free;                   /* +0x7e First free office */
    uint16_t f_80;                          /* +0x80 */
    uint8_t gap_82[2];
    uint32_t f_84;                          /* +0x84 */
    uint8_t f_88;                           /* +0x88 */
    uint8_t f_89;                           /* +0x89 */
    uint8_t one_player;                     /* +0x8a 1 in a single game without events ? */
    uint8_t f_8b;                           /* +0x8b */
    uint8_t f_8c;                           /* +0x8c Overall difficulty, 0 Shopkeeper .. 4 Patrician; church donations up to 12000 * (level + 1) */
    uint8_t alderman;                       /* +0x8d Merchant who is Alderman, past the merchants = a citizen */
    uint8_t alderman_town;                  /* +0x8e */
    uint8_t f_8f;                           /* +0x8f Town chosen by the weather rotation */
    notice_t notices[7];                    /* +0x90 */
    struct agreement_t *agreements;         /* +0xe4 */
    presence_t presence;                    /* +0xe8 */
    expedition_town_t expedition_towns[16]; /* +0xb10 Fifteen are used and saved */
} game_world_t;

/* The price formula object (0x6de3d8; set up by 0x52e060) */
typedef struct price_model_t {
    float inverse_price[24];                /* +0x0 1 / base price per good */
    float f_60;                             /* +0x60 Constant 0.9362 */
    float scarcity;                         /* +0x64 Price factor of a good the town has run out of: 2.2, 2.0 or 1.8 by difficulty */
    float inverse_price_b[24];              /* +0x68 The same table again */
} price_model_t;

/* A block of operations */
typedef struct op_block_t {
    uint8_t f_0[14];                        /* +0x0 */
    uint16_t count;                         /* +0xe Operations in it, at most 52 */
    op_t ops[52];                           /* +0x10 */
    struct op_block_t *next;                /* +0x420 Overflow block */
} op_block_t;

/* A player of a network game ? */
typedef struct connection_t {
    uint8_t f_0[36];                        /* +0x0 */
} connection_t;

/* Operation queue, clock and network session (0x6df2f0) */
typedef struct session_t {
    uint32_t flags;                         /* +0x0 0xc network game, 0x10 running */
    uint32_t f_4;                           /* +0x4 */
    uint32_t f_8;                           /* +0x8 */
    void *map_info;                         /* +0xc Descriptor of a free map (.gmf) ? */
    uint32_t f_10;                          /* +0x10 */
    void *net_main;                         /* +0x14 Main state sent to the other players */
    void *net_stats;                        /* +0x18 Statistics sent to the other players */
    uint32_t net_main_size;                 /* +0x1c */
    uint32_t net_stats_size;                /* +0x20 */
    uint32_t f_24;                          /* +0x24 */
    uint32_t f_28;                          /* +0x28 */
    int32_t player_slot;                    /* +0x2c Connection slot of this machine: 0 server or single game, -1 none */
    uint32_t f_30;                          /* +0x30 */
    uint8_t gap_34[4];
    uint32_t f_38;                          /* +0x38 */
    uint32_t f_3c;                          /* +0x3c */
    uint32_t f_40;                          /* +0x40 */
    struct connection_t *connections;       /* +0x44 */
    op_block_t submit;                      /* +0x48 Receives the submitted operations */
    uint32_t f_46c;                         /* +0x46c */
    uint32_t f_470;                         /* +0x470 */
    op_block_t drain;                       /* +0x474 Is being executed */
    uint32_t f_898;                         /* +0x898 */
    uint8_t gap_89c[56];
    uint32_t ms_per_tick;                   /* +0x8d4 Milliseconds of real time per tick */
    uint32_t ff_ms_per_tick;                /* +0x8d8 The same in fast forward */
    uint32_t f_8dc;                         /* +0x8dc */
    uint32_t f_8e0;                         /* +0x8e0 */
    uint8_t gap_8e4[28];
    uint32_t f_900;                         /* +0x900 */
    uint32_t f_904;                         /* +0x904 */
    uint32_t f_908;                         /* +0x908 */
    uint32_t f_90c;                         /* +0x90c */
    uint32_t f_910;                         /* +0x910 */
    int32_t ticking;                        /* +0x914 1 while the world simulates */
    uint32_t f_918;                         /* +0x918 */
    uint32_t f_91c;                         /* +0x91c */
    uint32_t f_920;                         /* +0x920 */
    uint32_t local_merchant;                /* +0x924 Merchant of the local player */
    int32_t skip_day;                       /* +0x928 1 = hot-seat day mode: with nothing in flight, one operation advances a whole day */
    int32_t speed_mode;                     /* +0x92c 0 normal, 1 fast forward, 2 sea battle in the view */
    uint32_t f_930;                         /* +0x930 */
    uint32_t f_934;                         /* +0x934 */
    uint32_t f_938;                         /* +0x938 */
    uint32_t f_93c;                         /* +0x93c */
    uint32_t next_autosave_ms;              /* +0x940 */
    uint32_t autosave_interval_ms;          /* +0x944 */
    uint8_t gap_948[88];
} session_t;

/* The name pools (0x6ddaa0) */
typedef struct names_t {
    void *f_0;                              /* +0x0 */
    void *f_4;                              /* +0x4 */
    void *f_8;                              /* +0x8 */
    uint8_t gap_c[156];
    char *list_a;                           /* +0xa8 Three pools of custom names */
    char *list_b;                           /* +0xac */
    char *list_c;                           /* +0xb0 */
    char *ship_names;                       /* +0xb4 Standard ship names */
    char *extra_names;                      /* +0xb8 Ship names of the scenario */
    uint16_t *list_a_offsets;               /* +0xbc */
    uint16_t *list_b_offsets;               /* +0xc0 */
    uint16_t *list_c_offsets;               /* +0xc4 */
    uint16_t *ship_name_offsets;            /* +0xc8 */
    uint16_t *extra_name_offsets;           /* +0xcc */
    uint16_t list_a_count;                  /* +0xd0 */
    uint16_t list_b_count;                  /* +0xd2 */
    uint16_t f_d4;                          /* +0xd4 */
    uint16_t list_c_count;                  /* +0xd6 */
    uint16_t ship_name_count;               /* +0xd8 Standard names */
    uint16_t name_count;                    /* +0xda Standard and extra names */
    uint16_t name_capacity;                 /* +0xdc */
    uint8_t gap_de[2];
    uint32_t f_e0;                          /* +0xe0 */
    uint32_t f_e4;                          /* +0xe4 */
} names_t;

/* A possible town site on the sea map (table 0x6ddbb0, 40 entries) */
typedef struct map_site_t {
    int32_t x;                              /* +0x0 Position of the town */
    int32_t y;                              /* +0x4 */
    uint8_t gap_8[8];
    int32_t region;                         /* +0x10 */
    uint8_t gap_14[32];
} map_site_t;

/* One sample of a merchant's statistics */
typedef struct stat_entry_t {
    float f_0[27];                          /* +0x0 Values, the first dword the tick ? */
    struct stat_entry_t *prev;              /* +0x6c Neighbour in the ring of samples */
} stat_entry_t;

/* The statistics of a merchant (chain stats.merchants; saved by 0x54cbd0) */
typedef struct stat_merchant_t {
    uint16_t merchant;                      /* +0x0 */
    uint16_t f_2;                           /* +0x2 */
    uint8_t f_4;                            /* +0x4 */
    uint8_t f_5;                            /* +0x5 */
    uint16_t extra_count;                   /* +0x6 Samples in the extra chain */
    stat_entry_t recent[32];                /* +0x8 */
    stat_entry_t medium[24];                /* +0xe08 */
    stat_entry_t old[24];                   /* +0x1888 */
    struct stat_entry_t *extra;             /* +0x2308 */
    struct stat_merchant_t *next;           /* +0x230c */
} stat_merchant_t;

/* The statistics of the merchants and towns (0x6dfc90) */
typedef struct stats_t {
    uint16_t f_0;                           /* +0x0 */
    uint16_t f_2;                           /* +0x2 */
    uint16_t f_4;                           /* +0x4 */
    uint16_t f_6;                           /* +0x6 */
    uint16_t f_8;                           /* +0x8 */
    uint16_t merchant_count;                /* +0xa Records in the merchant chain */
    void *lists[4];                         /* +0xc Chains of 516-byte town samples */
    struct stat_merchant_t *merchants;      /* +0x1c */
    uint8_t f_20[4];                        /* +0x20 */
} stats_t;

/* ---- battles, sieges, the town view and the user interface ---- */
/* Units and their collision boxes, base of battles and of the harbour view (ctor 0x618f10) */
typedef struct unit_set_t {
    void *vtable;                           /* +0x0 Virtual table; slot 0 = collide(box a, box b) */
    struct battle_unit_t **units;           /* +0x4 Unit pointers by slot */
    uint16_t *unit_prev;                    /* +0x8 Previous slot in the list */
    uint16_t *unit_next;                    /* +0xc Next slot in the list; also links the free slots */
    uint16_t unit_first;                    /* +0x10 First used slot, 0xffff none (battle: first unit of side 0) */
    uint16_t unit_free;                     /* +0x12 First free slot */
    uint16_t unit_count;                    /* +0x14 Number of units */
    uint16_t unit_capacity;                 /* +0x16 Length of the unit tables */
    uint8_t *box_type;                      /* +0x18 Box types: 0 ship hull, 1 shot, 2 rock, 3 shoal, 4 / 5 zone to steer around a rock / shoal, 6 zone around a ship, 8 harbour tower */
    uint16_t *box_owner;                    /* +0x1c Index of the unit, shot, obstacle or tower the box belongs to */
    uint16_t box_free;                      /* +0x20 First free box */
    uint8_t gap_22[2];
    uint16_t *box_free_next;                /* +0x24 Next free box */
    int16_t *box_x;                         /* +0x28 x edges, two per box (low, high) */
    uint16_t *edge_x_next;                  /* +0x2c Next edge in the order of x, two per box */
    uint16_t *edge_x_prev;                  /* +0x30 Previous edge in the order of x */
    uint16_t edge_x_first;                  /* +0x34 First edge in x */
    uint8_t gap_36[2];
    int16_t *box_y;                         /* +0x38 y edges, two per box */
    uint16_t *edge_y_next;                  /* +0x3c Next edge in the order of y */
    uint16_t *edge_y_prev;                  /* +0x40 Previous edge in the order of y */
    uint16_t edge_y_first;                  /* +0x44 First edge in y */
    uint8_t gap_46[2];
    uint32_t **overlap_a;                   /* +0x48 Bit rows per 32 boxes: overlap on one axis */
    uint32_t **overlap_b;                   /* +0x4c Bit rows per 32 boxes: overlap on the other axis ? */
    uint32_t **overlap_c;                   /* +0x50 Bit rows per 32 boxes: pairs already reported ? */
    uint16_t box_high;                      /* +0x54 Highest used box + 1 */
    uint16_t box_capacity;                  /* +0x56 Number of boxes */
    uint16_t edge_capacity;                 /* +0x58 Number of edges (2 per box) */
    uint16_t overlap_rows;                  /* +0x5a Number of bit rows */
} unit_set_t;

/* A battle at sea (vtable 0x67ad44) */
typedef struct battle_t {
    unit_set_t base;                        /* +0x0 Unit list and boxes */
    uint8_t finished;                       /* +0x5c 1 once the battle is over; it is deleted on a later tick */
    uint8_t side_auto[255];                 /* +0x5d Per player entry: 1 = the computer steers, 0 = a human steers */
    uint16_t side_prompt_ticks[255];        /* +0x15c Per player entry: ticks left of the prompt to steer; 0 answered, 0xfffe run out. Entry 0 also counts down the end of a finished battle */
    uint16_t side_merchant[255];            /* +0x35a Per player entry: merchant, 0xff pirate, 0xfe a convoy with several owners */
    uint8_t side_count;                     /* +0x558 Number of player entries (2 at sea) */
    uint8_t side_index[255];                /* +0x559 Per player entry: 0 attacker, 1 defender */
    uint16_t ship_count_a;                  /* +0x658 Ships of the attacker */
    uint16_t ship_count_b;                  /* +0x65a Ships of the defender */
    uint16_t unit_first_b;                  /* +0x65c First unit of the defender */
    uint16_t convoy_a;                      /* +0x65e Convoy of the attacker, 0xffff none */
    uint16_t convoy_b;                      /* +0x660 Convoy of the defender, 0xffff none */
    uint16_t slot;                          /* +0x662 Slot in the battle manager */
    uint32_t *shot_mask;                    /* +0x664 Bit per used shot */
    struct battle_shot_t **shots;           /* +0x668 Shots by index */
    struct battle_unit_t **selected;        /* +0x66c Units selected by the local player */
    uint8_t wind_dir;                       /* +0x670 Wind direction (256 steps) */
    uint8_t wind_strength;                  /* +0x671 Wind strength */
    int16_t shoals[64][4];                  /* +0x672 Shoals: x, y, width, height in view cells; x -1 = unused */
    int16_t rocks[64][4];                   /* +0x872 Rocks: x, y, width, height in view cells; x -1 = unused */
    uint8_t gap_a72[2];
    uint16_t *unit_hull_box;                /* +0xa74 Per unit: its hull box */
    uint16_t *unit_avoid_box;               /* +0xa78 Per unit: the zone others steer around */
    int32_t view_x;                         /* +0xa7c Position of the battle view, 8704 at the start */
    int32_t view_y;                         /* +0xa80 Position of the battle view, 4972 at the start */
    uint32_t first_ship[2];                 /* +0xa84 Per side: first ship of the convoy */
    uint8_t second_ticks;                   /* +0xa8c Counts 0..24, 40 ms each */
    uint8_t gap_a8d[3];
    int32_t side_strength[2];               /* +0xa90 Per side: sum of the fighting values */
    uint16_t side_max_crew[2];              /* +0xa98 Per side: largest crew */
    uint16_t side_max_boarders[2];          /* +0xa9c Per side: largest boarding strength (crew + cutlasses, at most twice the crew) */
    int32_t side_max_weapons[2];            /* +0xaa0 Per side: largest weapon value */
    uint32_t side_max_speed[2];             /* +0xaa8 Per side: highest ship speed */
    int8_t side_relation[2];                /* +0xab0 Set to 1 / +-1 at the start ? */
    uint8_t gap_ab2[2];
    int32_t side_center_x[2];               /* +0xab4 Per side: mean x of the ships */
    int32_t side_center_y[2];               /* +0xabc Per side: mean y of the ships */
    uint8_t last_event;                     /* +0xac4 Last loss: 0 ship left, 1 sunk, 2 boarded, 0xff none */
    uint8_t gap_ac5[1];
    uint16_t last_event_unit;               /* +0xac6 Unit of the last loss */
    uint8_t automatic;                      /* +0xac8 1 when no human steers: 16 times coarser ticks */
    uint8_t f_ac9;                          /* +0xac9 Read by the unit AI when a ship is damaged ? */
    uint8_t hits_taken[2];                  /* +0xaca Per side: hits by the enemy, up to 0x7f; 0xff after a refused boarding or a shot at a fleeing ship */
    uint16_t shot_capacity;                 /* +0xacc Length of the shot table */
    uint16_t shot_mask_words;               /* +0xace Words of the shot mask */
    uint16_t selected_count;                /* +0xad0 Number of selected units */
    uint8_t pirate_sides;                   /* +0xad2 Bit 0 attacker, bit 1 defender is a pirate */
    uint8_t gap_ad3[1];
    int32_t world_x;                        /* +0xad4 Place on the sea map, 16.16 */
    int32_t world_y;                        /* +0xad8 Place on the sea map, 16.16 */
    uint32_t rand_state;                    /* +0xadc State of the battle's random generator */
    int32_t order_points[255][2];           /* +0xae0 Per selected unit: point of the last order for the view; -1 none */
    int32_t order_mark_x;                   /* +0x12d8 Point of the last move order */
    int32_t order_mark_y;                   /* +0x12dc Point of the last move order (view scale) */
    uint8_t order_mark_on;                  /* +0x12e0 1 while the mark of the move order shows */
    uint8_t gap_12e1[3];
    void *selection_seen;                   /* +0x12e4 Selection array of the ship menu last taken over */
    uint8_t direct_attack;                  /* +0x12e8 Argument of the start: 1 = no third ships share in the spoils ? */
    uint8_t message_pending;                /* +0x12e9 1 while the message waits to be shown */
    uint8_t message_open;                   /* +0x12ea 1 while the message box is open */
    uint8_t gap_12eb[1];
    uint8_t message[32];                    /* +0x12ec Message box record; its first dword points to the text */
    uint16_t followup_ship;                 /* +0x130c Ship to fight next against the same attacker, 0xffff none */
    uint8_t attacker_won;                   /* +0x130e Result given to the end of a town battle */
    uint8_t tick_rest;                      /* +0x130f Rest of the 16 times coarser ticks */
    char message_text[2048];                /* +0x1310 Text of the message box */
    void *clouds[224];                      /* +0x1b10 Cloud sprites */
    uint8_t pirate_first_name;              /* +0x1e90 First name index of the pirate captain, 0xff none */
    uint8_t pirate_last_name;               /* +0x1e91 Last name index of the pirate captain, 0xff none */
    uint8_t add_map_symbol;                 /* +0x1e92 1 when a symbol on the sea map is still to be made for the local player */
    uint8_t gap_1e93[1];
    uint16_t crime;                         /* +0x1e94 Low 10 bits: permille chance of a charge; high 6 bits: kind of crime */
    uint8_t gap_1e96[2];
} battle_t;

/* A battle at a town or pirate nest (vtable 0x67aaa0) */
typedef struct battle_town_t {
    battle_t base;                          /* +0x0 The sea battle */
    uint8_t site;                           /* +0x1e98 Town index; values >= the town count are pirate nests, counted from 0xff down */
    uint8_t tower_present[4];               /* +0x1e99 Harbour towers: 10 when the tower exists, 0 when not ? */
    uint8_t gap_1e9d[1];
    int16_t tower_x[4];                     /* +0x1e9e Harbour towers: position in the battle */
    int16_t tower_y[4];                     /* +0x1ea6 Harbour towers: position in the battle */
    uint8_t tower_tile_x[4];                /* +0x1eae Harbour towers: building tile */
    uint8_t tower_tile_y[4];                /* +0x1eb2 Harbour towers: building tile */
    uint16_t tower_box[4];                  /* +0x1eb6 Harbour towers: their boxes */
    uint8_t tower_timer[4];                 /* +0x1ebe Harbour towers: ticks until the next shot */
    uint8_t gap_1ec2[2];
    int32_t tower_health[4];                /* +0x1ec4 Harbour towers: 196000 = full, 0 gone */
    uint8_t gap_1ed4[4];
    int32_t map_x;                          /* +0x1ed8 Origin of the battle area on the town map */
    int32_t map_y;                          /* +0x1edc Origin of the battle area on the town map */
    uint8_t water[64][64];                  /* +0x1ee0 1 = cell holds only water */
    int32_t map_w;                          /* +0x2ee0 Width of the site map */
    int32_t map_h;                          /* +0x2ee4 Height of the site map */
    uint8_t gap_2ee8[16];
    uint32_t tower_smoke_ms[4];             /* +0x2ef8 Harbour towers: time of the next smoke puff */
    uint32_t tower_smoke_prev_ms[4];        /* +0x2f08 Harbour towers: time of the last smoke puff */
    uint8_t map_dirty;                      /* +0x2f18 1 after a load or start: tower positions and water grid must be rebuilt on the first tick */
    uint8_t gap_2f19[1];
    uint8_t f_2f1a;                         /* +0x2f1a Cleared at the start */
    uint8_t gap_2f1b[1];
    uint16_t *convoys;                      /* +0x2f1c Convoys that joined the attack */
    uint16_t convoy_count;                  /* +0x2f20 Number of joined convoys; 0 in the constructor */
    uint8_t gap_2f22[2];
} battle_town_t;

/* Position and course of a unit; 35 bytes, not aligned */
typedef struct battle_mover_t {
    uint32_t ship;                          /* +0x0 Ship index */
    uint16_t x_frac;                        /* +0x4 Fraction of x */
    int16_t x;                              /* +0x6 Position 0..8704 */
    uint16_t y_frac;                        /* +0x8 Fraction of y */
    int16_t y;                              /* +0xa Position 0..7684 */
    uint8_t turn_rest;                      /* +0xc Turn state, 0x80 at the start ? */
    uint8_t heading;                        /* +0xd Heading, 256 steps */
    uint8_t gap_e[2];
    int32_t vx;                             /* +0x10 Speed in x per tick, 16.16 */
    int32_t vy;                             /* +0x14 Speed in y per tick, 16.16 */
    int32_t speed;                          /* +0x18 Speed along the heading */
    int16_t target_x;                       /* +0x1c Point to sail to, -1 none */
    int16_t target_y;                       /* +0x1e Point to sail to */
    uint16_t target_heading;                /* +0x20 Wanted heading */
    uint8_t sails;                          /* +0x22 Sail notch 0..4 now set */
} battle_mover_t;

/* A ship in a battle or in the harbour view */
typedef struct battle_unit_t {
    void *vtable;                           /* +0x0 tick, pick target, automatic fire */
    battle_mover_t mover;                   /* +0x4 Ship and movement; 35 bytes, not padded (the byte after it is used) */
    uint8_t blocked[256];                   /* +0x27 Per heading: weight of obstacles to steer around */
    uint8_t blocked_dirty;                  /* +0x127 1 when the table above is to be cleared ? */
    uint16_t target;                        /* +0x128 Target unit, 0xffff none; at a town -2 - n is harbour tower n */
    uint8_t flags;                          /* +0x12a 1 automatic, 2 left the area, 4 sunk, 8 in a boarding fight, 0x20 fleeing, 0x40 beaten crew ?, 0x80 capture instead of plunder */
    uint8_t gap_12b[1];
    struct battle_t *battle;                /* +0x12c Its battle */
    uint8_t reload[2];                      /* +0x130 Ticks until each broadside is loaded */
    uint8_t f_132;                          /* +0x132 Saved */
    uint8_t gap_133[1];
    void *sprite;                           /* +0x134 Ship figure in the view */
    uint16_t index;                         /* +0x138 Its index in the battle */
    int16_t crew_loss_rest;                 /* +0x13a Fraction of the crew loss, 16 bits; in the harbour view the path progress */
    uint8_t long_range;                     /* +0x13c 1 when its guns are better at a distance */
    uint8_t player;                         /* +0x13d Player entry of the battle it belongs to */
    uint8_t board_mode;                     /* +0x13e 1 = ordered to board */
    uint8_t gap_13f[1];
    uint16_t start_crew;                    /* +0x140 Crew at the start */
    uint8_t start_player;                   /* +0x142 Player entry at the start */
    uint8_t gap_143[1];
    int32_t start_hull;                     /* +0x144 Hull points at the start */
    uint8_t sail_order;                     /* +0x148 Ordered sail notch 0..4 */
    uint8_t timer_149;                      /* +0x149 Counts down to 0 each tick */
    uint8_t boarding_sound_done;            /* +0x14a 1 when the partner plays the sound of the boarding */
    uint8_t gap_14b[9];
    uint8_t sink_frame;                     /* +0x154 0xff at the start; view of a sinking ship ends at 0x21 ? */
    uint8_t gap_155[3];
    void *wreck_sprite_b;                   /* +0x158 Second figure of a sinking ship */
    void *wreck_sprite_a;                   /* +0x15c First figure of a sinking ship */
    uint8_t message_open;                   /* +0x160 1 when this unit holds the message box */
    uint8_t retarget_ticks;                 /* +0x161 Ticks until a new target is chosen */
    uint8_t f_162;                          /* +0x162 Saved since version 0x57 */
    uint8_t gap_163[1];
} battle_unit_t;

typedef struct battle_town_unit_t {
    battle_unit_t base;                     /* +0x0 The sea unit */
    uint8_t path[64][64];                   /* +0x164 Distance to the target cell over water */
    uint16_t path_cell_x;                   /* +0x1164 Target cell of the grid, 0xffff none */
    uint16_t path_cell_y;                   /* +0x1166 Target cell of the grid */
} battle_town_unit_t;

/* A shot in flight */
typedef struct battle_shot_t {
    int16_t target_x;                       /* +0x0 Target point */
    int16_t target_y;                       /* +0x2 Target point */
    uint16_t x_frac;                        /* +0x4 Fraction of x */
    int16_t x;                              /* +0x6 Position */
    uint16_t y_frac;                        /* +0x8 Fraction of y */
    int16_t y;                              /* +0xa Position */
    int32_t vx;                             /* +0xc Speed in x, 16.16 (length 340000) */
    int32_t vy;                             /* +0x10 Speed in y, 16.16 */
    int32_t damage;                         /* +0x14 Damage; raised by half when created */
    uint8_t kind;                           /* +0x18 1 for a ship's shot */
    uint8_t gap_19[3];
    int32_t distance;                       /* +0x1c Whole flight distance */
    void *sprite;                           /* +0x20 Shot figure in the view */
    int16_t shooter;                        /* +0x24 Unit that fired, -1 a tower or a unit that is gone */
    uint8_t gap_26[2];
    struct battle_t *battle;                /* +0x28 Its battle */
    uint16_t index;                         /* +0x2c Index in the shot table */
    uint16_t box;                           /* +0x2e Its box */
    uint8_t heading;                        /* +0x30 Heading */
    uint8_t gap_31[1];
    uint16_t arc_height;                    /* +0x32 Height of the flight arc, part of the distance at random */
    uint16_t start_height;                  /* +0x34 Height at the start */
    uint8_t gap_36[2];
} battle_shot_t;

typedef struct battle_pair_list_t {
    struct battle_pair_t *pairs;            /* +0x0 Entries of 8 bytes: other ship u32, ticks left u8 */
    uint32_t capacity;                      /* +0x4 Room for entries, grows by 10 */
    uint32_t count;                         /* +0x8 Number of entries */
} battle_pair_list_t;

/* The battle manager (0x6e55d0) */
typedef struct battle_mgr_t {
    struct battle_t *battles[255];          /* +0x0 Battles by slot */
    uint8_t view_slot;                      /* +0x3fc Battle on screen, 0xff none */
    uint8_t message_open;                   /* +0x3fd 1 while a battle message box is open */
    uint8_t ticks_ready;                    /* +0x3fe 1 when the next batch of ticks may be posted */
    uint8_t gap_3ff[5];
    uint8_t count;                          /* +0x404 Highest used slot + 1 */
    uint8_t gap_405[3];
    int32_t f_408;                          /* +0x408 0 after a load, -1 after a reset */
    uint8_t info_box[32];                   /* +0x40c Message box record of the battle information */
    uint8_t info_pending;                   /* +0x42c 1 while the information box waits for its answer */
    uint8_t info_slot;                      /* +0x42d Battle the information box is about */
    char info_text[2050];                   /* +0x42e Text of the information box ? */
    struct battle_pair_list_t *pairs;       /* +0xc30 Per ship the ships noted against it */
    uint32_t pair_count;                    /* +0xc34 Length of the table, in steps of 100 */
    uint8_t gap_c38[12];
    int32_t last_ms;                        /* +0xc44 Time up to which ticks were posted */
} battle_mgr_t;

/* The ships shown in the harbour view (0x6e6220) */
typedef struct ship_view_t {
    unit_set_t base;                        /* +0x0 Units of the shown ships */
    uint16_t town;                          /* +0x5c Town on screen, 0xff none */
    uint8_t gap_5e[6];
    int32_t last_tick_ms;                   /* +0x64 Time of the last world tick */
    int16_t progress[255];                  /* +0x68 Per unit: progress on its path, 0..2048 */
    int16_t path_x[255][8];                 /* +0x266 Per unit: x of the path points */
    int16_t path_y[255][8];                 /* +0x1256 Per unit: y of the path points */
    uint8_t path_kind[255][8];              /* +0x2246 Per unit: kind of each path point */
    uint8_t gap_2a3e[1278];
    uint16_t town_ships[40][255];           /* +0x2f3c Per town and slot: ship shown there, 0xffff none */
    uint32_t wind_tick;                     /* +0x7eec World tick of the last wind step */
    uint8_t wind_dir;                       /* +0x7ef0 Wind direction */
    uint8_t wind_strength;                  /* +0x7ef1 Wind strength 4..7 */
    uint8_t gap_7ef2[2];
} ship_view_t;

/* Second record per town (array at *0x6df270): guard, siege, Prince, deliveries */
typedef struct town_side_t {
    uint32_t last_plunder_tick;             /* +0x0 World tick of the last plunder or fall */
    uint8_t town;                           /* +0x4 Town index */
    uint8_t gap_5[3];
    struct siege_t *siege;                  /* +0x8 Running siege, 0 none */
    void *watch_lists[2];                   /* +0xc Chains of guard figures (next at figure +0x5c) */
    void *watch[255];                       /* +0x14 Figures of the town watch */
    void *archers[255];                     /* +0x410 Figures of the archers */
    void *crossbowmen[255];                 /* +0x80c Figures of the crossbowmen */
    void *musketeers[255];                  /* +0xc08 Figures of the musketeers */
    uint16_t watch_count;                   /* +0x1004 Number of watch figures */
    uint16_t archer_count;                  /* +0x1006 Number of archer figures */
    uint16_t crossbow_count;                /* +0x1008 Number of crossbow figures */
    uint16_t musket_count;                  /* +0x100a Number of musketeer figures */
    uint8_t gap_100c[2];
    uint8_t watch_list_count[2];            /* +0x100e Length of the two chains */
    uint8_t wanted_good[4];                 /* +0x1010 Goods the Prince asks for, 0xff none */
    uint8_t wanted_state[4];                /* +0x1014 3 = the good may become a decree */
    uint16_t mood;                          /* +0x1018 Mood of the Prince, 0..0x4fff; 0 starts a siege */
    uint8_t siege_choice;                   /* +0x101a Flag set and cleared by the mayor's siege operation ? */
    uint8_t purchase_wait;                  /* +0x101b Weeks until the next own purchase (12 after one); 0xff = no human has his home here */
    struct prince_agreement_t *agreements;  /* +0x101c Delivery agreements */
    struct overland_delivery_t *deliveries; /* +0x1020 Overland route deliveries, by date */
} town_side_t;

typedef struct prince_agreement_t {
    uint8_t good;                           /* +0x0 Good */
    uint8_t left;                           /* +0x1 Deliveries left, 6 at the start */
    uint8_t done;                           /* +0x2 Deliveries made; 0xff = skip the first date */
    uint8_t merchant;                       /* +0x3 Merchant */
    uint16_t amount;                        /* +0x4 Amount per delivery, in loads or barrels */
    uint16_t price;                         /* +0x6 Price per unit */
    struct prince_agreement_t *next;        /* +0x8 Next agreement */
} prince_agreement_t;

typedef struct overland_delivery_t {
    uint8_t loads_good11;                   /* +0x0 Loads of good 11 */
    uint8_t loads_good0;                    /* +0x1 Loads of good 0 */
    uint8_t barrels_good12;                 /* +0x2 Barrels of good 12 */
    uint8_t barrels_good15;                 /* +0x3 Barrels of good 15 */
    uint8_t barrels_good3;                  /* +0x4 Barrels of good 3 */
    uint8_t merchant;                       /* +0x5 Merchant */
    uint8_t other_town;                     /* +0x6 Other end of the route, 0xff none */
    uint8_t announced;                      /* +0x7 1 after the letter */
    uint8_t delivered;                      /* +0x8 1 when the materials were handed over */
    uint8_t blocked;                        /* +0x9 1 when the other town fell in a siege */
    uint8_t gap_a[2];
    uint32_t due_tick;                      /* +0xc World tick it is due */
    struct overland_delivery_t *next;       /* +0x10 Next delivery */
} overland_delivery_t;

/* A siege by land */
typedef struct siege_t {
    uint8_t gap_0[8];
    uint16_t goal_x;                        /* +0x8 Tile in front of the gate the besiegers walk to, 0xffff none */
    uint16_t goal_y;                        /* +0xa Same, y */
    uint8_t gap_c[4];
    uint16_t field_x;                       /* +0x10 Goal tile of the distance field */
    uint16_t field_y;                       /* +0x12 Same, y */
    uint8_t gap_14[4];
    uint16_t attacker_figures;              /* +0x18 Figures of the first kind of besieger */
    uint8_t gap_1a[6];
    uint16_t engine_figures;                /* +0x20 Figures in the engine list */
    uint8_t gap_22[10];
    uint16_t watch_fallen;                  /* +0x2c Watch figures marked to fall */
    uint16_t archers_fallen;                /* +0x2e Archer figures marked to fall */
    uint16_t crossbows_fallen;              /* +0x30 Crossbow figures marked to fall */
    uint8_t gap_32[4];
    uint16_t camp_x;                        /* +0x36 Camp tile */
    uint16_t camp_y;                        /* +0x38 Same, y */
    uint16_t end_ticks;                     /* +0x3a Countdown after the end; the record is freed at 0 */
    uint16_t fall_ticks;                    /* +0x3c Countdown to the fall while the besiegers are twice as strong; the town falls at half */
    uint16_t retreat_x;                     /* +0x3e Tile where the besiegers leave */
    uint16_t retreat_y;                     /* +0x40 Same, y */
    uint16_t approach_ticks;                /* +0x42 Countdown of the approach */
    uint8_t gap_44[36];
    uint16_t fall_total;                    /* +0x68 Start value of the fall countdown */
    uint16_t end_total;                     /* +0x6a Half of the end countdown */
    uint8_t aimed_tower;                    /* +0x6c Wall tower the engines aim at (index in the tower list) */
    uint8_t gate;                           /* +0x6d Besieged gate 0..2 */
    uint8_t gap_6e[2];
    uint8_t *influence;                     /* +0x70 Byte per tile of the view, counters set by the figures */
    uint8_t gap_74[2];
    uint8_t road;                           /* +0x76 Path of the town map near the camp */
    uint8_t scene_built;                    /* +0x77 1 while the figures exist */
    uint8_t gate_open;                      /* +0x78 1 when the gate is broken */
    uint8_t town_lost;                      /* +0x79 1 when the town fell or paid */
    uint8_t in_view;                        /* +0x7a 1 while the figures are shown */
    uint8_t gap_7b[1];
    void *attackers[95];                    /* +0x7c Figures of the first kind of besieger */
    void *engines[6];                       /* +0x1f8 Figures of the siege engines */
    void *big_engines[2];                   /* +0x210 Figures of the two large engines */
    uint8_t gap_218[6];
    uint16_t attack_watch;                  /* +0x21e Besiegers of the first kind; stride 4 with the next ones */
    uint8_t gap_220[2];
    uint16_t attack_archers;                /* +0x222 Besieging archers */
    uint8_t gap_224[2];
    uint16_t attack_crossbows;              /* +0x226 Besieging crossbowmen */
    uint8_t gap_228[2];
    uint16_t attack_muskets;                /* +0x22a Besieging musketeers */
    uint8_t gap_22c[2];
    uint16_t attack_engines;                /* +0x22e Siege engines */
    uint8_t gap_230[2];
    uint16_t defend_watch;                  /* +0x232 Defending watch, from town +0x998; stride 4 */
    uint8_t gap_234[2];
    uint16_t defend_archers;                /* +0x236 Defending archers */
    uint8_t gap_238[2];
    uint16_t defend_crossbows;              /* +0x23a Defending crossbowmen */
    uint8_t gap_23c[2];
    uint16_t defend_muskets;                /* +0x23e Defending musketeers */
    uint8_t gap_240[2];
    uint16_t wall_tower_count;              /* +0x242 Number of listed wall towers */
    uint32_t gate_building[3];              /* +0x244 Building index of each town gate */
    struct siege_tower_t *wall_towers;      /* +0x250 Wall towers, 12 bytes: index, next shot in ms, building index */
    uint8_t gap_254[800];
    void *figure_574;                       /* +0x574 Figure measured against the camp ? */
    uint8_t nearest_engine;                 /* +0x578 Engine nearest to the goal */
    uint8_t gap_579[11];
    uint32_t start_day;                     /* +0x584 Day it started (tick / 256) */
    uint8_t gap_588[8];
    uint16_t queue_size;                    /* +0x590 Room in the queue of the distance field, 0 = not running */
    uint16_t queue_read;                    /* +0x592 Queue: entry in work */
    uint8_t gap_594[6];
    uint16_t queue_free;                    /* +0x59a Queue: next free entry */
    uint16_t *distance;                     /* +0x59c Distance field: 2 x distance + 1 bit per tile, 0 unknown, 0xffff blocked */
    uint16_t distance_step;                 /* +0x5a0 Value for the next ring */
    uint8_t gap_5a2[8];
    uint16_t engine_x[6];                   /* +0x5aa Places of the engines, the taken ones first */
    uint16_t engine_y[6];                   /* +0x5b6 Same, y */
    uint8_t gap_5c2[17];
    uint8_t town;                           /* +0x5d3 Town index */
    uint8_t engine_places;                  /* +0x5d4 Number of engine places */
    uint8_t gap_5d5[3];
    uint16_t *queue;                        /* +0x5d8 Queue of the distance field, 6 bytes per entry: x, y, next */
    void *gate_effects[8];                  /* +0x5dc Figures removed when the siege ends */
    void *gate_figures[3];                  /* +0x5fc Figures of the three gates */
    void *effects[4];                       /* +0x608 Figures removed with the scene */
    uint32_t view_tick;                     /* +0x618 World tick of the last view update */
    uint16_t by_prince;                     /* +0x61c Nonzero: the Prince's mood is reset at the end */
    uint8_t gap_61e[50];
} siege_t;

/* Base class of everything drawn on a screen (CDrawable, vtable 0x6708d0) */
typedef struct view_t {
    view_vtbl_t *vtbl;                      /* +0x0 Virtual method table */
    int32_t state;                          /* +0x4 Current state 0..3: disabled, normal, under the mouse, pressed */
    int32_t prev_state;                     /* +0x8 State before the last change */
    uint8_t force_draw;                     /* +0xc Draw in the next frame even if not visible or dirty */
    uint8_t gap_d[3];
    int32_t clip_extra;                     /* +0x10 Values of 1 and more select the variant of add_clip that uses the dirty rectangle ? */
    int32_t x;                              /* +0x14 Position */
    int32_t y;                              /* +0x18 Position */
    int32_t z;                              /* +0x1c Depth, 10 by default */
    int32_t off_x;                          /* +0x20 Offset that a parent screen takes over when the view is added */
    int32_t off_y;                          /* +0x24 Offset, y */
    int32_t off_z;                          /* +0x28 Offset, z */
    int32_t w;                              /* +0x2c Width */
    int32_t h;                              /* +0x30 Height */
    int32_t d;                              /* +0x34 Third size component */
    void *link;                             /* +0x38 Linked item, for example the text item of an edit box */
    int32_t tag;                            /* +0x3c Free number, -1 by default */
    uint8_t f_40;                           /* +0x40 Set to 10 by the reset, copied by the copy function */
    uint8_t enabled;                        /* +0x41 View reacts to the mouse */
    uint8_t focus;                          /* +0x42 View has the input */
    uint8_t pressed;                        /* +0x43 View is held */
    uint32_t mouse_flags;                   /* +0x44 Mouse state bits; bit 0 = under the mouse */
    uint8_t visible;                        /* +0x48 View is shown */
    uint8_t f_49;                           /* +0x49 Set by the reset, cleared when a dirty rectangle is set */
    uint8_t flag_4a;                        /* +0x4a Tested before a screen lets the view follow the mouse */
    uint8_t f_4b;                           /* +0x4b Copied by the copy function */
    rect_t dirty;                           /* +0x4c Dirty rectangle relative to the view */
    struct view_t *parent;                  /* +0x5c Receives the dirty rectangles too */
    struct view_t *overlay;                 /* +0x60 Second view drawn on top */
    int32_t overlay_x;                      /* +0x64 Offset of the overlay */
    int32_t overlay_y;                      /* +0x68 Offset of the overlay */
    int32_t overlay_z;                      /* +0x6c Offset of the overlay */
    int32_t state_sound[4];                 /* +0x70 Interface sound per state, -1 = none; the third is used as hover sound and the fourth as press sound */
    int32_t tooltip_id[4];                  /* +0x80 String number of the tooltip per state, -1 = none */
    uint8_t tooltip_changed;                /* +0x90 Tooltip text changed */
    uint8_t gap_91[3];
} view_t;

typedef struct ui_child_t {
    struct view_t *view;                    /* +0x0 Child view */
    int32_t x;                              /* +0x4 Offset added when the child is drawn */
    int32_t y;                              /* +0x8 Offset added when the child is drawn */
    int32_t z;                              /* +0xc Offset added when the child is drawn */
} ui_child_t;

/* A view with children that takes the input (CScreen, vtable 0x670b38) */
typedef struct ui_screen_t {
    view_t base;                            /* +0x0 Base view */
    struct ui_child_t *children;            /* +0x94 Child list, last one on top */
    uint8_t gap_98[8];
    int32_t mouse_x;                        /* +0xa0 Last mouse position */
    int32_t mouse_y;                        /* +0xa4 Last mouse position */
    uint8_t gap_a8[8];
    char *texture_ini;                      /* +0xb0 CString: ini file of the texture group loaded on enter */
    uint8_t button_down;                    /* +0xb4 A mouse button is held */
    uint8_t right_down;                     /* +0xb5 Right button is held */
    uint8_t left_down;                      /* +0xb6 Left button is held */
    uint8_t gap_b7[1];
    int32_t f_b8;                           /* +0xb8 Set to 2 by the reset */
    uint8_t gap_bc[4];
    int32_t child_count;                    /* +0xc0 Number of children */
    int32_t focus_child;                    /* +0xc4 Index of the child with the input, -1 = none */
    int32_t hover_child;                    /* +0xc8 Index of the child that got the mouse, -1 = none */
    int32_t mouse_child;                    /* +0xcc Index of the child under the mouse, -1 = none */
    int32_t tooltip_child;                  /* +0xd0 Index of the child whose tooltip is shown */
    int32_t drag_child;                     /* +0xd4 Index of the child that follows the mouse, -1 = none */
    uint8_t gap_d8[4];
    int32_t tooltip_offset[3];              /* +0xdc Offset of the tooltip */
    int32_t tooltip_pos[3];                 /* +0xe8 Position of the tooltip */
    int32_t tooltip_w;                      /* +0xf4 Width of the tooltip */
    int32_t tooltip_h;                      /* +0xf8 Height of the tooltip */
    uint8_t gap_fc[8];
    uint32_t tooltip_flags;                 /* +0x104 1 = background, 0x10 = border, 0x1000 = at the mouse */
    uint8_t gap_108[4];
    uint32_t tooltip_back_color;            /* +0x10c Background colour */
    uint32_t tooltip_text_color;            /* +0x110 Text colour */
    uint32_t tooltip_border_color;          /* +0x114 Border colour */
    int32_t tooltip_delay_ms;               /* +0x118 Time before a tooltip appears, 250 by default */
    int32_t tooltip_left_ms;                /* +0x11c Remaining time, -1 = no tooltip pending */
    uint8_t tooltip_shown;                  /* +0x120 Tooltip is shown */
    uint8_t tooltip_recheck;                /* +0x121 Tooltip must be recomputed or hidden in the next tick */
    uint8_t tooltip_enabled;                /* +0x122 Tooltips are allowed */
    uint8_t gap_123[1];
    int32_t down_x;                         /* +0x124 Mouse position of the last left press */
    int32_t down_y;                         /* +0x128 Mouse position of the last left press */
    uint8_t gap_12c[16];
    uint8_t hover_update;                   /* +0x13c Hover state must be recomputed */
    uint8_t gap_13d[3];
    char *title;                            /* +0x140 CString read from the ini section of the screen */
    ptr_list_t wheel_views;                 /* +0x144 Scroll bars that take the mouse wheel */
    int32_t wheel_rest;                     /* +0x160 Wheel movement below one notch of 120 */
} ui_screen_t;

/* Base class of the parchment windows (CParchmentBase, vtable 0x66e240) */
typedef struct ui_parchment_t {
    view_t base;                            /* +0x0 Base view; the class has no fields of its own */
} ui_parchment_t;

typedef struct ui_dialog_bg_t {
    view_t base;                            /* +0x0 Base view */
    uint8_t shadow;                         /* +0x94 Background has a shadow at the right side */
    uint8_t gap_95[3];
    int32_t tiles_x;                        /* +0x98 Number of tiles in x */
    int32_t tiles_y;                        /* +0x9c Number of tiles in y */
    void *tiles;                            /* +0xa0 Tile list */
} ui_dialog_bg_t;

/* Base class of the side menus (CMenuBase, vtable 0x66d508) */
typedef struct ui_menu_base_t {
    view_t base;                            /* +0x0 Base view */
    int32_t roll_state;                     /* +0x94 0 closed, 2 rolling up, 3 open, 4 rolling down */
    int32_t roll_pos;                       /* +0x98 Visible height while rolling */
    uint32_t roll_start_ms;                 /* +0x9c Start time of the roll animation */
    int32_t sub_page;                       /* +0xa0 Sub page given to the select function */
    uint8_t show_frame;                     /* +0xa4 Cleared while the menu is drawn off screen ? */
    uint8_t gap_a5[3];
    int32_t prev_roll_pos;                  /* +0xa8 Visible height of the last frame */
} ui_menu_base_t;

typedef struct motion2d_t {
    void **vtbl;                            /* +0x0 Virtual method table */
    float *times;                           /* +0x4 Key times */
    int32_t length;                         /* +0x8 Length value of the path ? */
    uint8_t gap_c[4];
    int32_t mode;                           /* +0x10 Loop mode, -1 = not loaded */
    float start_ms;                         /* +0x14 Start time */
    uint8_t gap_18[8];
    uint8_t running;                        /* +0x20 Path is running */
    uint8_t gap_21[3];
    char *name;                             /* +0x24 CString: ini section */
} motion2d_t;

/* An animated sprite (C2DAnimation, vtable 0x6702f0) */
typedef struct anim2d_t {
    view_t base;                            /* +0x0 Base view */
    int32_t frame_count;                    /* +0x94 Number of frames */
    int32_t *frame_tex;                     /* +0x98 Texture ids, one array per frame ? */
    int32_t *frame_pic;                     /* +0x9c Picture numbers, one array per frame ? */
    int32_t *frame_x;                       /* +0xa0 Per frame: a rectangle for each layer, 16 bytes each, not an x offset (0x4ad680) */
    int32_t *frame_y;                       /* +0xa4 Number of layers of each frame, not a y offset (0x4ad680) */
    motion2d_t motion;                      /* +0xa8 Timing of the frames */
    uint8_t gap_d0[4];
    int32_t drawn_frame;                    /* +0xd4 Frame drawn last */
} anim2d_t;

/* A push button (CViperButton, vtable 0x6714c8) */
typedef struct ui_viper_button_t {
    view_t base;                            /* +0x0 Base view */
    struct anim2d_t *anim[4];               /* +0x94 Animation per state */
    void *motion;                           /* +0xa4 Motion pair of the button, 0 = none */
    char *text[4];                          /* +0xa8 Four CStrings: text, second text for checked, two more */
    int32_t kind;                           /* +0xb8 1 = toggle, 2 = auto-repeat, else push button */
    uint8_t fired;                          /* +0xbc Button fired and was not polled yet; for auto-repeat: is held */
    uint8_t down;                           /* +0xbd A press started on the button */
    uint8_t gap_be[26];
    uint32_t next_repeat_ms;                /* +0xd8 Time of the next repeat */
    uint8_t gap_dc[8];                      /* +0xdc Interval of a held repeat button, at +0xe0 its first delay, both ms (0x4c78b0) */
    int32_t repeat_count;                   /* +0xe4 Number of repeats of the current press */
} ui_viper_button_t;

typedef struct texture_entry_t {
    void **vtbl;                            /* +0x0 Virtual method table */
    void *texture;                          /* +0x4 SGL texture */
    uint8_t loaded;                         /* +0x8 Texture was loaded by the entry and may be replaced ? */
    uint8_t gap_9[3];
    int32_t *rects;                         /* +0xc Source rectangles, four values x, y, width, height per picture */
    char *ini;                              /* +0x10 CString: ini file */
    int32_t count;                          /* +0x14 Number of pictures */
    uint8_t use_color_key;                  /* +0x18 Texture has a colour key */
    uint8_t gap_19[3];
    uint32_t color_key;                     /* +0x1c Colour key */
    uint32_t flags;                         /* +0x20 Load flags */
    uint8_t gap_24[4];
    int32_t id;                             /* +0x28 Texture id */
} texture_entry_t;

typedef struct texture_cache_t {
    uint8_t gap_0[4];
    struct texture_entry_t **entries;       /* +0x4 Entries */
    int32_t *ids;                           /* +0x8 Texture id per entry */
    uint8_t gap_c[4];                       /* +0xc Array of user counts, one per entry */
    int32_t count;                          /* +0x10 Number of entries */
    int32_t *group_ids;                     /* +0x14 Ids of the loaded groups */
    int32_t *group_users;                   /* +0x18 Users per group */
    int32_t group_count;                    /* +0x1c Number of loaded groups */
} texture_cache_t;

/* The active screen and the mouse cursor (CScreenList, 0x6da5f0) */
typedef struct ui_screen_list_t {
    uint8_t gap_0[4];
    ptr_list_t screens;                     /* +0x4 Active screens, last one on top */
    anim2d_t cursor_anim[2];                /* +0x20 Animations of the two cursors */
    uint8_t gap_1d0[24];
    struct view_t *cursor[2];               /* +0x1e8 Cursor views */
    int32_t cursor_hotspot[2][3];           /* +0x1f0 Hot spot per cursor */
    int32_t cursor_drawn[3];                /* +0x208 Position where the cursor was drawn last */
    int32_t cursor_index;                   /* +0x214 Current cursor, negative = none */
    uint8_t gap_218[17];
    uint8_t discard_messages;               /* +0x229 Messages are removed without dispatch */
    uint8_t gap_22a[2];
} ui_screen_list_t;

typedef struct ui_table_t {
    uint8_t gap_0[4];
    int32_t x;                              /* +0x4 Position */
    int32_t y;                              /* +0x8 Position */
    int32_t z;                              /* +0xc Position */
    int32_t row_h;                          /* +0x10 Row height */
    int32_t rows;                           /* +0x14 Number of rows */
    int32_t cols;                           /* +0x18 Number of columns */
    int32_t *col_x;                         /* +0x1c x offset per column */
    int32_t *col_w;                         /* +0x20 Second value per column */
    int32_t row_gap;                        /* +0x24 Space between rows */
    uint8_t gap_28[8];
    int32_t head_h;                         /* +0x30 Head height ? */
    int32_t w;                              /* +0x34 Table width */
    int32_t h;                              /* +0x38 Table height */
} ui_table_t;

/* The sea navigation data (*0x6cbdc8) */
typedef struct nav_t {
    uint8_t gap_0[4];
    void **vectors;                         /* +0x4 Despite the name the nav-point matrix: row pointers, 8-byte cells */
    uint8_t gap_8[8];                       /* +0x8 At +0x0c the vector array (0x444d30) */
    void **town_routes;                     /* +0x10 Routes between towns, town count squared */
    uint8_t *matrix;                        /* +0x14 Open water grid */
    int16_t grid_w;                         /* +0x18 Grid width; one cell is 3.536 map units */
    int16_t grid_h;                         /* +0x1a Grid height */
    int16_t vector_count;                   /* +0x1c Number of vector lists */
    int16_t route_towns;                    /* +0x1e Number of towns in the route table */
    uint8_t gap_20[12];
} nav_t;

typedef struct sprite_site_t {
    void **vtbl;                            /* +0x0 Method table of the building-site state */
    uint16_t built;                         /* +0x4 Construction amount done */
    uint16_t total;                         /* +0x6 Construction amount needed */
    uint32_t next_ms;                       /* +0x8 Time of the next worker frame */
    int8_t worker_frame[4];                 /* +0xc Frames of the four workers */
} sprite_site_t;

/* Base of all building sprites of the town view */
typedef struct sprite_t {
    sprite_vtbl_t *vtbl;                    /* +0x0 Method table, 32, 34 or 36 slots */
    sprite_site_t site;                     /* +0x4 Building-site state, buildings only */
    void **overlays;                        /* +0x14 Overlay animation states, one per overlay set of the definition */
} sprite_t;

/* A loaded .let file */
typedef struct sprite_def_t {
    uint8_t gap_0[12];
    int32_t texture;                        /* +0xc Texture handle in use */
    void *frames;                           /* +0x10 Source rectangles of the sub-images, 8 bytes each (x, y, w, h as u16) */
    struct frame_set_t *shadow;             /* +0x14 Shadow image */
    struct frame_set_t *construction;       /* +0x18 Building-site image, its data holds the worker offsets */
    int32_t *season_textures;               /* +0x1c Texture handles per season, 0 when there is only one */
    uint16_t tile_id;                       /* +0x20 Tile id of the .let file */
    uint16_t origin_x;                      /* +0x22 Third header value, subtracted from overlay offsets */
    uint16_t origin_y;                      /* +0x24 Fourth header value, height of the image anchor */
    uint16_t width;                         /* +0x26 Image width in pixels */
    uint16_t height;                        /* +0x28 Image height in pixels */
    uint8_t count_a;                        /* +0x2a First sub-image count, sub-images from here on are the right-hand ones */
    uint8_t count_b;                        /* +0x2b Second sub-image count */
    uint8_t gap_2c[1];
    uint8_t type;                           /* +0x2d Sprite type */
    uint8_t gap_2e[6];
    uint32_t overlay_count;                 /* +0x34 Number of overlay sets */
    void **overlay_sets;                    /* +0x38 Overlay sets */
} sprite_def_t;

typedef struct frame_set_t {
    void **vtbl;                            /* +0x0 Method table */
    void *frames;                           /* +0x4 Source rectangles, 8 bytes each */
    void *data;                             /* +0x8 Data of the play mode: ms per frame first */
    int32_t texture;                        /* +0xc Texture handle */
    int16_t off_x;                          /* +0x10 Offset inside the sprite image */
    int16_t off_y;                          /* +0x12 Offset inside the sprite image */
    uint16_t frame_count;                   /* +0x14 Number of frames */
    uint16_t play_mode;                     /* +0x16 Play mode, or number of data words */
} frame_set_t;

typedef struct overlay_anim_t {
    void **vtbl;                            /* +0x0 Method table */
    uint32_t next_ms;                       /* +0x4 Time of the next frame */
    uint8_t frame;                          /* +0x8 Current frame */
    uint8_t flags;                          /* +0x9 3 = just started, bit 0x80 = plays backwards */
    uint8_t gap_a[2];
    uint8_t set;                            /* +0xc Current frame set, bit 0x80 stopped, 0x40 hidden */
    uint8_t gap_d[3];
    uint8_t group;                          /* +0x10 Group of sets the modes 7 and 9 choose from */
    uint8_t gap_11[3];
} overlay_anim_t;

/* Base of all moving sprites of the town view (ctor 0x557a00) */
typedef struct creature_t {
    creature_vtbl_t *vtbl;                  /* +0x0 Method table, 20, 21 or 27 slots */
    void *links;                            /* +0x4 Per footprint cell the next occupant (u16 id, u8 cell index) */
    void **placement_vtbl;                  /* +0x8 Method table of the placement record */
    int32_t x;                              /* +0xc World x in 16.16 pixels */
    int32_t y;                              /* +0x10 World y in 16.16 pixels */
    uint8_t dir;                            /* +0x14 Direction, 256 per turn, 0 = up */
    uint8_t frame;                          /* +0x15 Frame inside the direction */
    uint16_t id;                            /* +0x16 Id in the creature table */
    uint8_t shadow_pending;                 /* +0x18 Shadow still to be drawn in this frame */
    uint8_t gap_19[3];
    void **loader_vtbl;                     /* +0x1c Method table of the .lcr loader */
} creature_t;

typedef struct anim_player_t {
    void **vtbl;                            /* +0x0 Method table: delete, step, on_sequence_end */
    uint32_t next_ms;                       /* +0x4 Time of the next frame */
    uint8_t sequence;                       /* +0x8 Running sequence id, low 5 bits id, high 3 bits play mode */
    uint8_t next_sequence;                  /* +0x9 Sequence that follows */
    uint8_t gap_a[2];
} anim_player_t;

/* A loaded .lcr file */
typedef struct creature_template_t {
    void **vtbl;                            /* +0x0 Method table */
    uint8_t gap_4[4];
    uint32_t type;                          /* +0x8 Creature type */
    uint8_t gap_c[4];
    uint32_t frame_ms;                      /* +0x10 Milliseconds per frame */
    uint32_t dir_count;                     /* +0x14 Number of directions, a power of two */
    void **frames;                          /* +0x18 Per direction the frame records, 12 bytes each (src x, y, w, h, offset x, y) */
    void **shadow_frames;                   /* +0x1c Per direction the shadow frames, 0 when there is none */
    uint8_t gap_20[4];
    void **footprints;                      /* +0x24 Per direction the footprint records, 12 bytes per frame */
    uint32_t sequence_count;                /* +0x28 Number of sequences */
    void *sequences;                        /* +0x2c Sequences, 12 bytes each, id at +8 */
    uint8_t gap_30[4];
    int32_t texture;                        /* +0x34 Texture handle */
    int32_t shadow_texture;                 /* +0x38 Texture handle of the shadow */
    uint32_t max_cells;                     /* +0x3c Entries of the occupant link table */
} creature_template_t;

/* A fighting figure of a siege */
typedef struct fighter_t {
    uint8_t gap_0[44];
    anim_player_t anim;                     /* +0x2c Animation state */
    uint8_t gap_38[33];
    uint8_t on_wall;                        /* +0x59 Fighter stands on the town wall */
    uint8_t gap_5a[16];
    uint8_t town;                           /* +0x6a Index of the siege record */
    uint8_t gap_6b[9];
    void *target;                           /* +0x74 Current target */
    uint8_t gap_78[2];
    uint8_t pass_count;                     /* +0x7a Counter passed down the chain of targets ? */
    uint8_t weapon_level;                   /* +0x7b Class data byte of the chosen template, bit 0 = defender ? */
    uint8_t gap_7c[6];
    int16_t draw_dx;                        /* +0x82 Draw offset x */
    int16_t draw_dy;                        /* +0x84 Draw offset y */
    uint8_t gap_86[2];
    uint8_t template_index;                 /* +0x88 Index of the template, ranged fighters */
    uint8_t hold_frames;                    /* +0x89 Frames the shot frame is still held */
    uint8_t gap_8a[2];
} fighter_t;

/* A ship sprite of the town view */
typedef struct creature_ship_t {
    uint8_t gap_0[44];
    uint8_t template_index;                 /* +0x2c Index of the ship template */
    uint8_t gap_2d[3];
    void *next;                             /* +0x30 Next ship sprite of the list */
    uint8_t gap_34[4];
    uint16_t ship;                          /* +0x38 Ship index */
    uint8_t marker_state;                   /* +0x3a Marker above the ship: 0 none, 2 fading after an order */
    uint8_t gap_3b[15];
    uint8_t icon_shown;                     /* +0x4a State icon is shown */
    uint8_t gap_4b[81];
} creature_ship_t;

/* A single animation sprite */
typedef struct effect_t {
    uint8_t gap_0[44];
    uint8_t template_index;                 /* +0x2c Index of the effect template */
    uint8_t gap_2d[7];
    int32_t speed_y;                        /* +0x34 Vertical speed */
    uint8_t gap_38[4];
    int32_t life_ms;                        /* +0x3c Life time */
    uint8_t gap_40[8];
} effect_t;

typedef struct creature_table_t {
    uint8_t gap_0[4];
    void **items;                           /* +0x4 Creatures by id */
    uint8_t gap_8[4];
    uint32_t last_id;                       /* +0xc Highest id in use */
    uint8_t gap_10[4];
    uint32_t capacity;                      /* +0x14 Allocated entries */
    uint32_t last_ms;                       /* +0x18 Time of the last update */
    uint32_t elapsed_ms;                    /* +0x1c Elapsed time of this update, at most 1000 */
} creature_table_t;

typedef struct tile_table_t {
    uint8_t gap_0[4];
    struct sprite_t **items;                /* +0x4 Tile sprites by tile id */
    uint32_t last_id;                       /* +0x8 Highest tile id in use */
    uint32_t loaded_last_id;                /* +0xc Highest tile id loaded from files */
    uint32_t capacity;                      /* +0x10 Allocated entries */
    uint32_t type_counts[106];              /* +0x14 Loaded tiles per sprite type */
    uint16_t *type_lists[106];              /* +0x1bc Tile ids per sprite type */
} tile_table_t;

typedef struct scroll_buffer_t {
    uint8_t gap_0[12];
    int32_t width;                          /* +0xc Surface width */
    int32_t height;                         /* +0x10 Surface height */
    int32_t origin_x;                       /* +0x14 Wrapped origin x */
    int32_t origin_y;                       /* +0x18 Wrapped origin y */
    uint8_t gap_1c[24];
    int32_t surface;                        /* +0x34 Texture used as surface */
    int32_t context;                        /* +0x38 Render context */
    uint8_t gap_3c[4];
    uint8_t ready;                          /* +0x40 Buffer may be drawn to */
    uint8_t mode;                           /* +0x41 Bit 0 drawing, bit 1 presenting */
    uint8_t gap_42[6];
} scroll_buffer_t;

/* The town, harbour and battle view (0x6e51ac, class CLightningView) */
typedef struct town_view_t {
    uint8_t gap_0[148];
    tile_table_t tiles;                     /* +0x94 Tile sprite table */
    creature_table_t creatures;             /* +0x3f8 Creature table */
    uint8_t gap_418[216];
    int32_t animate_buildings;              /* +0x4f0 Overlays of the buildings are animated */
    uint8_t gap_4f4[16];
    int32_t season;                         /* +0x504 Season the view shows */
    uint8_t gap_508[84];
    void *draw_cell;                        /* +0x55c Cell being drawn */
    void *draw_layer;                       /* +0x560 Start of the cell grid being drawn */
    uint8_t highlight_own;                  /* +0x564 Buildings of other merchants are drawn dimmed */
    uint8_t gap_565[11];
    int32_t town_style;                     /* +0x570 Town style, picks wall, gate and church sprites */
    uint8_t gap_574[48532];
    void *ground_cells;                     /* +0xc308 Ground grid, 4 bytes per cell (u16 tile, u8 sub-image, u8 tall) */
    void *object_cells;                     /* +0xc30c Grid of the tile sprites */
    void *occupancy_cells;                  /* +0xc310 Grid of the creatures (u16 id, u8 cell index) with the owner in byte 3 */
    uint32_t map_width;                     /* +0xc314 Cells per row */
    uint32_t map_height;                    /* +0xc318 Cell rows */
    uint8_t gap_c31c[8];
    uint32_t town;                          /* +0xc324 Town shown (low 7 bits), 255 for none */
    uint8_t gap_c328[620];
    uint8_t animate_creatures;              /* +0xc594 Creatures are animated */
    uint8_t gap_c595[11];
    void *citizen_lists[4];                 /* +0xc5a0 Citizens per class (beggar, poor, wealthy, rich) */
    uint16_t citizen_counts[4];             /* +0xc5b0 Citizens per class */
    uint8_t gap_c5b8[124];
    void *overlay_items;                    /* +0xc634 Creatures drawn without the occupancy grid */
    uint16_t overlay_count;                 /* +0xc638 Entries of overlay_items */
    uint8_t gap_c63a[22];
    int32_t scroll_x;                       /* +0xc650 Scroll offset in pixels */
    int32_t scroll_y;                       /* +0xc654 Scroll offset in pixels */
    uint8_t gap_c658[1360];
} town_view_t;

/* A wall tower near the besieged gate */
typedef struct siege_tower_t {
    uint8_t gap_0[8];
} siege_tower_t;

/* A pair noted by the battle manager */
typedef struct battle_pair_t {
    uint32_t value;                         /* +0x0 */
    uint8_t flag;                           /* +0x4 */
    uint8_t gap_5[3];
} battle_pair_t;

/* ---- windows: objects made by the factory of the game screen, size from its operator new ---- */
/* Window; constructor 0x401060 */
typedef struct ui_player_list_t {
    ui_screen_t base;                       /* +0x0 */
    uint8_t gap_164[276];
} ui_player_list_t;

/* Window; constructor 0x403020 */
typedef struct ui_autotrade_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[23116];
} ui_autotrade_t;

/* Window; constructor 0x40b210 */
typedef struct ui_citizen_stats_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[284];
} ui_citizen_stats_t;

/* Window; constructor 0x40bd20 */
typedef struct ui_convoy_create_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[5780];
} ui_convoy_create_t;

/* Window; constructor 0x40d7b0 */
typedef struct ui_credits_t {
    ui_screen_t base;                       /* +0x0 */
    uint8_t gap_164[3652];
} ui_credits_t;

/* Window; constructor 0x40ec50 */
typedef struct ui_crew_transfer_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[1664];
} ui_crew_transfer_t;

/* Window; constructor 0x41cdc0 */
typedef struct ui_dialog_parchment_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[1348];
} ui_dialog_parchment_t;

/* Window; constructor 0x4215d0 */
typedef struct ui_game_over_t {
    ui_screen_t base;                       /* +0x0 */
    uint8_t gap_164[492];
} ui_game_over_t;

/* Window; constructor 0x422fc0 */
typedef struct ui_game_screen_t {
    ui_screen_t base;                       /* +0x0 */
    uint8_t gap_164[10092];
} ui_game_screen_t;

/* Window; constructor 0x42fbf0 */
typedef struct ui_campaign_t {
    ui_screen_t base;                       /* +0x0 */
    uint8_t gap_164[2984];
} ui_campaign_t;

/* Window; constructor 0x4313b0 */
typedef struct ui_load_t {
    ui_screen_t base;                       /* +0x0 */
    uint8_t gap_164[4268];
} ui_load_t;

/* Window; constructor 0x436ad0 */
typedef struct ui_menu_t {
    ui_screen_t base;                       /* +0x0 */
    uint8_t gap_164[23492];                 /* +0x164 At +0x214 the town number of the network menu, 40 = none chosen */
} ui_menu_t;

/* Window; constructor 0x448fb0 */
typedef struct ui_nav_map_t {
    view_t base;                            /* +0x0 */
    uint8_t gap_94[24];
    void *ship_sheets[4];                   /* +0xac Pictures of the ships of type 2, 1, 0, 3; sheets 256 wide, a cell of 52 x 56 per direction */
    uint8_t gap_bc[10216];
    int32_t *visible_ships;                 /* +0x28a4 Ships drawn on the map, by y; of a convoy the leader; may hold one twice */
    uint8_t gap_28a8[12];
    int32_t *battle_x;                      /* +0x28b4 Battle symbols, position on the map */
    int32_t *battle_y;                      /* +0x28b8 Battle symbols, position on the map */
    int32_t *battle_slot;                   /* +0x28bc Battle symbols, slot of the battle */
    uint8_t gap_28c0[72];
    int32_t visible_count;                  /* +0x2908 Entries of visible_ships */
    uint8_t gap_290c[16];
    int32_t waypoint_count;                 /* +0x291c Numbered points of the route being laid */
    uint8_t gap_2920[188];
    int32_t battle_count;                   /* +0x29dc Battle symbols */
    uint8_t gap_29e0[4];
    int16_t map_x;                          /* +0x29e4 Corner of the view on the map of 2400 x 1800 */
    int16_t map_y;                          /* +0x29e6 Corner of the view on the map */
    uint8_t gap_29e8[284];
    uint16_t hover_town;                    /* +0x2b04 Town under the mouse, 39 the hideout, 255 none */
    uint16_t pressed_town;                  /* +0x2b06 Town under the pressed mouse, 255 none */
    uint8_t gap_2b08[532];
} ui_nav_map_t;

/* Window; constructor 0x45cac0 */
typedef struct ui_options_t {
    ui_screen_t base;                       /* +0x0 */
    uint8_t gap_164[11060];
} ui_options_t;

/* Window; constructor 0x465010 */
typedef struct ui_picture_t {
    view_t base;                            /* +0x0 */
    uint8_t gap_94[108];
} ui_picture_t;

/* Window; constructor 0x466d70 */
typedef struct ui_event_window_t {
    view_t base;                            /* +0x0 */
    uint8_t gap_94[1004];
} ui_event_window_t;

/* Window; constructor 0x46ce70 */
typedef struct ui_sea_map_t {
    view_t base;                            /* +0x0 */
    uint8_t gap_94[80];
} ui_sea_map_t;

/* Window; constructor 0x4726b0 */
typedef struct ui_ship_list_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[4104];
} ui_ship_list_t;

/* Window; constructor 0x4786f0 */
typedef struct ui_menu_build_t {
    ui_menu_base_t base;                    /* +0x0 */
    uint8_t gap_ac[4272];
} ui_menu_build_t;

/* Window; constructor 0x486d20 */
typedef struct ui_menu_ship_t {
    ui_menu_base_t base;                    /* +0x0 */
    uint8_t gap_ac[33564];
} ui_menu_ship_t;

/* Window; constructor 0x496c90 */
typedef struct ui_new_game_t {
    ui_screen_t base;                       /* +0x0 */
    uint8_t gap_164[9524];
} ui_new_game_t;

/* Window; constructor 0x4a61b0 */
typedef struct ui_chart_view_t {
    view_t base;                            /* +0x0 */
    uint8_t gap_94[4];
} ui_chart_view_t;

/* Window; constructor 0x4a6790 */
typedef struct ui_trade_window_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[2092];
} ui_trade_window_t;

/* Window; constructor 0x4ab1a0 */
typedef struct ui_tutorial_screen_a_t {
    ui_screen_t base;                       /* +0x0 */
    uint8_t gap_164[2752];
} ui_tutorial_screen_a_t;

/* Window; constructor 0x4ac5d0 */
typedef struct ui_tutorial_screen_b_t {
    ui_screen_t base;                       /* +0x0 */
    uint8_t gap_164[720];
} ui_tutorial_screen_b_t;

/* Window; constructor 0x4af090 */
typedef struct ui_anim_button_t {
    view_t base;                            /* +0x0 */
    uint8_t gap_94[88];
} ui_anim_button_t;

/* Window; constructor 0x4d1fe0 */
typedef struct ui_viper_text_t {
    view_t base;                            /* +0x0 */
    uint8_t gap_94[108];
} ui_viper_text_t;

/* Window; constructor 0x59fc40 */
typedef struct ui_menu_bath_t {
    ui_menu_base_t base;                    /* +0x0 */
    uint8_t present_mask[40];               /* +0xac Per town: bit 0 the bath entry, bits 1..4 the councillors who are in the bath */
    uint32_t present_until[40];             /* +0xd4 Per town: tick until which present_mask holds */
    ui_viper_button_t buttons[5];           /* +0x174 Have a bath and the four councillors */
    uint8_t gap_5fc[164];
    uint8_t selected;                       /* +0x6a0 Selected entry, 0xff none */
    uint8_t town;                           /* +0x6a1 Town shown */
    uint8_t entry_count;                    /* +0x6a2 Number of entries shown */
    uint8_t placed;                         /* +0x6a3 1 once the buttons are laid out */
    uint8_t gap_6a4[4];
} ui_menu_bath_t;

/* Window; constructor 0x5a0ab0 */
typedef struct ui_menu_business_t {
    ui_menu_base_t base;                    /* +0x0 */
    uint8_t gap_ac[1426];
    uint8_t building_type;                  /* +0x63e Type of the building shown */
    uint8_t owner;                          /* +0x63f Merchant who owns it */
    int32_t build_days;                     /* +0x640 Days left to build, 0 = finished, negative = not begun */
    int32_t *tile;                          /* +0x644 Heap-allocated tile position, owned by the menu */
    uint8_t town;                           /* +0x648 Town shown */
    uint8_t gap_649[7];
} ui_menu_business_t;

/* Window; constructor 0x5a2600 */
typedef struct ui_menu_bank_t {
    ui_menu_base_t base;                    /* +0x0 */
    uint8_t gap_ac[1590];
    uint8_t selected;                       /* +0x6e2 Selected entry, 0xff none */
    uint8_t placed;                         /* +0x6e3 1 once the buttons are laid out */
    uint8_t gap_6e4[4];
} ui_menu_bank_t;

/* Window; constructor 0x5a31f0 */
typedef struct ui_menu_guild_t {
    ui_menu_base_t base;                    /* +0x0 */
    uint8_t gap_ac[1854];
    uint8_t selected;                       /* +0x7ea Selected entry, 0xff none */
    uint8_t town;                           /* +0x7eb Town shown */
    uint8_t gap_7ec[2];
    uint8_t enabled[7];                     /* +0x7ee Per entry: 1 if it is available */
    uint8_t gap_7f5[3];
} ui_menu_guild_t;

/* Window; constructor 0x5a4110 */
typedef struct ui_menu_office_t {
    ui_menu_base_t base;                    /* +0x0 */
    uint8_t gap_ac[1886];
    uint8_t hide_entries;                   /* +0x80a The entries are only shown while this is 0 ? */
    uint8_t gap_80b[1];
    int32_t town;                           /* +0x80c Town shown */
} ui_menu_office_t;

/* Window; constructor 0x5a4f50 */
typedef struct ui_menu_church_t {
    ui_menu_base_t base;                    /* +0x0 */
    uint8_t gap_ac[1062];
    uint8_t selected;                       /* +0x4d2 Selected entry, 0xff none */
    uint8_t gap_4d3[2];
    uint8_t town;                           /* +0x4d5 Town shown */
    uint8_t gap_4d6[10];
} ui_menu_church_t;

/* Window; constructor 0x5a5d60 */
typedef struct ui_menu_tavern_t {
    ui_menu_base_t base;                    /* +0x0 */
    uint8_t gap_ac[2648];
    int32_t town;                           /* +0xb04 Town shown */
    int32_t present_count;                  /* +0xb08 Number of people present */
    uint8_t present[10];                    /* +0xb0c Per tavern page 0..9: 1 if that person is there */
    uint8_t selected;                       /* +0xb16 Selected entry, 0xff none */
    uint8_t gap_b17[5];
    uint16_t side_room_record;              /* +0xb1c Chronicle pool index of the side room person, 0xffff none */
    uint8_t gap_b1e[2];
} ui_menu_tavern_t;

/* Window; constructor 0x5a7d40 */
typedef struct ui_menu_warehouse_t {
    ui_menu_base_t base;                    /* +0x0 */
    uint8_t gap_ac[260];
    int32_t *tile;                          /* +0x1b0 Heap-allocated tile position, owned by the menu */
    uint8_t town;                           /* +0x1b4 Town shown */
    uint8_t gap_1b5[3];
    struct building_t *building;            /* +0x1b8 Building record of the tile */
    uint16_t own_count;                     /* +0x1bc Office +0x2ec minus 50, divided by 200: warehouses of the owner here ? */
    uint16_t space_750;                     /* +0x1be Office +0x2ee divided by 200 ? */
    int32_t build_days;                     /* +0x1c0 Days left to build, 0 = finished */
    int32_t weekly_cost;                    /* +0x1c4 Weekly cost of the warehouses and guards */
    uint16_t building_index;                /* +0x1c8 Index of the building record in the town */
    uint8_t gap_1ca[2];
} ui_menu_warehouse_t;

/* Window; constructor 0x5a8af0 */
typedef struct ui_menu_town_hall_t {
    ui_menu_base_t base;                    /* +0x0 */
    uint8_t gap_ac[2120];
    uint8_t selected;                       /* +0x8f4 Selected entry, 0xff none */
    uint8_t town;                           /* +0x8f5 Town shown */
    uint8_t gap_8f6[2];
} ui_menu_town_hall_t;

/* Window; constructor 0x5a9a80 */
typedef struct ui_menu_loading_shed_t {
    ui_menu_base_t base;                    /* +0x0 */
    uint8_t gap_ac[268];
    uint8_t selected;                       /* +0x1b8 Selected entry, 0xff none */
    uint8_t gap_1b9[39];
} ui_menu_loading_shed_t;

/* Window; constructor 0x5aa6b0 */
typedef struct ui_menu_weapon_smith_t {
    ui_menu_base_t base;                    /* +0x0 */
    uint8_t gap_ac[532];
    uint8_t selected;                       /* +0x2c0 Selected entry, 0xff none */
    uint8_t town;                           /* +0x2c1 Town shown */
    uint8_t gap_2c2[6];
} ui_menu_weapon_smith_t;

/* Window; constructor 0x5ab1e0 */
typedef struct ui_menu_town_gate_t {
    ui_menu_base_t base;                    /* +0x0 */
    uint8_t gap_ac[2116];
    uint8_t selected;                       /* +0x8f0 Selected entry, 0xff none */
    uint8_t town;                           /* +0x8f1 Town shown */
    uint8_t gap_8f2[2];
    int32_t entry_count;                    /* +0x8f4 Number of entries listed: 3 during a siege, else 4 or 5 */
    uint8_t listed[8];                      /* +0x8f8 Per entry: 1 if it is listed */
    uint8_t gap_900[32];
} ui_menu_town_gate_t;

/* Window; constructor 0x5ac410 */
typedef struct ui_menu_market_hall_t {
    ui_menu_base_t base;                    /* +0x0 */
    uint8_t gap_ac[798];
    uint8_t selected;                       /* +0x3ca Selected entry, 0xff none */
    uint8_t gap_3cb[5];
} ui_menu_market_hall_t;

/* Window; constructor 0x5acfa0 */
typedef struct ui_menu_shipyard_t {
    ui_menu_base_t base;                    /* +0x0 */
    uint8_t gap_ac[1596];
    int32_t town;                           /* +0x6e8 Town shown */
    uint8_t gap_6ec[14];
    uint8_t selected;                       /* +0x6fa Selected entry, 0xff none */
    uint8_t gap_6fb[5];
} ui_menu_shipyard_t;

/* Window; constructor 0x5ae390 */
typedef struct ui_menu_dwelling_t {
    ui_menu_base_t base;                    /* +0x0 */
    uint8_t gap_ac[1016];
    int32_t building_index;                 /* +0x4a4 Index of the building record in the town */
    int32_t build_days;                     /* +0x4a8 Days left to build, 0 = finished */
    uint8_t town;                           /* +0x4ac Town shown */
    uint8_t owner;                          /* +0x4ad Merchant who owns it, 0xff = the town */
    uint8_t building_type;                  /* +0x4ae Type 21..29 of the building shown */
    uint8_t house_counts[3];                /* +0x4af Finished half-timbered, gabled and merchant houses of the owner in this town */
    uint8_t gap_4b2[2];
    int32_t *tile;                          /* +0x4b4 Heap-allocated tile position, owned by the menu */
    uint8_t gap_4b8[4];
    uint8_t under_construction;             /* +0x4bc 1 while the building is not finished */
    uint8_t gap_4bd[3];
} ui_menu_dwelling_t;

/* Window; constructor 0x5b03d0 */
typedef struct ui_arsenal_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[740];
    uint8_t on_duty[4];                     /* +0x378 Guards on duty per type */
    uint8_t in_training[4];                 /* +0x37c Guards in training per type */
    uint8_t gap_380[4];
    uint8_t town;                           /* +0x384 Town shown */
    uint8_t hovered;                        /* +0x385 Guard type under the mouse ? */
    uint8_t selected;                       /* +0x386 Selected guard type, 0xff none */
    uint8_t gap_387[1];
    uint16_t office;                        /* +0x388 Office index of the player in this town */
    uint8_t is_mayor;                       /* +0x38a 1 if the player is Lord Mayor here */
    uint8_t gap_38b[1];
} ui_arsenal_t;

/* Window; constructor 0x5b1410 */
typedef struct ui_bath_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[1428];
    int32_t page;                           /* +0x628 0 bathing, 1 bribe, 2 result */
    uint8_t town;                           /* +0x62c Town shown */
    uint8_t councillor;                     /* +0x62d Councillor 0..3 talked to */
    uint8_t gap_62e[7];
    uint8_t in_bath;                        /* +0x635 1 while the player is in the bath; op 57 is owed on leaving */
    uint8_t gap_636[2];
} ui_bath_t;

/* Window; constructor 0x5b2800 */
typedef struct ui_bank_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[3784];
    uint8_t loan_offers[48];                /* +0xf5c Three loan records of 16 bytes: offers or requests */
    uint8_t gap_f8c[16];
    void *shares_to_sell;                   /* +0xf9c List of 12-byte share records */
    void *shares_to_buy;                    /* +0xfa0 List of 12-byte share records */
    uint8_t gap_fa4[28];
    int32_t shares_to_sell_count;           /* +0xfc0 Number of records */
    int32_t shares_to_buy_count;            /* +0xfc4 Number of records */
    int32_t page;                           /* +0xfc8 Page 0..10 */
    int32_t town;                           /* +0xfcc Town shown */
    int32_t offer_count;                    /* +0xfd0 Number of loan offers or requests */
    uint8_t gap_fd4[4];
    int32_t selected;                       /* +0xfd8 Chosen row, -1 none */
    uint8_t gap_fdc[4];
    void *debts;                            /* +0xfe0 List of 24-byte records of open debts or granted loans */
    int32_t debt_count;                     /* +0xfe4 Number of records in debts */
    uint8_t gap_fe8[5];
    uint8_t interest_step;                  /* +0xfed Interest 0..4 of a loan to grant */
    uint8_t gap_fee[2];
} ui_bank_t;

/* Window; constructor 0x5b6ac0 */
typedef struct ui_well_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[280];
} ui_well_t;

/* Window; constructor 0x5b7240 */
typedef struct ui_town_info_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[278];
    uint8_t index;                          /* +0x1aa Town id, or index of the pirate hideout */
    uint8_t is_hideout;                     /* +0x1ab 1 = shows a pirate hideout */
} ui_town_info_t;

/* Window; constructor 0x5b8180 */
typedef struct ui_expedition_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[5036];
} ui_expedition_t;

/* Window; constructor 0x5bac20 */
typedef struct ui_market_square_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[528];
} ui_market_square_t;

/* Window; constructor 0x5bb750 */
typedef struct ui_rival_office_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[7812];
} ui_rival_office_t;

/* Window; constructor 0x5be7b0 */
typedef struct ui_guild_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[68];
    uint8_t page;                           /* +0xd8 Page 0..8 */
    uint8_t town;                           /* +0xd9 Town shown */
    uint8_t gap_da[1];
    uint8_t member_count;                   /* +0xdb Members at the last count */
    uint8_t gap_dc[1048];
    int32_t bid_buyer[4];                   /* +0x4f4 Bid log: bidding merchant */
    int32_t bid_lot[4];                     /* +0x504 Bid log: lot */
    int32_t bid_amount[4];                  /* +0x514 Bid log: amount */
    uint8_t gap_524[4];
    int32_t bid_count;                      /* +0x528 Entries in the bid log */
    uint8_t gap_52c[4];
    int32_t join_fee;                       /* +0x530 Fee to join, checked against the gold and sent with op 55 */
    uint8_t gap_534[24];
    void *trading_centres;                  /* +0x54c 15 records of 296 bytes for the chart */
    uint8_t gap_550[3502];
    uint8_t visible;                        /* +0x12fe 1 while the window is on the screen */
    uint8_t gap_12ff[721];
} ui_guild_t;

/* Window; constructor 0x5c7c50 */
typedef struct ui_chapel_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[288];
} ui_chapel_t;

/* Window; constructor 0x5c88e0 */
typedef struct ui_church_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[7324];
    int32_t page;                           /* +0x1d30 0 pray, 1 feed the poor, 2 donation, 3 extension, 4 and 5 thanks */
    uint8_t gap_1d34[4];
    int32_t town;                           /* +0x1d38 Town shown */
    uint8_t gap_1d3c[34];
    uint8_t fund_step;                      /* +0x1d5e Step 0..5 of the church fund */
    uint8_t gap_1d5f[1];
} ui_church_t;

/* Window; constructor 0x5cb9b0 */
typedef struct ui_tavern_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[6992];
    uint16_t *ship_list;                    /* +0x1be4 Counted array of the ships that can be chosen */
    uint8_t gap_1be8[12];
    int32_t page;                           /* +0x1bf4 Page 0..17, -1 none */
    uint8_t gap_1bf8[4];
    int32_t town;                           /* +0x1bfc Town shown */
    uint8_t gap_1c00[48];
    int32_t ship;                           /* +0x1c30 Chosen ship */
    int32_t captain;                        /* +0x1c34 Person index of the captain for hire */
    uint8_t gap_1c38[1592];
} ui_tavern_t;

/* Window; constructor 0x5d8300 */
typedef struct ui_office_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[60464];
    int32_t page;                           /* +0xecc4 Page 0..6, -1 none */
    int32_t town;                           /* +0xecc8 Town shown */
    uint8_t gap_eccc[196];
    int32_t move_cost;                      /* +0xed90 Cost of moving the home here, at most 1,000,000 */
    uint8_t gap_ed94[12];
} ui_office_t;

/* Window; constructor 0x5dd9e0 */
typedef struct ui_market_hall_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[260];
    int32_t town;                           /* +0x198 Town shown */
    int32_t page;                           /* +0x19c 0 stock, 1 production, 2 consumption */
    uint8_t gap_1a0[244];
} ui_market_hall_t;

/* Window; constructor 0x5ded90 */
typedef struct ui_mint_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[288];
} ui_mint_t;

/* Window; constructor 0x5df530 */
typedef struct ui_town_hall_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[6224];
    int32_t page;                           /* +0x18e4 Page 0..7 */
    uint8_t town;                           /* +0x18e8 Town shown */
    uint8_t gap_18e9[13];
    uint16_t outrigger_ship;                /* +0x18f6 Ship offered as outrigger */
    uint8_t gap_18f8[15];
    uint8_t choice;                         /* +0x1907 Chosen row or option of the page */
    uint8_t gap_1908[40];
    uint32_t redraw_tick;                   /* +0x1930 Tick of the last redraw; 0 forces one */
    uint8_t gap_1934[84];
} ui_town_hall_t;

/* Window; constructor 0x5e9520 */
typedef struct ui_loading_shed_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[11532];
    int32_t page;                           /* +0x2da0 0 goods, 1 protection */
    uint8_t town;                           /* +0x2da4 Town of departure */
    uint8_t gap_2da5[103];
    uint8_t target_town;                    /* +0x2e0c Town of the destination office */
    uint8_t gap_2e0d[3];
    int32_t escort_cost;                    /* +0x2e10 Cost of the chosen protection */
    uint8_t escort_level;                   /* +0x2e14 Chosen level of protection */
    uint8_t danger_level;                   /* +0x2e15 Level that would be needed */
    uint8_t gap_2e16[26];
} ui_loading_shed_t;

/* Window; constructor 0x5eb730 */
typedef struct ui_weapon_smith_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[4784];
    int32_t page;                           /* +0x1344 0 ship weapons, 1 hand weapons */
    uint8_t gap_1348[74];
    uint8_t town;                           /* +0x1392 Town shown */
    uint8_t gap_1393[3];
    uint8_t message_mask;                   /* +0x1396 Lowest set bit chooses the message line */
    uint8_t gap_1397[1];
} ui_weapon_smith_t;

/* Window; constructor 0x5ed830 */
typedef struct ui_school_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[288];
} ui_school_t;

/* Window; constructor 0x5ee000 */
typedef struct ui_hospital_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[288];
} ui_hospital_t;

/* Window; constructor 0x5eec00 */
typedef struct ui_town_gate_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[5456];
    int32_t page;                           /* +0x15e4 Page 0..7 */
    uint8_t town;                           /* +0x15e8 Town shown */
    uint8_t gap_15e9[1];
    uint16_t wanted_goods[4];               /* +0x15ea Goods the Prince wants */
    uint16_t wanted_prices[4];              /* +0x15f2 Price of each wanted good */
    uint8_t wanted_count;                   /* +0x15fa Number of goods the Prince wants */
    uint8_t gap_15fb[25];
    uint8_t result;                         /* +0x1614 Result shown by the page, 0 none */
    uint8_t gap_1615[27];
} ui_town_gate_t;

/* Window; constructor 0x5f37d0 */
typedef struct ui_shipyard_t {
    ui_parchment_t base;                    /* +0x0 */
    uint8_t gap_94[3048];
    int32_t page;                           /* +0xc7c Page 0..5 */
    int32_t build_type;                     /* +0xc80 Ship type 0..3 to build */
    int32_t ship;                           /* +0xc84 Chosen ship */
    uint8_t gap_c88[48];
    int32_t town;                           /* +0xcb8 Town shown */
    uint8_t gap_cbc[4];
    int32_t selected_ship;                  /* +0xcc0 Ship chosen in a list, -1 none */
    uint8_t gap_cc4[26];
    uint8_t cancel_asked;                   /* +0xcde 1 while the question to cancel a contract is open */
    uint8_t is_convoy;                      /* +0xcdf 1 if the chosen ship to repair stands for its convoy */
    uint8_t gap_ce0[4];
    uint32_t picture_fade_ms;               /* +0xce4 Frame time at which the change of the picture began */
    int32_t previous_type;                  /* +0xce8 Type or ship shown before, -1 none */
    uint8_t gap_cec[100];
} ui_shipyard_t;

/* Window; constructor 0x6369b0 */
typedef struct ui_tutorial_t {
    view_t base;                            /* +0x0 */
    uint8_t gap_94[540];
} ui_tutorial_t;

#pragma pack(pop)

#endif
