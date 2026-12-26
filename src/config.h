#ifndef COK_CONFIG_H
#define COK_CONFIG_H

#include "sound.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* KRYNN.CFG, as startup reads it (11c7:031a): Read(f, c) and ReadLn for
 * the first line, the display (DS:4b76): 'E' EGA, 'T' Tandy, any other
 * character CGA (the setup's [1] CGA writes 'C'); then Read(f, c) for the
 * second, the sound device (DS:577a): 'C', 'R', 'A', 'T' or 'P' give 0-4,
 * any other character 5, none (the letters are the rules'
 * setup.sound_devices: Death Knights' have no 'R'). Upper case only,
 * nothing skipped before them. Turbo Pascal's text reads end a line at a
 * CR, a LF after it skipped, and stop at the end or a Ctrl-Z, where Read gives Ctrl-Z: so an
 * empty file is CGA, and an empty second line, a single line or LF-only
 * line ends (the whole file one line) give no sound. */
/* The display mode, DS:4b76, as startup sets it from KRYNN.CFG's first line
 * (11c7:031a): CGA (video mode 4, 320x200 in 4 colours), EGA (mode 0xd) or
 * the Tandy's mode 9, both 16 colours. VGA (256 colours, mode 13h) is the
 * Dark Queen's own display, its default: the others never show it. */
typedef enum { COK_DISPLAY_CGA, COK_DISPLAY_EGA, COK_DISPLAY_TANDY, COK_DISPLAY_VGA } cok_display;

/* The rest of the file, as startup reads it on: the third line's first
 * character, the alternate input (J the joystick, DS:89ce; M the mouse,
 * DS:8986; N neither; anything else leaves both as they were, off); the
 * fourth line, the save path (DS:5784, string[255], ReadLn), which the
 * port's --saves replaces; the fifth's first character, F setting DS:4b26,
 * which nothing reads; then 177c:0000 keeps the joystick (DS:89ce) only
 * if stick 1 can be read, and only then are seven pairs of integers read,
 * a line each: its X and Y thresholds (DS:8996, 89a4, a word each). The
 * fields are DS's as 11c7:031a leaves them, on a machine with a stick or
 * without (cok_config_parse_stick); the mouse stays as the file says
 * until the game's start resets the driver (1743:0000 at 3e99:0085,
 * cok_adventure_mouse_startup), which turns it off without one. */
typedef struct {
    cok_display display;
    cok_sound_device sound;
    bool joystick, mouse;
    /* The third line's first character as read (Ctrl-Z at the end): the
     * rules' setup.input_unset says what another than J, M or N means. */
    char input;
    char save_path[256];
    /* dkk: the line after it, Champions' saved games' path (DS:99a4),
     * which the port takes from --import; empty in Champions'. */
    char other_path[256];
    bool f_line;
    uint16_t joystick_x[7], joystick_y[7];
    /* A file of bytes' display (DQK.CFG's word 0: 0 VGA, 1 EGA, 2 Tandy,
     * which the game checks against the adapter it finds, 6478:00e2); 0
     * from a text file. */
    uint16_t video;
} cok_config;

/* "CGA", "EGA", "Tandy" or "VGA". */
const char *cok_display_name(cok_display display);

cok_config cok_config_parse(const uint8_t *text, size_t size);
/* As startup reads it on a machine with a joystick (stick) or without one,
 * as the port's: cok_config_parse is the latter. */
cok_config cok_config_parse_stick(const uint8_t *text, size_t size, bool stick);
/* As the game's startup reads its file: the rules' files.config_paths
 * paths after the third line (cok_config_parse_stick reads Champions' 1). */
cok_config cok_config_parse_game(const cok_rules *rules, const uint8_t *text, size_t size,
                                 bool stick);
/* The Dark Queen of Krynn's DQK.CFG (dqk 6478:0000 reads its 0x90 bytes
 * to DS:acd6; INSTALL.EXE writes it, the game never): u16 at 0 the
 * display (video), u16 at 2 the sound (INSTALL's list: 0 the speaker, 1
 * the Tandy, 2 the AdLib, 3 the Sound Blaster (its music the AdLib's
 * driver, 1fd3:000b), 4 the MT-32, 5 the MT-32 and the Sound Blaster's
 * effects, 6 none: the port's speaker, Tandy, AdLib, Sound Blaster, MT-32,
 * MT-32 and Sound Blaster, and none; 7 and more none, as the original's table
 * runs past its end), the drives' letters at 4 and 6 (unread), at 10 the
 * save floppy's (0 the hard disk's), then 66 bytes at 12 Death Knights'
 * save path (DS:ace2, other_path: the import's, 604b:2bcf) and 66 at 78
 * the game's path (unread). False, config unchanged, for fewer than 0x90
 * bytes. */
bool cok_config_parse_bytes(const uint8_t *bytes, size_t size, cok_config *config);
/* What a game whose file of bytes names its display says when the
 * display is not that one (dqk 6478:00e2, DS:611a, 6133: the port draws
 * VGA alone): "Installed for EGA only!" for 1, "Installed for TANDY 16
 * color only!" for 2; NULL for VGA's 0 and the rest. */
const char *cok_config_installed_for(const cok_config *config);
/* Read the file at path into *config. Returns false, config unchanged,
 * when it cannot be opened or read. With _stick, as cok_config_parse_stick
 * reads it. */
bool cok_config_read_file(const char *path, cok_config *config);
bool cok_config_read_file_stick(const char *path, cok_config *config, bool stick);
bool cok_config_read_file_game(const cok_rules *rules, const char *path, cok_config *config,
                               bool stick);
/* (A file of bytes, the rules' files.config_bytes: false where it gives
 * fewer, errno EINVAL.) */
/* Read ASSETS/KRYNN.CFG (or krynn.cfg; the rules' files.config) into
 * *config. Returns false, config unchanged, when there is none or it
 * cannot be read. */
bool cok_config_read(const cok_rules *rules, const char *assets, cok_config *config);
/* Where the port keeps KRYNN.CFG (the rules' files.config), which the
 * original reads and writes in its directory: option (--config FILE) if
 * given; else SAVES/KRYNN.CFG or krynn.cfg, the port's own; else the one
 * in ASSETS, as a copy of the original's directory holds it. saves and
 * assets may be NULL. Returns true with path the file found, false
 * without (path then as write_path). write_path is where the setup and
 * Initialize Mouse/Joystick write it: option, the file found in SAVES, or
 * SAVES/KRYNN.CFG; empty for nowhere (no saves). The port never writes
 * into the assets directory. A file of the rules' files.config_folder is
 * looked for in that folder of ASSETS (dqk disk1\dqk.cfg, DS:608e). */
bool cok_config_find(const cok_rules *rules, const char *option, const char *saves,
                     const char *assets, char *path, char *write_path, size_t size);
/* DIR/NAME in upper case, else in lower case, whichever exists as a
 * regular file, into path. */
bool cok_config_find_named(const char *name, const char *dir, char *path, size_t size);
/* Initialize Mouse/Joystick's rewrite (4def:5cc7): lines 1, 2, 4 and 5 of
 * from as ReadLn reads them into string[255]s (empty if it cannot be
 * read), input ('M', 'J' or 'N') as line 3, then the joystick's fourteen
 * numbers, x[i] and y[i] in turn in decimal, zeros where they are NULL,
 * CR LF after each, into to. Returns false if it cannot be written. */
bool cok_config_rewrite(const char *from, const char *to, char input, const uint16_t x[7],
                        const uint16_t y[7]);
/* The front ends' --display ega|tandy|cga and --sound tandy|adlib|speaker|blaster|off:
 * false, *out unchanged, for another name. blaster (the Sound Blaster's effects with the
 * AdLib's music) is Dark Queen's only: a front end refuses it for another game. */
bool cok_config_display_option(const char *name, cok_display *out);
bool cok_config_sound_option(const char *name, cok_sound_device *out);
/* Say on standard error, for what ("display", "sound"), that there is no
 * KRYNN.CFG where cok_config_find looked (option, or SAVES and ASSETS) and
 * the Tandy is taken. */
void cok_config_missing(const cok_rules *rules, const char *what, const char *option,
                        const char *saves, const char *assets);

#endif
