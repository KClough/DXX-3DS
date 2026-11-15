/*
 * Nintendo 3DS bottom-screen panel (D2): a touch panel drawn on the bottom-screen
 * text console (40x30 characters of 8x8 pixels, 320x240) while a level is played.
 *
 *   row  0      shield, energy, lives, keys
 *   rows 1-4    primary weapons:   ten 32x32 cells, a picture and ammo/laser level
 *   rows 5-8    secondary weapons: the same            (tap a cell to select it)
 *   row  9      Guide-Bot heading
 *   rows 10-21  Guide-Bot commands: the escort menu's 0-9 and T, as buttons
 *   rows 23-26  buttons: Map, Rear view, Headlight, Energy->Shield (hold), Menu
 *   rows 27-29  log: everything else printed to the console scrolls here
 *
 * The weapon pictures are the cockpit's (Weapon_info[].picture), decoded and scaled
 * into the console's framebuffer, next to its text.
 */

#ifdef __3DS__

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <3ds.h>

#include "panel3ds.h"
#include "game.h"
#include "player.h"
#include "weapon.h"
#include "laser.h"
#include "text.h"
#include "kconfig.h"
#include "window.h"
#include "gameseq.h"
#include "newdemo.h"
#include "automap.h"
#include "escort.h"
#include "playsave.h"
#include "gr.h"
#include "piggy.h"
#include "bm.h"
#include "rle.h"

extern int game_menu_3ds(void);

#define COLS		40
#define PANEL_ROWS	27
#define LOG_ROW		27
#define LOG_ROWS	3

#define CELL_W		32	// weapon cell, pixels: a 32x24 picture over one text row
#define CELL_PIC_H	24
#define PRIM_ROW	1	// first text row of the primary cells
#define SEC_ROW		5
#define CELL_ROWS	4	// text rows per cell (3 picture + 1 label)
#define ICON_W		30
#define ICON_H		22

#define GUIDE_HEAD_ROW	9
#define GUIDE_ROW	10
#define GUIDE_BTN_ROWS	3
#define GUIDE_COLS	3
#define GUIDE_LINES	4
#define GUIDE_X(c)	((c) * COLS / GUIDE_COLS)

#define BTN_ROW		23
#define BTN_ROWS	4
#define N_BTN		5
#define BTN_X(b)	((b) * COLS / N_BTN)

#define ESC_RESET	"\x1b[0m"
#define ESC_REV		"\x1b[7m"
#define ESC_BRIGHT	"\x1b[37;1m"
#define ESC_DIM		"\x1b[37;2m"
#define ESC_LOW		"\x1b[33m"
#define ESC_HEAD	"\x1b[36;1m"

enum { BTN_MAP, BTN_REAR, BTN_LIGHT, BTN_CONVERT, BTN_MENU };

typedef struct {
	int shields, energy, lives, flags, laser_level, primary, secondary, rear;
	int has[2][10];
	int ammo[2][10];
	int guide_goal, guide_quiet;
} panel_state;

static PrintConsole panel_con;
static PrintConsole *log_con = NULL;
static void *log_fb = NULL;
static panel_state last;
static int drawn = 0;
static int touch_held = 0;
static int converter_held = 0;

/* ---- Guide-Bot commands -------------------------------------------------------- */

// Grid order: the commands players use most first. cmd is the escort menu key (0-9),
// or 10 for T (messages on/off); -1 is an empty slot.
static const struct { const char *label; int cmd; } guide_btn[GUIDE_COLS * GUIDE_LINES] = {
	{ "Next goal", 0 },  { "Find exit", 9 },  { "Energy", 1 },
	{ "Energy ctr", 2 }, { "Shield", 3 },     { "Powerup", 4 },
	{ "Robot", 5 },      { "Hostage", 6 },    { "My drops", 8 },
	{ "Stay away", 7 },  { "Messages", 10 },  { NULL, -1 },
};
static const char *guide_goal_name[10] = {
	"next goal", "energy", "energy center", "shield", "powerup",
	"robot", "hostage", "staying away", "your drops", "the exit",
};

/* ---- State --------------------------------------------------------------------- */

static int n_weapons(int secondary)
{
	return secondary ? MAX_SECONDARY_WEAPONS : MAX_PRIMARY_WEAPONS;
}

