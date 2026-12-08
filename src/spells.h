#ifndef COK_SPELLS_H
#define COK_SPELLS_H

/* The spells and spell effects by what they are, for the descriptor's
 * spells and effects sections (rules.h; docs/games.md's "Games"): the
 * spell and effect ids the code names, which each game gives its own
 * (cok_spell_id, cok_effect_id), and the port's handlers, which each
 * game's table maps its ids to (cast.c, effect.c). The handlers are shared
 * code; a game's id runs the one whose routine it shares with Champions,
 * or stops where the port does not carry its routine out yet. */

/* The most spells and scroll spells a spell list holds in any game
 * (magic.c's arrays; each game's spells section's list_spells and
 * list_scrolls are no more). */
enum { COK_SPELL_LIST_MOST = 0x80 };

/* The spell ids the code names, as Champions numbers them (its name at
 * DS:2077 + 41 * id): a game without such a spell gives 0, and code that
 * reaches it stops at cok_spell_id's assertion. */
typedef enum {
    COK_SPELL_BLESS,                /* 0x01 */
    COK_SPELL_CURE_LIGHT_WOUNDS,    /* 0x03: the computer's healer (432f:210b, 3afb) */
    COK_SPELL_MAGIC_MISSILE,        /* 0x0f: what Shield stops (3f44:062c) */
    COK_SPELL_HOLD_PERSON,          /* 0x17, the cleric's */
    COK_SPELL_KNOCK,                /* 0x1f: a locked door's Knock (475c:0720) */
    COK_SPELL_ANIMATE_DEAD,         /* 0x24: its targeting, a breath's (5b04:4eea) */
    COK_SPELL_REMOVE_CURSE,         /* 0x2b */
    COK_SPELL_FIREBALL,             /* 0x2f */
    COK_SPELL_HOLD_PERSON_MAGE,     /* 0x31, the magic-user's */
    COK_SPELL_LIGHTNING_BOLT,       /* 0x33 */
    COK_SPELL_CURE_SERIOUS_WOUNDS,  /* 0x3a */
    COK_SPELL_GIANT_STRENGTH,       /* 0x3b: an item's power */
    COK_SPELL_PARALYZE,             /* 0x3d: an item's power; its targeting, a breath's */
    COK_SPELL_FIREBALL_ITEM,        /* 0x40: an item's Fireball */
    COK_SPELL_CURE_CRITICAL_WOUNDS, /* 0x47 */
    COK_SPELL_ENTANGLE,             /* 0x4f */
    COK_SPELL_CHARM_MONSTERS,       /* 0x51 */
    COK_SPELL_CONFUSION,            /* 0x52 */
    COK_SPELL_DIMENSION_DOOR,       /* 0x53: aimed at an empty square too */
    COK_SPELL_FEAR,                 /* 0x54 */
    COK_SPELL_FIRE_SHIELD,          /* 0x55 */
    COK_SPELL_FUMBLE,               /* 0x56 */
    COK_SPELL_BLESS_POWER,          /* 0x69: a deity's granted Bless */
    COK_SPELL_NAMES
} cok_named_spell;

/* The effect ids the code names, as Champions numbers them (its handler
 * at DS:6b94 + 4 * id): a game without such an effect gives 0, and code
 * that reaches it stops at cok_effect_id's assertion. */