static void read_state(panel_state *s)
{
	player *p = &Players[Player_num];
	int sec, w;

	memset(s, 0, sizeof(*s));
	s->shields = f2ir(p->shields);
	s->energy = f2ir(p->energy);
	s->lives = p->lives;
	s->flags = p->flags;
	s->laser_level = p->laser_level;
	s->primary = Primary_weapon;
	s->secondary = Secondary_weapon;
	s->rear = Rear_view;
	s->guide_goal = escort_command_index_3ds();
	s->guide_quiet = escort_messages_suppressed_3ds();
	for (sec = 0; sec < 2; sec++)
		for (w = 0; w < n_weapons(sec); w++)
		{
			s->has[sec][w] = player_has_weapon(w, sec);
			s->ammo[sec][w] = sec ? p->secondary_ammo[w]
			                      : (w == VULCAN_INDEX || w == GAUSS_INDEX)
			                        ? f2i((unsigned int)p->primary_ammo[VULCAN_INDEX] * VULCAN_AMMO_SCALE) : 0;
		}
}

/* ---- Console text -------------------------------------------------------------- */

/* Make sure the log console is confined to the bottom rows. SDL creates the console
   with each video mode set, so redo it (and redraw everything) when that happens. */
static int setup_consoles(void)
{
	PrintConsole *cur = consoleSelect(NULL);

	consoleSelect(cur);
	if (!cur || cur == &panel_con)
		return 0;
	if (cur != log_con || cur->frameBuffer != log_fb || cur->windowY != LOG_ROW)
	{
		log_con = cur;
		log_fb = cur->frameBuffer;
		consoleSetWindow(log_con, 0, LOG_ROW, COLS, LOG_ROWS);
		drawn = 0;
	}
	panel_con = *log_con;
	consoleSetWindow(&panel_con, 0, 0, COLS, PANEL_ROWS);
	return 1;
}

static void at(int row, int col)
{
	printf("\x1b[%d;%dH", row + 1, col + 1);
}

// Print exactly `width` characters at (row, col).
static void field(int row, int col, int width, const char *style, const char *text)
{
	char buf[COLS + 1];

	snprintf(buf, sizeof(buf), "%-*.*s", width, width, text);
	at(row, col);
	printf("%s%s" ESC_RESET, style, buf);
}

/* ---- Pixels: the console's framebuffer (RGB565, rotated 90 degrees) ------------ */

#define PANEL_RGB(r, g, b)	((u16)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))

static void fill(int x, int y, int w, int h, u16 c)
{
	u16 *fb = log_fb;
	int i, j;

	for (i = x; i < x + w; i++)
		for (j = y; j < y + h; j++)
			fb[i * 240 + (239 - j)] = c;
}

static u16 dim(u16 c, int shift)
{
	int r = (c >> 11) >> shift, g = ((c >> 5) & 63) >> shift, b = (c & 31) >> shift;

	return (u16)((r << 11) | (g << 5) | b);
}

/* Weapon pictures, scaled to ICON_W x ICON_H in the level's palette; 0 = background.
   Rebuilt for each level (D2 levels have their own palettes). */
static u16 icon[2][10][ICON_W * ICON_H];
static int icon_ready[2][10];

static void make_icon(int sec, int w)
{
	int info = sec ? Secondary_weapon_to_weapon_info[w] : Primary_weapon_to_weapon_info[w];
	grs_bitmap *bm;
	ubyte *pix;
	int bw, bh, x, y, scale_num, scale_den, ox, oy;
	u16 *out = icon[sec][w];

	memset(out, 0, sizeof(icon[sec][w]));
	icon_ready[sec][w] = 1;

	PIGGY_PAGE_IN(Weapon_info[info].picture);
	bm = &GameBitmaps[Weapon_info[info].picture.index];
	bw = bm->bm_w;
	bh = bm->bm_h;
	if (!bm->bm_data || bw <= 0 || bh <= 0 || !(pix = malloc(bw * bh)))
		return;

	if (bm->bm_flags & BM_FLAG_RLE)
	{
		int big = (bm->bm_flags & BM_FLAG_RLE_BIG) != 0;
		ubyte *src = &bm->bm_data[4 + bh * (big ? 2 : 1)];

		for (y = 0; y < bh; y++)
		{
			memset(pix + y * bw, TRANSPARENCY_COLOR, bw);
			gr_rle_expand_scanline(pix + y * bw, src, 0, bw - 1);
			src += big ? INTEL_SHORT(*(short *)&bm->bm_data[4 + 2 * y]) : bm->bm_data[4 + y];
		}
	}
	else
		for (y = 0; y < bh; y++)
			memcpy(pix + y * bw, bm->bm_data + y * bm->bm_rowsize, bw);

	// Fit inside ICON_W x ICON_H, keeping the aspect ratio, centred.
	if (bw * ICON_H > bh * ICON_W)
		scale_num = ICON_W, scale_den = bw;
	else
		scale_num = ICON_H, scale_den = bh;
	ox = (ICON_W - bw * scale_num / scale_den) / 2;
	oy = (ICON_H - bh * scale_num / scale_den) / 2;
	for (y = 0; y < bh * scale_num / scale_den && y + oy < ICON_H; y++)
		for (x = 0; x < bw * scale_num / scale_den && x + ox < ICON_W; x++)
		{
			int c = pix[(y * scale_den / scale_num) * bw + x * scale_den / scale_num];
			u16 v;

			if (c == TRANSPARENCY_COLOR)
				continue;
			v = PANEL_RGB(gr_palette[c * 3] * 4, gr_palette[c * 3 + 1] * 4, gr_palette[c * 3 + 2] * 4);
			out[(y + oy) * ICON_W + x + ox] = v ? v : 0x0821;	// keep real black visible
		}
	free(pix);
}

static void draw_cell(const panel_state *s, int sec, int w)
{
	int x = w * CELL_W, y = (sec ? SEC_ROW : PRIM_ROW) * 8;
	int has = s->has[sec][w], selected = (sec ? s->secondary : s->primary) == w;
	int shift = has == HAS_ALL ? 0 : (has & HAS_WEAPON_FLAG) ? 1 : 3;	// full, no ammo, not owned
	u16 bg = selected ? PANEL_RGB(24, 40, 96) : 0;
	const u16 *ic;
	char label[8] = "";
	int i, j;

	if (!icon_ready[sec][w])
		make_icon(sec, w);
	ic = icon[sec][w];

	fill(x, y, CELL_W, CELL_PIC_H, bg);
	for (j = 0; j < ICON_H; j++)
		for (i = 0; i < ICON_W; i++)
			if (ic[j * ICON_W + i])
				fill(x + 1 + i, y + 1 + j, 1, 1, shift ? dim(ic[j * ICON_W + i], shift) : ic[j * ICON_W + i]);
	if (selected)
	{
		u16 hi = PANEL_RGB(255, 220, 64);

		fill(x, y, CELL_W, 1, hi);
		fill(x, y + CELL_PIC_H - 1, CELL_W, 1, hi);
		fill(x, y, 1, CELL_PIC_H, hi);
		fill(x + CELL_W - 1, y, 1, CELL_PIC_H, hi);
	}

	// Label under the picture: laser level, or ammo.
	if (!sec && (w == LASER_INDEX || w == SUPER_LASER_INDEX))
	{
		int lvl = s->laser_level;

		if (w == LASER_INDEX && lvl > MAX_LASER_LEVEL)
			lvl = MAX_LASER_LEVEL;
		if ((has & HAS_WEAPON_FLAG))
			snprintf(label, sizeof(label), "L%d%s", lvl + 1, (s->flags & PLAYER_FLAGS_QUAD_LASERS) ? "Q" : "");
	}
	else if ((has & HAS_WEAPON_FLAG) || s->ammo[sec][w])
	{
		int n = s->ammo[sec][w];

		if (n >= 1000)
			snprintf(label, sizeof(label), "%dk", n / 1000);
		else if (n || sec)
			snprintf(label, sizeof(label), "%d", n);
	}
	{
		char text[8];
		int pad = (3 - (int)strlen(label)) / 2;

		snprintf(text, sizeof(text), "%*s%s", pad < 0 ? 0 : pad, "", label);
		field((sec ? SEC_ROW : PRIM_ROW) + CELL_ROWS - 1, w * 4, 3,
		      selected ? ESC_REV ESC_BRIGHT : has == HAS_ALL ? ESC_BRIGHT : has ? ESC_LOW : ESC_DIM, text);
		field((sec ? SEC_ROW : PRIM_ROW) + CELL_ROWS - 1, w * 4 + 3, 1, "", "");
	}
}

/* ---- Guide-Bot grid and buttons ------------------------------------------------ */