typedef enum {
    COK_EFFECT_SNAKES,            /* 0x03: Sticks to Snakes' (3f44:016a) */
    COK_EFFECT_BOLTS,             /* 0x04: a monster's energy bolts (5b04:4ab8) */
    COK_EFFECT_DETECT_MAGIC,      /* 0x05 */
    COK_EFFECT_CHARMED,           /* 0x0b (3f44:03cd) */
    COK_EFFECT_ENLARGED,          /* 0x0c: Enlarge's strength (5b04:21d7) */
    COK_EFFECT_NEW_FORM,          /* 0x0d: at death, mad or a new form (3f44:04c2) */
    COK_EFFECT_FRIENDLY,          /* 0x0e: Friends' charisma (5b04:23ac) */
    COK_EFFECT_POISON,            /* 0x0f: poison, ticking (3f44:05c3) */
    COK_EFFECT_READ_MAGIC,        /* 0x10: reads any scroll (5b04:0981) */
    COK_EFFECT_RESIST_CHARM_30,   /* 0x12 (3f44:065d) */
    COK_EFFECT_SLOW_POISON,       /* 0x16: Slow Poison's (3f44:0725) */
    COK_EFFECT_HAMMER,            /* 0x17: the spiritual hammer (3f44:07b5) */
    COK_EFFECT_SEES_INVISIBLE,    /* 0x18: what invisibility does not hide from (3f44:09b3) */
    COK_EFFECT_INVISIBLE,         /* 0x19 (3f44:09b3) */
    COK_EFFECT_TARGET_BONUS,      /* 0x1a: to hit a kind of target (3f44:09e8) */
    COK_EFFECT_MIRROR_IMAGES,     /* 0x1c (3f44:0a2f) */
    COK_EFFECT_NAUSEA,            /* 0x1e: the stinking cloud's (3f44:0ae0) */
    COK_EFFECT_HELPLESS,          /* 0x1f (3f44:00f7) */
    COK_EFFECT_MAD,               /* 0x20: at death, mad (3f44:0bc9) */
    COK_EFFECT_BLIND,             /* 0x21 (3f44:0cf0) */
    COK_EFFECT_DISEASE,           /* 0x22: Cause Disease's (3f44:0d19) */
    COK_EFFECT_CONFUSED,          /* 0x23 (3f44:0d7c) */
    COK_EFFECT_CURSED,            /* 0x24: Bestow Curse's (3f44:0f3f) */
    COK_EFFECT_STRENGTH,          /* 0x26: Strength's (5b04:2e4e) */
    COK_EFFECT_HASTED,            /* 0x27 (3f44:0f78) */
    COK_EFFECT_CLOUD,             /* 0x28: a cloud's end (3f44:0ff7) */
    COK_EFFECT_SLOWED,            /* 0x2a (3f44:144c) */
    COK_EFFECT_STRENGTH_DRAIN,    /* 0x2b (3f44:1469) */
    COK_EFFECT_WASTING,           /* 0x2c (3f44:1504) */
    COK_EFFECT_HARD_TO_HIT,       /* 0x2f: an attack roll 4 lower (3f44:15a3) */
    COK_EFFECT_IMMOLATE,          /* 0x30 (3f44:15cd) */
    COK_EFFECT_HOT_FIRE_SHIELD,   /* 0x32 (3f44:173a) */
    COK_EFFECT_HELD,              /* 0x33 (3f44:00f7) */
    COK_EFFECT_PARALYZED,         /* 0x34 (3f44:00f7) */
    COK_EFFECT_ASLEEP,            /* 0x35 (3f44:00f7) */
    COK_EFFECT_COLD_FIRE_SHIELD,  /* 0x36 (3f44:176b) */
    COK_EFFECT_POISONED,          /* 0x37 (3f44:179c) */
    COK_EFFECT_PLUS_TWO,          /* 0x39: to hit and AC 2 better (3f44:17c6) */
    COK_EFFECT_DEATH_THROES,      /* 0x3a (3f44:17ea) */
    COK_EFFECT_IMMUNE,            /* 0x3b: no damage or effect from a spell (3f44:1891) */
    COK_EFFECT_BURST,             /* 0x3c (3f44:18b9) */
    COK_EFFECT_REGENERATING,      /* 0x3e: a constitution of 20 or more (3f44:1acd) */
    COK_EFFECT_MINOR_GLOBE,       /* 0x3f (3f44:1b18) */
    COK_EFFECT_POISON_TOUCH,      /* 0x40: poison on a hit (3f44:1c21), Poison's */
    COK_EFFECT_POISON_TOUCH_4,    /* 0x41: the same, 4 better (3f44:1c34) */
    COK_EFFECT_ZAP,               /* 0x42 (3f44:1c54) */
    COK_EFFECT_EXPLODES,          /* 0x44: at death (3f44:1f97) */
    COK_EFFECT_PARALYZING,        /* 0x45: paralysis on a hit (3f44:200b) */
    COK_EFFECT_DISPELLING,        /* 0x4a: a spell miscast (3f44:26a5) */
    COK_EFFECT_GIANT_SLAYER,      /* 0x4b (3f44:26bf) */
    COK_EFFECT_GATE,              /* 0x4c (3f44:272a) */
    COK_EFFECT_BERSERK,           /* 0x4d (3f44:29d5) */
    COK_EFFECT_FIREBALLS,         /* 0x4e: a monster's fireball (5b04:4dc2) */
    COK_EFFECT_ACID_DEATH,        /* 0x46: acid at death (3f44:2037) */
    COK_EFFECT_ACID_POOL,         /* 0x50: an acid pool's (3f44:2cad) */
    COK_EFFECT_PARALYZING_HARMLESS, /* 0x51: no damage, then paralysis (3f44:3009) */
    COK_EFFECT_COLD_BREATH,       /* 0x53 (5b04:546e) */
    COK_EFFECT_POISON_BREATH,     /* 0x54 (5b04:4eea) */
    COK_EFFECT_LIGHTNING_BREATH,  /* 0x55 (5b04:50cf) */
    COK_EFFECT_POISON_TOUCH_MINUS_2, /* 0x56 (3f44:31bc) */
    COK_EFFECT_POISON_TOUCH_1,    /* 0x57 (3f44:31cf) */
    COK_EFFECT_PARALYZING_HUMANS, /* 0x58: paralysis of a race above 1 (3f44:31e2) */
    COK_EFFECT_ACID_BREATH,       /* 0x5a (5b04:5227) */
    COK_EFFECT_YELLED_AT,         /* 0x5b: a yell's (60f4:0023) */
    COK_EFFECT_FEARLESS,          /* 0x5c */
    COK_EFFECT_CONSTITUTION_SAVE, /* 0x5e (3f44:32a8) */
    COK_EFFECT_RESIST_CHARM_90,   /* 0x5f (3f44:3328) */
    COK_EFFECT_POISON_IMMUNE,     /* 0x63 (3f44:3386) */
    COK_EFFECT_FROST_BREATH,      /* 0x06, a dragon's (5b04:546e) */
    COK_EFFECT_FIRE_BREATH,       /* 0x68 (5b04:546e) */
    COK_EFFECT_RANGER,            /* 0x69: a ranger's against giants (3f44:349c) */
    COK_EFFECT_BANE,              /* 0x73: 3 more against +0x13f bit 5 (3f44:37b0) */
    COK_EFFECT_STUNNED,           /* 0x6a (3f44:34db) */
    COK_EFFECT_TERROR,            /* 0x6f (3f44:3692) */
    COK_EFFECT_FIRE_SHIELD,       /* 0x70 (3f44:36e1) */
    COK_EFFECT_GIANT_STRENGTH,    /* 0x71 */
    COK_EFFECT_DEADLY,            /* 0x72: the holder's hit points (3f44:376f) */
    COK_EFFECT_POISON_RESISTANCE, /* 0x74 */
    COK_EFFECT_SICKENED,          /* 0x76: to hit 2 worse (3f44:386a) */
    COK_EFFECT_AFRAID,            /* 0x77: to hit 1 worse (3f44:3876) */
    COK_EFFECT_NAMES
} cok_named_effect;

/* The port's spell handlers (cast.c), each a routine of the original's
 * handler table (Champions' DS:6e3a + 4 * id, filled by 5b04:58ed). 0: the
 * id has none. */
typedef enum {
    COK_CAST_NONE,
    COK_CAST_BLESS,
    COK_CAST_CURSE,
    COK_CAST_CURE_LIGHT,
    COK_CAST_CAUSE_LIGHT,
    COK_CAST_AFFECTED,
    COK_CAST_PROTECTED,
    COK_CAST_COLD_RESISTANT,
    COK_CAST_BURNING_HANDS,
    COK_CAST_CHARM_PERSON,
    COK_CAST_ENLARGE,
    COK_CAST_REDUCE,
    COK_CAST_FRIENDS,
    COK_CAST_MAGIC_MISSILE,
    COK_CAST_SHIELDED,
    COK_CAST_SHOCKING_GRASP,
    COK_CAST_SLEEP,
    COK_CAST_HOLD,
    COK_CAST_FIRE_RESISTANT,
    COK_CAST_SILENCE,
    COK_CAST_SLOW_POISON,
    COK_CAST_SNAKE_CHARM,
    COK_CAST_HAMMER,
    COK_CAST_INVISIBLE,
    COK_CAST_KNOCK,
    COK_CAST_MIRROR_IMAGE,
    COK_CAST_WEAKENED,
    COK_CAST_STINKING_CLOUD,
    COK_CAST_STRENGTH,
    COK_CAST_NOTHING,
    COK_CAST_CURE_BLINDNESS,
    COK_CAST_BLINDED,
    COK_CAST_CURE_DISEASE,
    COK_CAST_DISEASED,
    COK_CAST_DISPEL_MAGIC,
    COK_CAST_PRAYER,
    COK_CAST_REMOVE_CURSE,
    COK_CAST_BESTOW_CURSE,
    COK_CAST_BLINK,
    COK_CAST_FIREBALL,
    COK_CAST_HASTE,
    COK_CAST_LIGHTNING_BOLT,
    COK_CAST_SLOW,
    COK_CAST_SPEEDY,
    COK_CAST_CURE_SERIOUS,
    COK_CAST_GIANT_STRENGTH,
    COK_CAST_ITEM_BOLT,
    COK_CAST_PARALYZED,
    COK_CAST_POTION,
    COK_CAST_ITEM_DAMAGE,
    COK_CAST_CAUSE_SERIOUS,
    COK_CAST_NEUTRALIZE_POISON,
    COK_CAST_POISON,
    COK_CAST_STICKS_TO_SNAKES,
    COK_CAST_CHARM_MONSTERS,
    COK_CAST_CONFUSION,
    COK_CAST_DIMENSION_DOOR,
    COK_CAST_FEAR,
    COK_CAST_FIRE_SHIELD,
    COK_CAST_FUMBLE,
    COK_CAST_ICE_STORM,
    COK_CAST_EMPTY_TEXT,
    /* Damage of the entry's dice through the spell's apply (dkk Flame
     * Strike 5dc5:4160, Ice Storm 48ef: Champions' 5b04:1fc2 and 4914 with
     * other dice and types). */
    COK_CAST_DICE,
    /* The spell applied, saying the entry's text (dkk Barkskin 5dc5:1daa,
     * Fire Touch 4b7d: Champions' kinds of that shape, with words of their
     * own). */
    COK_CAST_SAYING,
    /* 1cbd with no bonus, saying the entry's text (dkk Faerie Fire
     * 5dc5:4391). */
    COK_CAST_MISSILES,
    /* Cure Serious Wounds' heal of 3d8 + 3, the deity's d8 rolled before the
     * targets are counted (dkk Cure Critical Wounds 5dc5:4037). */
    COK_CAST_CURE_CRITICAL,
    /* Death Knights' band C spells (dkk 5dc5), each its routine. */
    COK_CAST_CHARM_MAMMAL,      /* 0x04 Charm Person/Mammal, 1e4d */
    COK_CAST_RESURRECTION,      /* 0x07, 1f70 */
    COK_CAST_RESTORATION,       /* 0x11, 2326 */
    COK_CAST_HARM,              /* 0x28, 2d8e */
    COK_CAST_HEAL,              /* 0x35, 3848 */
    COK_CAST_DEATH_SPELL,       /* 0x38, 398d */
    COK_CAST_DESTROY,           /* 0x3c Disintegrate, 3bb9; 0x48 Flesh to Stone, 40a6 */
    COK_CAST_STONE_TO_FLESH,    /* 0x42, 3cd1 */
    COK_CAST_DISPEL_EVIL,       /* 0x49, 4109 */
    COK_CAST_RAISE_DEAD,        /* 0x4b, 4196 */
    COK_CAST_SLAY_LIVING,       /* 0x4c, 4248 */
    COK_CAST_ENTANGLE,          /* 0x4e, 42f1 */
    COK_CAST_CONE_OF_COLD,      /* 0x5c, 4962 */
    COK_CAST_FEEBLEMIND,        /* 0x5d, 4a04 */
    COK_CAST_YOUTH,             /* 0x60 (the Elixir of Youth's), 4ad7 */
    COK_CAST_POWER_WORD_STUN,   /* 0x6e, 4bd9 */
    COK_CAST_MASS_CHARM,        /* 0x6f, 4c8a */
    COK_CAST_DANCE,             /* 0x71 Otto's Irresistible Dance, 4dd8 */
    COK_CAST_POWER_WORD_BLIND,  /* 0x72, 4e81 */
    COK_CAST_HANDLERS
} cok_cast_handler;

/* The port's effect handlers (effect.c), each a routine of the original's
 * handler table (Champions' DS:6b94 + 4 * id, filled by 5b04:58ed and
 * 3f44:38ea). 0: the id has none (the original calls 0000:0000). */