static void draw_guide(const panel_state *s)
{
	char text[COLS + 1];
	int b, r;

	snprintf(text, sizeof(text), " GUIDE-BOT%s%s  goal: %s", strcmp(PlayerCfg.GuidebotName, "GUIDE-BOT") ? " " : "",
	         strcmp(PlayerCfg.GuidebotName, "GUIDE-BOT") ? PlayerCfg.GuidebotName : "",
	         guide_goal_name[s->guide_goal]);
	field(GUIDE_HEAD_ROW, 0, COLS, ESC_HEAD, text);

	for (b = 0; b < GUIDE_COLS * GUIDE_LINES; b++)
	{
		int c = b % GUIDE_COLS, row = GUIDE_ROW + (b / GUIDE_COLS) * GUIDE_BTN_ROWS;
		int x = GUIDE_X(c), w = GUIDE_X(c + 1) - x;
		int cmd = guide_btn[b].cmd;
		int on = cmd == 10 ? !s->guide_quiet : cmd >= 0 && cmd == s->guide_goal && cmd != 0;
		char label[COLS + 1];
		const char *style = cmd < 0 ? "" : on ? "\x1b[43;30m" : "\x1b[44;37;1m";

		if (cmd == 10)
			snprintf(label, sizeof(label), "Msgs %s", s->guide_quiet ? "OFF" : "ON");
		else
			snprintf(label, sizeof(label), "%s", guide_btn[b].label ? guide_btn[b].label : "");
		for (r = 0; r < GUIDE_BTN_ROWS; r++)
		{
			char line[COLS + 1];
			int pad = (w - 1 - (int)strlen(label)) / 2;

			snprintf(line, sizeof(line), "%*s%s", pad < 0 ? 0 : pad, "", r == 1 ? label : "");
			field(row + r, x, w - 1, r == GUIDE_BTN_ROWS - 1 ? "" : style, r == GUIDE_BTN_ROWS - 1 ? "" : line);
			field(row + r, x + w - 1, 1, "", "");
		}
	}
	field(GUIDE_ROW + GUIDE_LINES * GUIDE_BTN_ROWS, 0, COLS, "", "");
}

static int guide_at(int row, int col)
{
	int r, c, b;

	if (row < GUIDE_ROW || row >= GUIDE_ROW + GUIDE_LINES * GUIDE_BTN_ROWS)
		return -1;
	r = (row - GUIDE_ROW) / GUIDE_BTN_ROWS;
	for (c = 0; c < GUIDE_COLS - 1 && col >= GUIDE_X(c + 1); c++)
		;
	b = r * GUIDE_COLS + c;
	return guide_btn[b].cmd;
}

static const char *button_label(const panel_state *s, int b)
{
	switch (b)
	{
		case BTN_MAP:     return "MAP";
		case BTN_REAR:    return s->rear ? "FRONT" : "REAR";
		case BTN_LIGHT:   return (s->flags & PLAYER_FLAGS_HEADLIGHT_ON) ? "LIGHT*" : "LIGHT";
		case BTN_CONVERT: return "E>SHLD";
		default:          return "MENU";
	}
}

static int button_enabled(const panel_state *s, int b)
{
	if (b == BTN_LIGHT)
		return (s->flags & PLAYER_FLAGS_HEADLIGHT) != 0;
	if (b == BTN_CONVERT)
		return (s->flags & PLAYER_FLAGS_CONVERTER) != 0;
	return 1;
}

static void draw_buttons(const panel_state *s)
{
	static const char *bg[N_BTN] = { "\x1b[44m", "\x1b[42m", "\x1b[45m", "\x1b[46m", "\x1b[41m" };
	int b, r;

	for (b = 0; b < N_BTN; b++)
	{
		int w = BTN_X(b + 1) - BTN_X(b);
		char style[24], label[COLS + 1];
		const char *l = button_label(s, b);
		int pad = (w - 1 - (int)strlen(l)) / 2;

		if (pad < 0)
			pad = 0;
		snprintf(style, sizeof(style), "%s%s", bg[b], button_enabled(s, b) ? ESC_BRIGHT : "\x1b[30m");
		snprintf(label, sizeof(label), "%*s%s", pad, "", l);
		for (r = 0; r < BTN_ROWS; r++)
		{
			field(BTN_ROW + r, BTN_X(b), w - 1, style, r == BTN_ROWS / 2 - 1 ? label : "");
			// The gap after each button. The very last cell of the panel stays unwritten:
			// printing there would wrap the cursor into a scroll.
			if (!(r == BTN_ROWS - 1 && b == N_BTN - 1))
				field(BTN_ROW + r, BTN_X(b) + w - 1, 1, "", "");
		}
	}
}

static int button_at(int col)
{
	int b;

	for (b = 0; b < N_BTN - 1 && col >= BTN_X(b + 1); b++)
		;
	return b;
}