typedef enum {
    COK_FX_MISSING,
    COK_FX_NOTHING,
    COK_FX_BLESS,
    COK_FX_CURSE,
    COK_FX_SNAKES,
    COK_FX_BREATH,
    COK_FX_KENDER,
    COK_FX_PROTECTION_EVIL,
    COK_FX_PROTECTION_GOOD,
    COK_FX_RESIST_COLD,
    COK_FX_CHARM,
    COK_FX_NEW_FORM,
    COK_FX_TICKING,
    COK_FX_SHIELD,
    COK_FX_RESIST_CHARM_30,
    COK_FX_RESIST_FIRE,
    COK_FX_SILENCED,
    COK_FX_POISONED,
    COK_FX_HAMMER,
    COK_FX_INVISIBLE,
    COK_FX_TARGET_BONUS,
    COK_FX_HELD,
    COK_FX_IMAGES,
    COK_FX_QUARTER_LESS,
    COK_FX_COUGHING,
    COK_FX_BLIND,
    COK_FX_DISEASE,
    COK_FX_CONFUSED,
    COK_FX_MINUS_FOUR,
    COK_FX_BLINK,
    COK_FX_HASTE,
    COK_FX_HASTE_AGING,
    COK_FX_CLOUD,
    COK_FX_AVOID,
    COK_FX_SLOW,
    COK_FX_DRAIN,
    COK_FX_AGAINST_FLAG4,
    COK_FX_IMMOLATE,
    COK_FX_PRAYER,
    COK_FX_COLD_RESISTANT,
    COK_FX_FIRE_RESISTANT,
    COK_FX_ADD_INVISIBLE_1,
    COK_FX_PLUS_TWO,
    COK_FX_DEATH_THROES,
    COK_FX_IMMUNE,
    COK_FX_BURST,
    COK_FX_FIRE_RESISTANCE,
    COK_FX_REGENERATE,
    COK_FX_MINOR_GLOBE,
    COK_FX_POISON,
    COK_FX_ZAP,
    COK_FX_LOSE_WEAPON,
    COK_FX_EXPLODES,
    COK_FX_PARALYSIS,
    COK_FX_REFLECT,
    COK_FX_TERRIBLE,
    COK_FX_UNAFFECTED,
    COK_FX_DISPELLING,
    COK_FX_GIANT_SLAYER,
    COK_FX_GATE,
    COK_FX_BERSERK,
    COK_FX_STENCH,
    COK_FX_FEAR,
    COK_FX_DISPLACEMENT,
    COK_FX_HALF_BLUNT,
    COK_FX_CONSTITUTION_SAVE,
    COK_FX_RESIST_CHARM_90,
    COK_FX_RESIST_CHARM,
    COK_FX_FREE_ACTION,
    COK_FX_COLD_IMMUNE,
    COK_FX_POISON_IMMUNE,
    COK_FX_HALF_EDGED,
    COK_FX_HOLY_WATER,
    COK_FX_MAGIC_WEAPONS,
    COK_FX_SLAYER,
    COK_FX_STUNNED,
    COK_FX_TURN,
    COK_FX_ADD_INVISIBLE_255,
    COK_FX_KNIGHT,
    COK_FX_TERROR,
    COK_FX_FIRE_SHIELD,
    COK_FX_DISRUPT,
    COK_FX_MINUS_TWO,
    COK_FX_MINUS_ONE,
    COK_FX_ITEM,
    /* Death Knights' own (dkk 504d). */
    COK_FX_KENDER_BATTLE,
    COK_FX_HALF_WEAPONS,
    COK_FX_CANCEL,
    COK_FX_SMOKE,
    COK_FX_SMOKED,
    COK_FX_ARMOUR,          /* 0x0d, 0x39, 0x3c: the AC by the entry's value */
    COK_FX_SLOW_MOVEMENT,   /* 0x2a: the rate and the movement halved */
    COK_FX_PLUS_WEAPONS,    /* 0x42: no damage but from items of the entry's bonus */
    COK_FX_TYPE_HALF,       /* 0x53: half damage of the entry's types */
    COK_FX_TYPE_DOUBLE,     /* 0x4b: double */
    COK_FX_TYPE_NONE,       /* 0x41: none */
    COK_FX_DRAIN_LEVELS,    /* 0x43, 0x44: the target loses the entry's levels */
    COK_FX_HEAL_ROUND,      /* 0x54: the entry's hit points healed */
    COK_FX_FIRE_HEALS,      /* 0x4c */
    COK_FX_IRON_GOLEM,      /* 0x57 */
    COK_FX_FLESH_GOLEM,     /* 0x65 */
    COK_FX_FIRE_TOUCH,      /* 0x4a */
    COK_FX_TIER,            /* 0x6e: the tier by the entry's class's level */
    COK_FX_UNSEEN,          /* 0x20 */
    COK_FX_DISRUPT_UNDEAD,  /* 0x75 */
    COK_FX_TURN_BATTLE,     /* 0x6b */
    COK_FX_NAUSEA,          /* 0x1e */
    COK_FX_POISON_COLLAPSE, /* 0x16 */
    /* A monster's attacks on event 0x0e and 0x0f, through the breathe hook
     * (cok_cast_breath) as COK_FX_BREATH: dkk 5dc5:51cc (0x5a, 0x64, 0x68,
     * the effects section's breaths), 4fd3 (0x51, a gaze casting the
     * entry's spell), 4f97 (0x4e, casting the entry's spell), 504d:186e
     * (0x46, flames around). */
    COK_FX_DRAGON_BREATH,
    COK_FX_GAZE,
    COK_FX_CAST,
    COK_FX_FLAMES,
    /* Death Knights' band C effects (dkk 504d). */
    COK_FX_STUN_HIT,        /* 0x02: the target of a hit stunned (the entry's effect) */
    COK_FX_EVIL_AVOID,      /* 0x04: an attacker of creature flag 1 7 worse to hit */
    COK_FX_SILENCE_SPELL,   /* 0x15: silence, in a battle, a spell being cast lost */
    COK_FX_DISPEL_EVIL,     /* 0x22: a hit target of creature flag 1 dispelled */
    COK_FX_BARKSKIN,        /* 0x30: the AC and saves 1 better */
    COK_FX_MIND_BLANK,      /* 0x3a: charms, confusion, paralysis and fear cancelled */
    /* Dark Queen's own (dqk 78e4). */
    COK_FX_PRESENCE,        /* 0x64: the low levels on the other side terrified (the entry's effect) */
    COK_FX_KIN,             /* 0xc3: the entry's effect added while one holds the id */
    COK_FX_QUEEN_RANGER,    /* 0x69: a ranger's damage on a target within a square (flag 0 bit 3) */
    COK_FX_QUEEN_TYPE_CANCEL,       /* 0x06 (78e4:0184), 0x62 (148c): the damage of the entry's type cancelled (00f7) */
    COK_FX_QUEEN_RESIST,            /* 0x0a, 0x14 (01f4, 0313): the type's damage halved, save 3 better */
    COK_FX_QUEEN_BARKSKIN,          /* 0x0d (021d): the save and the attack roll */
    COK_FX_QUEEN_SHIELD,            /* 0x11 (02b9): AC to 0x39, the save, Magic Missile cancelled */
    COK_FX_QUEEN_QUARTER_LESS,      /* 0x1d (0654): the damage a quarter less */
    COK_FX_QUEEN_GLOBE,             /* 0x28 (073b): the spells of level below 8 cancelled */
    COK_FX_QUEEN_GLOBE_MAGIC,       /* 0x39 (0b11): level 4 or below, magic type, cancelled */
    COK_FX_QUEEN_RESISTANT,         /* 0x32, 0x36 (0a22, 0a7e): the type's damage halved, or doubled */
    COK_FX_QUEEN_IMAGES,            /* 0x1c (0580): Mirror Image's images, one lost a hit */
    COK_FX_QUEEN_HASTE,             /* 0x27 (06e8): the movement and the rate doubled, aging */
    COK_FX_QUEEN_SLOW,              /* 0x2a (0877): the movement and the rate halved */
    COK_FX_QUEEN_PRAYER,            /* 0x31 (09d3): the attack and save by the side of the caster */
    COK_FX_QUEEN_MISSILES,          /* 0x29 (0832): Protection from Normal Missiles */
    COK_FX_QUEEN_ADD_INVISIBLE,     /* 0x38 (0acf): Invisibility added on removal, or on adding */
    COK_FX_QUEEN_CHARM,             /* 0x0b (7e76:007a): charm in battle */
    COK_FX_QUEEN_SILENCE,           /* 0x15 (7e76:012c): silence in battle, its block's spell forgotten */
    COK_FX_QUEEN_CONFUSED,          /* 0x23 (7e76:033f): confusion in battle: runs, berserk, enraged */
    COK_FX_QUEEN_TERROR,            /* 0x6f (7e76:0b3c): terror in battle, its block cleared on removal */
    COK_FX_QUEEN_POISON,            /* 0x0f (78e4:023d): poison's damage and its +1-to-hit timer */
    COK_FX_QUEEN_DISEASE,           /* 0x22 (78e4:0696): cause disease, the strength and wasting effects */
    COK_FX_QUEEN_DRAIN,             /* 0x2b (78e4:08ba): the strength drained */
    COK_FX_QUEEN_WASTING,           /* 0x2c (78e4:0920): wasting, the damage and the drain */
    COK_FX_QUEEN_FEEBLEMIND,        /* 0x44 (7e76:06f6) */
    COK_FX_QUEEN_BERSERK,           /* 0x4d (7e76:081f) */
    COK_FX_QUEEN_HAMMER,            /* 0x17 (78e4:0397): c5's */
    COK_FX_QUEEN_FIRE_ABSORB,       /* 0x77 (78e4:2039): fire absorbed at 12 a point of value (d2) */
    COK_FX_QUEEN_SLOW_POISON,       /* 0x16 (78e4:0337): a poisoned holder dies, its 0x0f cured (d2) */
    /* part 35a (the undead against spells and saves) */
    COK_FX_QUEEN_UNDEAD_MIND,       /* 0x8d (78e4:24c8): charm 0x0b and sleep 0x35 cancelled */
    COK_FX_QUEEN_UNDEAD_POISON,     /* 0x8f (78e4:24ea): poison 0x37 and hold 0x34 cancelled, a type 0 save 100 */
    COK_FX_QUEEN_SAVE_20,           /* 0x7e (78e4:2117): a save against damage of type 0x10 rolls 20 */
    /* part 35b (the undead's hits) */
    COK_FX_QUEEN_LEVEL_DRAIN,       /* 0x65, 0x66 (7e76:093b, 0960): the target drained of the entry's levels (17dd) */
    COK_FX_QUEEN_PARALYZE,          /* 0x84, 0x9b (78e4:213a): the target paralyzed (0000) */
    COK_FX_QUEEN_TOUCH_PARALYZE,    /* 0x58 (78e4:12b5): the target within a square paralyzed (0000) */
    COK_FX_QUEEN_MUMMY_ROT,         /* 0xaa (78e4:3620): the target diseased (0xd7, 0xac) */
    /* part 35c: hits on the undead (dqk 78e4) */
    COK_FX_QUEEN_TYPE7_HALF,        /* 0x42 (0e98): a weapon of type byte 7 at 1 or below does half */
    COK_FX_QUEEN_NEEDS_BONUS,       /* 0x67 (1a95 -> 0d35, value 1): no damage below the weapon bonus */
    COK_FX_QUEEN_FIRE_DICE,         /* 0xa8 (35ca): fire and magic damage, plus the dice count */
    COK_FX_QUEEN_BONUS_HALF,        /* 0xa9 (35e8): a weapon of bonus above 0 does half */
    /* part 35d: the larger three of the undead */
    COK_FX_QUEEN_STENCH,            /* 0x89 (78e4:2391): the GHAST's stench at the start of its turn */
    COK_FX_QUEEN_MUMMY_FEAR,        /* 0xab (78e4:36db): the MUMMY's fear at the battle's set-up */
    COK_FX_QUEEN_GAZE,              /* 0x7c (7e76:11d6): the VAMPIREs' gaze, Charm Person (0x0a) cast */
    COK_FX_QUEEN_NAUSEATED,         /* 0x94 (78e4:250b): 0x89's on the GHAST, the attack roll 2 worse */
    /* part 36c: the mages' fire touch, mind guard and the BAKALI's cold */
    COK_FX_QUEEN_FIRE_TOUCH,        /* 0x79, 0x6c (7e76:0ad9): 2d6 of fire at the holder's target, a type 4 save halves */
    COK_FX_QUEEN_MIND_GUARD,        /* 0x7b (78e4:20dd): charm, confusion, hold, feeblemind and 0x6f cancelled when added */
    COK_FX_QUEEN_COLD_WEAK,         /* 0xc0 (78e4:4207): cold damage a fifth worse */
    /* part 36d: the draconians' living powers (dqk 78e4) */
    COK_FX_QUEEN_BAAZ_GRIP,         /* 0xbb (78e4:3f58): the BAAZ's grip, a struck weapon lost (event 5) */
    COK_FX_QUEEN_KAPAK_VENOM,       /* 0xc7 (78e4:4830): the KAPAK's venom, a failed save paralyses (events 2, 3) */
    /* part 36a: the dragons' cone breath */
    COK_FX_QUEEN_BREATH_CONE,       /* 0x53 0x54 0x55 0x60 0xb4 0xca (7e76:12a1): the dragons' cone breath at the start of a fight turn */
    /* part 36b: the dragons' breath (dqk 7e76) */
    COK_FX_QUEEN_BREATH_WIDE,       /* 0x5a, 0xcc (7e76:0ebf): the poison or steam cone, value 3 in round 0, no cap */
    COK_FX_QUEEN_BREATH_BOLT,       /* 0x5b (7e76:10ab): the lightning bolt, value 3 in round 0 or above 3 */
    /* part 36f: the AURAKs' breath and energy bolt (repo tests only) */
    COK_FX_QUEEN_AURAK,             /* 0x97 (78e4:259d): the AURAKs' breath and energy bolt; only a flag-1
                                       removal (148f:017d) reaches it */
    /* part 37a: the IRON GOLEM and the fire monsters (dqk 78e4) */
    COK_FX_QUEEN_GOLEM,             /* 0x4f (78e4:1115): the IRON GOLEM's fire heal (a word sum), slow, always cancel */
    COK_FX_QUEEN_COLD_DOUBLE,       /* 0x86 (78e4:2214): the FIRE MINION's cold doubled */
    COK_FX_QUEEN_FIRE_FED,          /* 0x87 (78e4:2228): the FIRE MINION's fire heal (a byte sum), always cancel */
    COK_FX_QUEEN_FIRE_SHIELD,       /* 0x70 (78e4:1b39): the fire shield zaps an adjacent attacker with doubled damage */
    COK_FX_QUEEN_MINION_BURST,      /* 0x85 (78e4:2152): the FIRE MINION's burst of 1d6 fire (no event list: repo tests) */
    /* part 37b: the spiders' poison (0x40, 0x56) and the UMBER HULK's gaze (0x46) */
    COK_FX_QUEEN_POISON_BITE,       /* 0x40 (78e4:0e7d), 0x56 (78e4:129a): the poisonous bite, 7e76:05b9 (queen_effect.c) */
    COK_FX_QUEEN_HULK_GAZE,         /* 0x46 (78e4:0f6b): the UMBER HULK's gaze, confusion for a failed save (event 0x0e) */
    /* part 37c: the SHAMBLING MOUND's and the GIANT SQUID's engulf, the mound's damage, the smother, held
     * fast and the squeeze (dqk 78e4:3842, 386c, 38c4, 38d5, 4a8d, 3a1f, 3a4d, 7e76:0dc6) */
    COK_FX_QUEEN_MOUND_SHOCK,       /* 0xad (78e4:3842): lightning cancelled, a d8 unused, +8 hit points (ev 6) */
    COK_FX_QUEEN_MOUND_SAVE,        /* 0xae (78e4:386c): fire or cold halved, a made save of a spell kind 0 (ev 5, 6) */
    COK_FX_QUEEN_HALF,              /* 0xaf (78e4:38c4): the damage halved, signed (ev 5) */
    COK_FX_QUEEN_ENGULF,            /* 0xb0 (value 0, 78e4:38d5), 0xd0 (value 1, 78e4:4a8d): the engulf (ev 2, 3) */
    COK_FX_QUEEN_SMOTHER,           /* 0xb1 (78e4:3a1f): suffocates when its value runs out (ev 0x0f) */
    COK_FX_QUEEN_HELD_FAST,         /* 0xb2 (7e76:0dc6): the held's movement 0 at the round's start (ev 0x12) */
    COK_FX_QUEEN_SQUEEZE,           /* 0xb3 (78e4:3a4d): the squeeze on the fight turn and at a death (ev 0x0d, 0x0e) */
    /* part 37f: the GAS SPORE's burst 0xb6, touch 0xb8 and disease 0xb9 (queen_effect.c) */
    COK_FX_QUEEN_SPORE_BURST,       /* 0xb6 (78e4:3bda): the spore's death explodes on the combatants within 2 */
    COK_FX_QUEEN_SPORE_TOUCH,       /* 0xb8 (78e4:3d76): the spore's blow disease 0xb9 on the target, the spore dies */
    COK_FX_QUEEN_SPORE_DISEASE,     /* 0xb9 (78e4:3e15): a flag-1 removal (the timer's end, or a cure) kills the holder */
    /* part 37d: the FIRESHADOW's immolation and ray */
    COK_FX_QUEEN_IMMOLATE,          /* 0xa1 (78e4:2f61): the FIRESHADOW's immolation at the start of its turn: 1d6 of fire */
    COK_FX_QUEEN_SHADOW_RAY,        /* 0xc6 (78e4:45e2): the FIRESHADOW's ray, a line 1 wide and 13 long, 4d4 per target */
    /* part 37e: the FIRESHADOW's skin and green touch (queen_effect.c) */
    COK_FX_QUEEN_SHADOW_SKIN,       /* 0xc5 (78e4:4596): the shadow's skin, a blow from beside with no weapon bonus does 0 */
    COK_FX_QUEEN_GREEN_TOUCH,       /* 0xc9 (78e4:4873): a failed type 4 save adds 0xc4 (one minute) and says "green fire" */
    COK_FX_QUEEN_GREEN_FIRE,        /* 0xc4 (78e4:445c): the green fire's burn on its timer's removal, and its re-add */
    /* part 37g: the BLACK PUDDING, the DISIR and the NPCs' save */
    COK_FX_QUEEN_DISSOLVE,          /* 0xba (78e4:3e36): the PUDDING's touch dissolves readied armour (event 4) */
    COK_FX_QUEEN_PUDDING_SKIN,      /* 0xc1 (78e4:4223): the PUDDING's skin, no damage but from a weapon of bonus 0xff */
    COK_FX_QUEEN_DISIR_HIDE,        /* 0xcd (78e4:49c2): fire damage a fifth less, the save 4 better (events 6, 0x0c) */
    COK_FX_QUEEN_DISIR_VENOM,       /* 0xce (78e4:49e4): a failed save cripples the target with 0xcf (events 2, 3) */
    COK_FX_QUEEN_CRIPPLED,          /* 0xcf (78e4:4a68): the attack roll 1 worse; removing removes a 0xcf (event 0x10) */
    COK_FX_QUEEN_HARDY_SAVE,        /* 0x61 (78e4:140c): the constitution's bonus to a type 4 or 2 save (event 0x0c) */
    /* part 37h: the EYE OF THE DEEP's ray, the GIANT ANEMONE's sting and acid, the troll's regeneration */
    COK_FX_QUEEN_EYE_RAY,           /* 0xd1 (78e4:4bec): the EYE's blinding ray at each fight turn: a type 0 save, 0x34 */
    COK_FX_QUEEN_ANEMONE_STING,     /* 0xd3 (78e4:4def): the ANEMONE's sting after a blow: 1d6 more, 0x34 on a failed save */
    COK_FX_QUEEN_ANEMONE_ACID,      /* 0xd4 (78e4:4e63): the acid on one striking the ANEMONE, word type 0x100 */
    COK_FX_QUEEN_REGENERATE,        /* 0xb5 (78e4:3baa): the troll's regeneration at the round's end */
    /* part 37i: the BEHOLDER's rays and spells (dqk 52db:4fd1, through the stub 2d99:10a3) */
    COK_FX_QUEEN_BEHOLDER,          /* 0x75 (52db:4fd1): the rays, the spells and the pick of its fight turn
                                       (event 0x0e); no flag test */
    /* part 38a: the power-0 weapons (their items' effects, readied: queen_view.c's queen_item_power) */
    COK_FX_QUEEN_HOOPAK,            /* 0x83 (7e76:0c28): the Hoopak's bonus and range (events 4 and 0x0a); no flag test */
    COK_FX_QUEEN_DISRUPT,           /* 0x93 (7e76:0d36): the Mace of Disruption's doubling and kill (event 4; applied_only) */
    COK_FX_QUEEN_DRAGONLANCE,       /* 0xc8 (7e76:0ded): the Footman's Dragonlance's damage on a dragon (event 4) */
    COK_FX_QUEEN_DRAGON_SLAYER,     /* 0xd6 (7e76:0e24): the Dragon Slayer's damage and roll (events 4 and 0x0b) */
    COK_FX_QUEEN_VORPAL,            /* 0x73 (7e76:0b74): the vorpal blade's beheading on a critical (event 2; applied_only) */
    /* part 38b: the worn items (0x3d, 0x59, 0x4a, 0x4e, 0x45) and the spells' guards (0x25, 0x3f, 0x78, 0x20) */
    COK_FX_QUEEN_FIRE_RESIST,       /* 0x3d (78e4:0d99): the fire damage less 2 a pass, floored at the dice; cancelled unless magic */
    COK_FX_QUEEN_DISPLACED,         /* 0x59 (78e4:12f3): the first attack in a battle misses (the attack roll 0xff) */
    COK_FX_QUEEN_SPEED,             /* 0x4a (78e4:10e0): DS:b1c6 doubled at the round's start (177e:0a5f then overwrites it) */
    COK_FX_QUEEN_LUCK,              /* 0x4e (78e4:1106): the save roll 1 better (no list holds it; only its removal runs) */
    COK_FX_QUEEN_ANIMAL_HIDE,       /* 0x45 (78e4:0f33): the attack roll 4 less when the holder's flags hold 0x45 and no 0x18 */
    COK_FX_QUEEN_BLINK,             /* 0x25 (7e76:058c): untargetable and the attack roll 0xff, when the block's initiative word (+3) is 0 */
    COK_FX_QUEEN_MINOR_GLOBE,       /* 0x3f (78e4:0e3e): a spell of level 3 or below with magic cancelled */
    COK_FX_QUEEN_TERRIFIED,         /* 0x78 (78e4:20ab): the damage 2 less (floored at 0), the attack roll 2 less; no flag test */
    COK_FX_QUEEN_DISPEL_EVIL,       /* 0x20 (7e76:028c): dispels an evil target that fails a type 4 save (queen_effect.c) */
    /* part 38c: the GORGON's stone breath (dqk 78e4:425b) */
    COK_FX_QUEEN_GORGON_BREATH,     /* 0xcb (78e4:425b): the GORGON's cone at each fight turn, a failed save kills (ev 0x0e) */
    /* part 38d: the timers (0x3e, 0xd7, 0xac, 0x6e: flag-1 removals) and the underwater blow (0x95) */
    COK_FX_QUEEN_MENDING,           /* 0x3e (78e4:0df6), 0xd7 (78e4:4ee7): re-added by its id's minutes, a hit point healed */
    COK_FX_QUEEN_ROT,               /* 0xac (78e4:37aa): the rot's charisma loss, re-added while the value counts down */
    COK_FX_QUEEN_CURES_BACK,        /* 0x6e (78e4:1b0b): the paladin's cures on a flag-1 removal only */
    COK_FX_QUEEN_UNDERWATER,        /* 0x95 (78e4:2515): the blow's damage underwater (event 4, no flag test) */
    /* part 38e: the stoning and paralysing gazes (event 0x0e, applied_only; repo tests only) */
    COK_FX_QUEEN_STONE_GAZE,        /* 0x3a (78e4:0b50): the aim, the gaze's missile, a type 1 save, then status 7 */
    COK_FX_QUEEN_PARALYSE_GAZE,     /* 0x72 (78e4:1c12): the aim, the gaze's missile, the type 0x10, a type 1 save
                                       (bonus 3), then 0x34 for 10 minutes */
    /* part 38f: the touches and blows (queen_effect.c; the 0x8b bite is COK_FX_QUEEN_POISON_BITE's row) */
    COK_FX_QUEEN_STONE_TOUCH,       /* 0x41 (7e76:069f): a failed type 1 save turns the target to stone (events 2, 3) */
    COK_FX_QUEEN_STUN_TOUCH,        /* 0x81 (7e76:0bc0): a failed type 1 save stuns the target with 0x82 (event 2) */
    COK_FX_QUEEN_STUNNED,           /* 0x82 (78e4:2128): the stunned holder's turn ends (event 7); no flag test */
    COK_FX_QUEEN_SHOCK_TOUCH,       /* 0x68 (7e76:0985): 4d6 of type 9 (fire and magic), a type 4 save halves (event 3); no flag test */
    COK_FX_QUEEN_GIANT_BANE,        /* 0x4b (7e76:07c8): 6d6 and the strength bonus on a giant target (event 4) */
    COK_FX_QUEEN_BANE_PLUS3,        /* 0x91 (7e76:0d07): +3 to the damage on a reptile target (event 4); no flag test */
    /* part 38g: the struck defences (0x43, 0x50, 0x51, 0x52), the second slot's attacks (0x63), the gains (0x71) and
     * effect 0x7f's node, read as an item (a stop) */
    COK_FX_QUEEN_HALF_TYPE80,       /* 0x43 (78e4:0eeb): a struck item of type byte 7 with 0x80 does half (type7_half's bit) */
    COK_FX_QUEEN_HALF_BONUS,        /* 0x50 (value 3), 0x51 (value 4) (78e4:11d1, 1214): a struck item of bonus below the value does half */
    COK_FX_QUEEN_SLAIN_BY_TYPE,     /* 0x52 (78e4:1257): a struck item of type 0x4a kills its holder ("is slain") */
    COK_FX_QUEEN_SECOND_ATTACKS,    /* 0x63 (78e4:14a6): the second slot's attacks at the round's start, 8 or 4 (a d4) */
    COK_FX_QUEEN_GAINS,             /* 0x71 (78e4:1bd5): "gains Giant Strength" when added (applied_only) */
    COK_FX_QUEEN_POWER_NODE,        /* 0x7f (78e4:4f34): the item power's routine, read on a node: an undefined stop */
    /* part 38h: the natural attacks by form */
    COK_FX_QUEEN_FORM_BLADE,        /* 0x74 (78e4:1df6): the blade by form, the damage roll and its text (event 4; no flag test) */
    /* part 38i: the side changes (dqk 7e76:09e8 and 78e4:227f, queen_effect.c's sides_*; no event lists hold them) */
    COK_FX_QUEEN_TURNCOAT,          /* 0x6b (7e76:09e8): the holder turns to the other side, both ways */
    COK_FX_QUEEN_BERSERK_SIDE,      /* 0x88 (78e4:227f): the turn to the other side in a battle, the removal clears it */
    /* part 39a: the death throes (queen_lists.c): the holder joins its list (0x9a BOZAK, 0xbc, 0xbd) on a death */
    COK_FX_QUEEN_THROES,            /* 0x9a (78e4:2b1e), 0xbc (78e4:4147), 0xbd (78e4:41a7): the list by the node's id */
    /* part 39b: the AURAK's revivals (queen_effect.c): the rising 0x98 and 0xa0 (one kind), the rage 0xa2 and the spent 0xa3 */
    COK_FX_QUEEN_AURAK_RISES,       /* 0x98 (78e4:287d, ev 0x0d and 0x0e) and 0xa0 (78e4:2e60, ev 0x0d): the AURAK put back */
    COK_FX_QUEEN_AURAK_RAGE,        /* 0xa2 (78e4:30a9, ev 0x0a): the attack roll and the two armour bytes 2 more */
    COK_FX_QUEEN_AURAK_SPENT,       /* 0xa3 (78e4:30c2): a flag-1 removal only: the spent AURAK's adds and removals */
    /* part 39c: the AURAK's blast (0xa6, 78e4:317f; queen_effect.c's blast_) and zap (0xa7, 78e4:3441) */
    COK_FX_QUEEN_AURAK_BLAST,       /* 0xa6 (78e4:317f): a flag-1 removal explodes the holder (its kill) and hurts the area */
    COK_FX_QUEEN_AURAK_ZAP,         /* 0xa7 (78e4:3441): the start of the holder's turn zaps the first enemy in its area */
    /* part 39e: the cough (7e76:01fb; events 0x0b and 0x0f, no flag test): the holder's may-use and may-cast end, -2 on its AC bytes */
    COK_FX_QUEEN_COUGH,             /* 0x1e (7e76:01fb): the stinking cloud's cough (queen_effect.c) */
    /* part 39g: the KAPAK's acid pools (0x9c, 78e4:2d38, and queen_cloud.c's pool 78e4:2b7e) and the lost weapon (0x99,
     * 78e4:2949, the disarm); neither tests its removing flag */
    COK_FX_QUEEN_ACID_POOLS,        /* 0x9c (78e4:2d38): a holder at 0 hit points or inactive lays acid pools round its square */
    COK_FX_QUEEN_DISARM,            /* 0x99 (78e4:2949): a killer at distance 1 may lose the weapon it struck with */
    COK_FX_HANDLERS
} cok_effect_handler;

/* How long a spell lasts where it is not the caster level times byte 5
 * of the spell table plus byte 4 (cok_cast_duration, 5b04:0f78). */
typedef enum {
    COK_DURATION_FIXED,       /* minutes */
    COK_DURATION_D6_TENS,     /* 1d6 * 10 */
    COK_DURATION_5D4,         /* 5d4 */
    COK_DURATION_D4_TENS_40,  /* 1d4 * 10 + 40 */
    COK_DURATION_INVISIBLE,   /* 2d10 * 10 in combat, else (1d10 + 10) * 10 */
} cok_duration_rule;

#endif