static void draw(const panel_state *s)
{
	char text[COLS + 1];
	int sec, w;

	snprintf(text, sizeof(text), " SHIELD %3d  ENERGY %3d  LIVES %d", s->shields, s->energy, s->lives);
	field(0, 0, COLS - 9, ESC_REV ESC_BRIGHT, text);
	field(0, COLS - 9, 3, (s->flags & PLAYER_FLAGS_BLUE_KEY) ? "\x1b[44;37;1m" : ESC_REV, " B ");
	field(0, COLS - 6, 3, (s->flags & PLAYER_FLAGS_GOLD_KEY) ? "\x1b[43;30m" : ESC_REV, " Y ");
	field(0, COLS - 3, 3, (s->flags & PLAYER_FLAGS_RED_KEY) ? "\x1b[41;37;1m" : ESC_REV, " R ");

	for (sec = 0; sec < 2; sec++)
		for (w = 0; w < n_weapons(sec); w++)
			draw_cell(s, sec, w);
	draw_guide(s);
	draw_buttons(s);
	// The panel's last character cell can't be printed to (the cursor would wrap
	// into a scroll), so clear whatever the log left there with pixels.
	fill((COLS - 1) * 8, (PANEL_ROWS - 1) * 8, 8, 8, 0);
}

/* ---- Touch --------------------------------------------------------------------- */

// Returns 1 if the game window was closed.
static int tap(int px, int py)
{
	int row = py / 8, col = px / 8, cmd;

	if (row >= PRIM_ROW && row < SEC_ROW + CELL_ROWS)
	{
		int sec = row >= SEC_ROW, w = px / CELL_W;

		if (w < n_weapons(sec) && !Player_is_dead && player_has_weapon(w, sec) == HAS_ALL)
			select_weapon(w, sec, 1, 1);
		return 0;
	}
	if ((cmd = guide_at(row, col)) >= 0)
	{
		if (cmd == 10)
			escort_toggle_messages_3ds();
		else
			escort_command_3ds(cmd);
		return 0;
	}
	if (row < BTN_ROW || row >= BTN_ROW + BTN_ROWS)
		return 0;

	switch (button_at(col))
	{
		case BTN_MAP:
			Controls.automap_count++;
			break;
		case BTN_REAR:
			Controls.rear_view_count++;
			break;
		case BTN_LIGHT:
			Controls.headlight_count++;
			break;
		case BTN_CONVERT:
			break;	// held: see panel3ds_frame()
		case BTN_MENU:
			drawn = 0;
			return game_menu_3ds();
	}
	return 0;
}

int panel3ds_frame(void)
{
	panel_state s;
	int held, closed = 0;
	touchPosition t;

	if (window_get_front() != Game_wind || Newdemo_state == ND_STATE_PLAYBACK)
		return 0;
	if (!setup_consoles())
		return 0;

	read_state(&s);

	// Touch: react on touch-down. SDL scans the HID several times a frame, so
	// hidKeysDown() can miss it; track the held state instead.
	held = (hidKeysHeld() & KEY_TOUCH) != 0;
	if (held)
	{
		int on_converter;

		hidTouchRead(&t);
		on_converter = t.py / 8 >= BTN_ROW && t.py / 8 < BTN_ROW + BTN_ROWS && button_at(t.px / 8) == BTN_CONVERT;
		if (on_converter != converter_held)
		{
			converter_held = on_converter;
			Controls.energy_to_shield_state = on_converter;
		}
		if (!touch_held)
			closed = tap(t.px, t.py);
	}
	else if (converter_held)
	{
		converter_held = 0;
		Controls.energy_to_shield_state = 0;
	}
	touch_held = held;
	if (closed)
		return 1;

	if (!drawn || memcmp(&s, &last, sizeof(s)))
	{
		if (!setup_consoles())
			return 0;
		consoleSelect(&panel_con);
		draw(&s);
		consoleSelect(log_con);
		last = s;
		drawn = 1;
	}
	return 0;
}

// Leaving the game: give the whole screen back to the console.
void panel3ds_close(void)
{
	PrintConsole *cur = consoleSelect(NULL);

	consoleSelect(cur);
	if (cur && cur == log_con && cur->frameBuffer == log_fb)
	{
		consoleSetWindow(cur, 0, 0, COLS, 30);
		printf("\x1b[2J");
	}
	log_con = NULL;
	log_fb = NULL;
	drawn = 0;
	touch_held = 0;
	memset(icon_ready, 0, sizeof(icon_ready));	// the next level may have another palette
	if (converter_held)
		Controls.energy_to_shield_state = 0;
	converter_held = 0;
}

#endif
