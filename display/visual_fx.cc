/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include "visual_fx.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <unordered_map>
#include <vector>

#include "viewport.h"
#include "../simconst.h"
#include "../simdebug.h"
#include "../simplan.h"
#include "../simworld.h"
#include "../boden/grund.h"
#include "../dataobj/environment.h"
#include "../dataobj/tabfile.h"
#include "../obj/simobj.h"
#include "../obj/zeiger.h"
#include "../sys/simsys.h"
#ifdef MULTI_THREAD
#include "../utils/simthread.h"
#endif


bool visual_fx_t::time_tint = false;
bool visual_fx_t::shadows = false;
bool visual_fx_t::water_sparkle = false;
sint32 visual_fx_t::shadow_strength = 40;
sint32 visual_fx_t::fixed_hour = -1;
bool visual_fx_t::shadows_on = false;
bool visual_fx_t::water_on = false;


static std::string get_settings_path()
{
	return std::string(env_t::user_dir) + "visual_effects.tab";
}


void visual_fx_t::load_settings()
{
	tabfile_t file;
	if(  !file.open(get_settings_path().c_str())  ) {
		return;
	}
	tabfileobj_t contents;
	file.read(contents);
	time_tint       = contents.get_int("time_of_day_colors", time_tint) != 0;
	shadows         = contents.get_int("drop_shadows", shadows) != 0;
	water_sparkle   = contents.get_int("sparkling_water", water_sparkle) != 0;
	shadow_strength = contents.get_int_clamped("shadow_strength", shadow_strength, MIN_SHADOW_STRENGTH, MAX_SHADOW_STRENGTH);
	fixed_hour      = contents.get_int_clamped("light_hour", fixed_hour, -1, 23);
	file.close();
}


void visual_fx_t::save_settings()
{
	const std::string path = get_settings_path();
	FILE *file = dr_fopen(path.c_str(), "wb");
	if(  file == NULL  ) {
		dbg->warning("visual_fx_t::save_settings()", "Cannot write %s", path.c_str());
		return;
	}
	fprintf(file, "# Visual effects, see the display settings in the game\n");
	fprintf(file, "time_of_day_colors=%d\n", time_tint);
	fprintf(file, "drop_shadows=%d\n", shadows);
	fprintf(file, "sparkling_water=%d\n", water_sparkle);
	fprintf(file, "shadow_strength=%d\n", (int)shadow_strength);
	fprintf(file, "light_hour=%d\n", (int)fixed_hour);
	fclose(file);
}


#if COLOUR_DEPTH == 0

bool visual_fx_t::begin_frame(karte_t *) { return false; }
void visual_fx_t::end_frame() {}
void visual_fx_t::display_water(scr_coord_val, scr_coord_val, koord, bool  CLIP_NUM_DEF_NOUSE) {}
void visual_fx_t::display_shadows(karte_t *, scr_coord_val, scr_coord_val, sint16, sint16  CLIP_NUM_DEF_NOUSE) {}
void visual_fx_t::shade_pixels(PIXVAL *, size_t, int) {}

#else

#ifdef MULTI_THREAD
#define FX_THREAD (clip_num)
#else
#define FX_THREAD (0)
#endif

// ---------------------------------------------------------------- light

// the day is divided in this many steps, for each of them the light is constant
static const int STEPS_PER_DAY = 96;

struct light_key_t {
	float hour;
	float r, g, b; // light colour
	float lamps;   // 0: windows and street lamps are off, 1: fully lit
};

// Dark and bright hours match hours2night in simview.cc
static const light_key_t light_keys[] =
{
	{  0.0f, 0.30f, 0.34f, 0.55f, 1.00f },
	{  5.0f, 0.31f, 0.35f, 0.56f, 1.00f },
	{  6.0f, 0.50f, 0.46f, 0.64f, 0.75f },
	{  6.5f, 0.76f, 0.60f, 0.62f, 0.50f },
	{  7.0f, 0.97f, 0.78f, 0.66f, 0.25f },
	{  7.75f,1.04f, 0.94f, 0.82f, 0.00f },
	{  9.5f, 1.00f, 1.00f, 1.00f, 0.00f },
	{ 16.0f, 1.00f, 1.00f, 1.00f, 0.00f },
	{ 17.5f, 1.05f, 0.96f, 0.88f, 0.00f },
	{ 18.5f, 1.08f, 0.86f, 0.75f, 0.00f },
	{ 19.25f,1.02f, 0.72f, 0.62f, 0.10f },
	{ 19.75f,0.86f, 0.59f, 0.53f, 0.35f },
	{ 20.25f,0.60f, 0.47f, 0.58f, 0.65f },
	{ 21.0f, 0.39f, 0.39f, 0.60f, 1.00f },
	{ 22.0f, 0.30f, 0.34f, 0.55f, 1.00f },
	{ 24.0f, 0.30f, 0.34f, 0.55f, 1.00f }
};

static light_key_t get_light(float hour)
{
	uint i = 1;
	while(  i < lengthof(light_keys)-1  &&  light_keys[i].hour <= hour  ) {
		i++;
	}
	const light_key_t &a = light_keys[i-1];
	const light_key_t &b = light_keys[i];
	const float t = (hour - a.hour) / (b.hour - a.hour);
	light_key_t l;
	l.hour  = hour;
	l.r     = a.r + (b.r - a.r) * t;
	l.g     = a.g + (b.g - a.g) * t;
	l.b     = a.b + (b.b - a.b) * t;
	l.lamps = a.lamps + (b.lamps - a.lamps) * t;
	return l;
}


static float ramp(float x, float zero, float one)
{
	const float t = (x - zero) / (one - zero);
	return t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
}


// Same clock as main_view_t::display()
static int get_day_step(karte_t *welt)
{
	if(  visual_fx_t::fixed_hour >= 0  ) {
		return visual_fx_t::fixed_hour * STEPS_PER_DAY / 24;
	}
	if(  !env_t::night_shift  ) {
		// eternal early afternoon
		return 14 * STEPS_PER_DAY / 24;
	}
	const uint64 ticks = welt->get_ticks() % welt->ticks_per_world_month;
	uint64 days = 1;
	if(  env_t::show_month > env_t::DATE_FMT_MONTH  ) {
		static const uint8 days_per_month[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
		days = days_per_month[welt->get_last_month() % 12];
	}
	return (int)( ((ticks * days * STEPS_PER_DAY) >> welt->ticks_per_world_month_shift) % STEPS_PER_DAY );
}


// ---------------------------------------------------------------- state of the current frame

static PIXVAL *canvas = NULL;
static scr_coord_val canvas_w = 0;
static scr_coord_val canvas_h = 0;
static sint16 raster = 0;

// displacement of the shadow on the screen per pixel height of the object
static float sun_kx = 0.0f;
static float sun_ky = 0.0f;
static int sun_step = -1;
static int sun_opacity = 0; // of 32

// colour depth dependent masks to handle all three channels at once
static uint32 spread_mask = 0x07E0F81F;

static inline uint32 spread(PIXVAL c)
{
	return (c | ((uint32)c << 16)) & spread_mask;
}

static inline PIXVAL unspread(uint32 c)
{
	c &= spread_mask;
	return (PIXVAL)(c | (c >> 16));
}


// ---------------------------------------------------------------- water

static const int WATER_FRAMES = 32;   // length of the animation loop
static const int WATER_PERIOD = 4;    // the pattern repeats every so many tiles
static const uint32 WATER_FRAME_MS = 110;

struct glint_t {
	sint16 x, y;
	uint8 alpha; // of 32
};

struct water_frame_t {
	sint16 raster;
	std::vector<glint_t> tiles[WATER_PERIOD * WATER_PERIOD];
	water_frame_t() : raster(0) {}
};

static water_frame_t water_frames[WATER_FRAMES];
static int water_frame = 0;
static bool water_frame_changed = false;
static uint32 glint_color = 0; // spread
static int glint_brightness = 0; // of 32


/**
 * The surface is a sum of a few waves, only the very crests reflect the light. All
 * wave numbers are integers: so the pattern has no seams between tiles nor frames.
 */
static void build_water_frame(int frame)
{
	struct wave_t { sint8 u, v, speed; float height; };
	static const wave_t waves[] = {
		// similar u and v: long crests, which are horizontal on the screen
		{  25,  19, 2, 1.0f }, {  17,  24, -3, 1.0f }, { 30,  33, 1, 0.8f },
		{   9,  -5, 1, 0.8f }, {   2,   1, 1, 0.9f }, { -1,   2, -1, 0.6f }
	};
	static const float threshold = 3.0f;

	static float sine[1024];
	static bool sine_ready = false;
	if(  !sine_ready  ) {
		for(  int i = 0;  i < 1024;  i++  ) {
			sine[i] = sinf( i * (float)(2.0 * M_PI / 1024.0) );
		}
		sine_ready = true;
	}

	water_frame_t &wf = water_frames[frame];
	wf.raster = raster;
	const int half = raster / 2;
	const int quarter = raster / 4;
	// small waves would only be noise when zoomed out
	const int divisor = raster < 48 ? 2 : 1;

	for(  int tile = 0;  tile < WATER_PERIOD * WATER_PERIOD;  tile++  ) {
		std::vector<glint_t> &out = wf.tiles[tile];
		out.clear();
		const int tu = tile % WATER_PERIOD;
		const int tv = tile / WATER_PERIOD;
		for(  int y = 0;  y < half;  y++  ) {
			const int dist = y < quarter ? y : half - 1 - y;
			for(  int x = half - 2 * dist - 2;  x < half + 2 * dist + 2;  x++  ) {
				// position on the map, in 1/1024 of the period
				const float sx = (x + 0.5f - half) / half;
				const float sy = (y + 0.5f) / quarter;
				const int u = (int)( (tu + (sy + sx) * 0.5f) * (1024 / WATER_PERIOD) * 16.0f );
				const int v = (int)( (tv + (sy - sx) * 0.5f) * (1024 / WATER_PERIOD) * 16.0f );
				float sum = 0.0f;
				for(  uint i = 0;  i < lengthof(waves);  i++  ) {
					const wave_t &w = waves[i];
					const int div = i < 3 ? divisor : 1;
					sum += w.height * sine[ (((u * (w.u / div) + v * (w.v / div)) >> 4) + w.speed * frame * (1024 / WATER_FRAMES)) & 1023 ];
				}
				if(  sum > threshold  ) {
					glint_t g;
					g.x = x;
					g.y = half + y;
					g.alpha = (uint8)min( 32, 6 + (int)((sum - threshold) * 24.0f) );
					out.push_back( g );
				}
			}
		}
	}
}


void visual_fx_t::display_water(scr_coord_val xpos, scr_coord_val ypos, koord k, bool dirty  CLIP_NUM_DEF)
{
	const clip_dimension clip = display_get_clip_wh( CLIP_NUM_VAR );
	if(  xpos >= clip.xx  ||  xpos + raster <= clip.x  ||  ypos + raster / 2 >= clip.yy  ||  ypos + raster <= clip.y  ) {
		return;
	}
	const std::vector<glint_t> &glints = water_frames[water_frame].tiles[ (k.x & (WATER_PERIOD-1)) + (k.y & (WATER_PERIOD-1)) * WATER_PERIOD ];
	for(  size_t i = 0;  i < glints.size();  i++  ) {
		const glint_t &g = glints[i];
		const scr_coord_val x = xpos + g.x;
		const scr_coord_val y = ypos + g.y;
		if(  x >= clip.x  &&  x < clip.xx  &&  y >= clip.y  &&  y < clip.yy  ) {
			const uint32 a = (g.alpha * glint_brightness) >> 5;
			PIXVAL &p = canvas[y * canvas_w + x];
			p = unspread( (spread(p) * (32 - a) + glint_color * a) >> 5 );
		}
	}
	if(  dirty  ||  water_frame_changed  ) {
		mark_rect_dirty_clip( xpos, ypos + raster / 2, xpos + raster - 1, ypos + raster - 1  CLIP_NUM_PAR );
	}
}


// ---------------------------------------------------------------- shapes of shadows

/// How to guess the volume of an object from its image
enum shape_type_t {
	SHAPE_BUILDING, ///< fills its tile, the image usually includes the ground
	SHAPE_VEHICLE,  ///< box, the image shows just the object
	SHAPE_UPRIGHT,  ///< trees and poles: stands on the lowest pixel, as deep as wide
	SHAPE_FLAT      ///< bridge decks: the outline itself
};

struct shadow_run_t {
	sint16 y, x0, x1;
};

struct shadow_shape_t {
	int sun;
	std::vector<shadow_run_t> runs;
	shadow_shape_t() : sun(-1) {}
};

// The cache is split, so that drawing threads rarely wait for each other
static const uint CACHE_PARTS = 64;
typedef std::unordered_map<uint64, shadow_shape_t> shape_cache_t;
static shape_cache_t shape_cache[CACHE_PARTS];
static sint16 shape_cache_raster = 0;
static image_id shape_cache_images = 0;
#ifdef MULTI_THREAD
static pthread_mutex_t shape_cache_mutex[CACHE_PARTS];
static bool shape_cache_mutex_ready = false;
#endif

// When the sun moves, only this many shapes per thread and frame are updated to avoid stuttering
static const int MAX_UPDATES_PER_FRAME = 60;
static int updates_left[MAX_THREADS];

// The longest shadow, in tiles (i.e. raster widths) on the screen
#define MAX_SHADOW_X (2.2f)
#define MAX_SHADOW_Y (1.2f)
static const int MARGIN_TILES = 3;

static const int MAX_LAYERS = 8; // images on top of each other


/// Shadow under construction: one interval [top,bottom) for each column
class shape_builder_t
{
	int x_off;
	std::vector<sint16> top, bottom;

public:
	shape_builder_t(int x_min, int x_max) : x_off(-x_min), top(x_max - x_min, 32767), bottom(x_max - x_min, -32768) {}

	void add(int x, float y0, float y1)
	{
		x += x_off;
		if(  x >= 0  &&  x < (int)top.size()  ) {
			top[x]    = min( (int)top[x], (int)floorf(y0) );
			bottom[x] = max( (int)bottom[x], (int)ceilf(y1) );
		}
	}

	/// a vertical line on the ground, extruded to the given height
	void sweep(int x, float y0, float y1, float height)
	{
		const float dx = sun_kx * height;
		const float dy = sun_ky * height;
		if(  fabsf(dx) < 1.0f  ) {
			add( x, y0 + fminf(dy, 0.0f), y1 + fmaxf(dy, 0.0f) );
			return;
		}
		const int steps = (int)ceilf( fabsf(dx) );
		const int dir = dx > 0.0f ? 1 : -1;
		float last = 0.0f;
		for(  int i = 0;  i <= steps;  i++  ) {
			const float now = dy * min( i + 1, steps ) / steps;
			add( x + i * dir, y0 + fminf(last, now), y1 + fmaxf(last, now) );
			last = now;
		}
	}

	void finish(std::vector<shadow_run_t> &runs) const
	{
		int y_min = 32767, y_max = -32768;
		for(  size_t i = 0;  i < top.size();  i++  ) {
			if(  top[i] < bottom[i]  ) {
				y_min = min( y_min, (int)top[i] );
				y_max = max( y_max, (int)bottom[i] );
			}
		}
		runs.clear();
		if(  y_min >= y_max  ) {
			return;
		}
		std::vector<sint16> start( y_max - y_min, 0 );
		int old_top = y_min, old_bottom = y_min;
		for(  size_t i = 0;  i <= top.size();  i++  ) {
			int new_top = y_min, new_bottom = y_min;
			if(  i < top.size()  &&  top[i] < bottom[i]  ) {
				new_top = top[i];
				new_bottom = bottom[i];
			}
			const sint16 x = (sint16)((int)i - x_off);
			// rows, which end here
			for(  int y = old_top;  y < old_bottom;  y++  ) {
				if(  y < new_top  ||  y >= new_bottom  ) {
					shadow_run_t r;
					r.y = y;
					r.x0 = start[y - y_min];
					r.x1 = x;
					runs.push_back( r );
				}
			}
			// rows, which start here
			for(  int y = new_top;  y < new_bottom;  y++  ) {
				if(  y < old_top  ||  y >= old_bottom  ) {
					start[y - y_min] = x;
				}
			}
			old_top = new_top;
			old_bottom = new_bottom;
		}
	}
};


/// opaque outline of (stacked) images in unzoomed coordinates
struct outline_t {
	std::vector<sint16> col_top, col_bottom; // for each column, starting with column x_min
	std::vector<sint16> row_left, row_right; // for each row, starting with row y_min
	bool has_painted_shadow;
	int x_min, y_min;
};


static bool is_nearly_black(PIXVAL c)
{
	// image data is always RGB555, everything above are special colors
	return c < 0x8000  &&  (c >> 10) < 5  &&  ((c >> 5) & 0x1F) < 5  &&  (c & 0x1F) < 5;
}


static bool get_outline(const image_id *img, int layers, outline_t &o)
{
	const int base = get_base_tile_raster_width();
	int x0 = 32767, y0 = 32767, x1 = -32768, y1 = -32768;
	for(  int j = 0;  j < layers;  j++  ) {
		scr_coord_val x, y, w = 0, h = 0;
		display_get_base_image_offset( img[j], &x, &y, &w, &h );
		if(  w > 0  &&  h > 0  ) {
			x0 = min( x0, (int)x );
			x1 = max( x1, (int)(x + w) );
			y0 = min( y0, (int)y - j * base );
			y1 = max( y1, (int)(y + h) - j * base );
		}
	}
	if(  x0 >= x1  ) {
		return false;
	}
	o.x_min = x0;
	o.y_min = y0;
	o.col_top.assign( x1 - x0, 32767 );
	o.col_bottom.assign( x1 - x0, -32768 );
	o.row_left.assign( y1 - y0, 32767 );
	o.row_right.assign( y1 - y0, -32768 );

	// Some paksets paint shadows as a pattern of single black pixels.
	int pattern_pixels = 0;

	for(  int j = 0;  j < layers;  j++  ) {
		const PIXVAL *sp = display_get_base_image_data( img[j] );
		scr_coord_val ix, iy, iw = 0, ih = 0;
		display_get_base_image_offset( img[j], &ix, &iy, &iw, &ih );
		if(  sp == NULL  ||  iw <= 0  ) {
			continue;
		}
		for(  int row = 0;  row < ih;  row++  ) {
			const int y = iy + row - j * base;
			int x = ix;
			uint16 run = *sp++;
			do {
				x += run & 0x7FFF;
				run = *sp++;
				const int len = run & 0x7FFF;
				if(  len == 1  &&  is_nearly_black( *sp )  ) {
					pattern_pixels++;
				}
				// semi-transparent parts are often shadows or glass
				if(  len > 0  &&  !(run & 0x8000)  ) {
					const int from = max( x, x0 );
					const int to = min( x + len, x1 );
					if(  from < to  ) {
						for(  int i = from - x0;  i < to - x0;  i++  ) {
							o.col_top[i] = min( (int)o.col_top[i], y );
							o.col_bottom[i] = max( (int)o.col_bottom[i], y + 1 );
						}
						o.row_left[y - y0] = min( (int)o.row_left[y - y0], from );
						o.row_right[y - y0] = max( (int)o.row_right[y - y0], to );
					}
				}
				sp += len;
				x += len;
			} while(  (run = *sp++) != 0  );
		}
	}
	o.has_painted_shadow = pattern_pixels > 2 * (x1 - x0);
	return true;
}


static void build_shape(shadow_shape_t &shape, shape_type_t type, const image_id *img, int layers)
{
	shape.sun = sun_step;
	shape.runs.clear();

	outline_t o;
	if(  !get_outline( img, layers, o )  ) {
		return;
	}
	if(  type == SHAPE_UPRIGHT  &&  o.has_painted_shadow  ) {
		// do not cast two shadows
		return;
	}
	const float scale = (float)raster / get_base_tile_raster_width();
	const float max_height = fminf( MAX_SHADOW_X * raster / fmaxf( fabsf(sun_kx), 0.01f ), MAX_SHADOW_Y * raster / fmaxf( fabsf(sun_ky), 0.01f ) );
	shape_builder_t builder( -(int)(MAX_SHADOW_X * raster) - raster, (int)(MAX_SHADOW_X * raster) + 2 * raster );

	if(  type == SHAPE_UPRIGHT  ) {
		int base_row = (int)o.row_left.size() - 1;
		while(  base_row >= 0  &&  o.row_left[base_row] >= o.row_right[base_row]  ) {
			base_row--;
		}
		// every row is a disk, which is seen as an ellipse
		for(  int row = 0;  row <= base_row;  row++  ) {
			if(  o.row_left[row] >= o.row_right[row]  ) {
				continue;
			}
			const float height = fminf( (base_row - row) * scale, max_height );
			const float cx = (o.row_left[row] + o.row_right[row]) * 0.5f * scale + sun_kx * height;
			const float cy = (o.y_min + base_row + 1) * scale + sun_ky * height;
			const float rx = fmaxf( 0.5f, (o.row_right[row] - o.row_left[row]) * 0.5f * scale );
			for(  int x = (int)floorf(cx - rx);  x < cx + rx;  x++  ) {
				const float d = (x + 0.5f - cx) / rx;
				if(  d > -1.0f  &&  d < 1.0f  ) {
					const float ry = fmaxf( 0.5f, 0.45f * rx * sqrtf( 1.0f - d * d ) );
					builder.add( x, cy - ry, cy + ry );
				}
			}
		}
	}
	else {
		// Many buildings are smaller than their tile, i.e. surrounded by a yard or a pavement. Thus estimate the
		// ground area covered by the high part from the corners of its roof, assuming that it is centered on the tile.
		// Otherwise its shadow would be cut off vertically.
		float left_x = 0.0f, right_x = 0.0f, left_y = 0.0f, right_y = 0.0f, high = 0.0f;
		if(  type == SHAPE_BUILDING  ) {
			for(  int step = 0;  step < 2;  step++  ) {
				for(  size_t col = 0;  col < o.col_top.size();  col++  ) {
					const float x = (o.x_min + (int)col + 0.5f) * scale;
					if(  x < 0.0f  ||  x >= raster  ||  o.col_top[col] >= o.col_bottom[col]  ) {
						continue;
					}
					const float height = raster * 0.75f - (raster / 2 - fabsf( x - raster / 2 )) * 0.5f - o.col_top[col] * scale;
					if(  step == 0  ) {
						high = fmaxf( high, height * 0.5f );
					}
					else if(  height >= high  ) {
						if(  right_x == 0.0f  ) {
							left_x = x - 0.5f * scale;
							left_y = o.col_top[col] * scale;
						}
						right_x = x + 0.5f * scale;
						right_y = o.col_top[col] * scale;
					}
				}
			}
			// more is not possible for a rectangle; probably there is something on the roof
			if(  fabsf( left_y - right_y ) > (right_x - left_x) * 0.5f  ) {
				left_y = right_y = (left_y + right_y) * 0.5f;
			}
			// move from the roof to the ground
			const float roof_height = raster * 0.75f - (left_y + right_y) * 0.5f;
			left_y += roof_height;
			right_y += roof_height;
		}

		const int x_from = (int)floorf( o.x_min * scale );
		const int x_to = (int)ceilf( (o.x_min + (int)o.col_top.size()) * scale );
		for(  int x = x_from;  x < x_to;  x++  ) {
			const int col = (int)((x + 0.5f) / scale) - o.x_min;
			if(  col < 0  ||  col >= (int)o.col_top.size()  ||  o.col_top[col] >= o.col_bottom[col]  ) {
				continue;
			}
			const float y0 = o.col_top[col] * scale;
			const float y1 = o.col_bottom[col] * scale;

			if(  type == SHAPE_FLAT  ) {
				builder.add( x, y0, y1 );
			}
			else if(  type == SHAPE_VEHICLE  ) {
				const float height = (y1 - y0) * 0.6f;
				builder.sweep( x, y1 - (y1 - y0) * 0.4f, y1, fminf( height, max_height ) );
			}
			else if(  x >= 0  &&  x < raster  ) {
				// Whatever is above the far edge of the tile must be higher than the ground
				const float half_depth = (raster / 2 - fabsf( x + 0.5f - raster / 2 )) * 0.5f;
				float back = raster * 0.75f - half_depth;
				float front = fminf( raster * 0.75f + half_depth, fmaxf( y1, back + 1.0f ) );
				if(  back - y0 >= high  &&  x >= left_x  &&  x < right_x  ) {
					const float from_left = (x + 0.5f - left_x) * 0.5f;
					const float from_right = (right_x - x - 0.5f) * 0.5f;
					back = fmaxf( back, fmaxf( left_y - from_left, right_y - from_right ) );
					front = fmaxf( back + 1.0f, fminf( front, fminf( left_y + from_left, right_y + from_right ) ) );
				}
				const float height = back - y0;
				if(  height > raster * 0.05f  ) {
					builder.sweep( x, back, front, fminf( height, max_height ) );
				}
			}
		}
	}
	builder.finish( shape.runs );
}


// ---------------------------------------------------------------- casting shadows

// Pixels hit by a shadow, their final opacity and that of the last frame
static std::vector<uint8> raw_mask;
static std::vector<uint8> opacity_mask[2];
static int current_mask = 0;


static void cast_shadow(shape_type_t type, const image_id *img, int layers, scr_coord_val x, scr_coord_val y, const clip_dimension &clip, int thread)
{
	// must be unique for each stack of images
	uint64 key = type;
	for(  int j = 0;  j < layers;  j++  ) {
		key = (key ^ (key >> 29)) * 0x9E3779B97F4A7C15ull + img[j] + 1;
	}
	const uint part = (uint)((key ^ (key >> 32)) % CACHE_PARTS);
#ifdef MULTI_THREAD
	pthread_mutex_lock( &shape_cache_mutex[part] );
#endif
	shadow_shape_t &shape = shape_cache[part][key];
	if(  shape.sun == -1  ||  (shape.sun != sun_step  &&  updates_left[thread] > 0)  ) {
		updates_left[thread]--;
		build_shape( shape, type, img, layers );
	}
	for(  size_t i = 0;  i < shape.runs.size();  i++  ) {
		const shadow_run_t &r = shape.runs[i];
		const int py = y + r.y;
		const int x0 = max( x + r.x0, clip.x );
		const int x1 = min( x + r.x1, clip.xx );
		if(  py >= clip.y  &&  py < clip.yy  &&  x0 < x1  ) {
			memset( &raw_mask[(size_t)py * canvas_w + x0], 1, x1 - x0 );
		}
	}
#ifdef MULTI_THREAD
	pthread_mutex_unlock( &shape_cache_mutex[part] );
#endif
}


static void cast_object(const obj_t *obj, scr_coord_val x, scr_coord_val y, const clip_dimension &clip, int thread)
{
	image_id img[MAX_LAYERS];
	int layers = 0;
	shape_type_t type;

	switch(  obj->get_typ()  ) {
		case obj_t::gebaeude:
		case obj_t::bahndepot:
		case obj_t::strassendepot:
		case obj_t::schiffdepot:
		case obj_t::airdepot:
		case obj_t::monoraildepot:
		case obj_t::tramdepot:
		case obj_t::maglevdepot:
		case obj_t::narrowgaugedepot:
			type = SHAPE_BUILDING;
			break;

		case obj_t::baum:
		case obj_t::signal:
		case obj_t::roadsign:
			type = SHAPE_UPRIGHT;
			break;

		case obj_t::pedestrian:
		case obj_t::road_user:
		case obj_t::road_vehicle:
		case obj_t::rail_vehicle:
		case obj_t::monorail_vehicle:
		case obj_t::maglev_vehicle:
		case obj_t::narrowgauge_vehicle:
		case obj_t::water_vehicle:
			type = SHAPE_VEHICLE;
			break;

		default:
			// aircrafts have their own shadow; everything else is flat or tiny
			return;
	}

	image_id image = obj->get_image();
	while(  image != IMG_EMPTY  &&  layers < MAX_LAYERS  ) {
		img[layers++] = image;
		if(  type != SHAPE_BUILDING  ) {
			break;
		}
		image = obj->get_image( layers );
	}

	obj->add_display_offset( x, y, raster );
	if(  layers > 0  ) {
		cast_shadow( type, img, layers, x, y, clip, thread );
	}
	if(  type == SHAPE_BUILDING  ) {
		// roofs of stations and the like
		image = obj->get_front_image();
		if(  image != IMG_EMPTY  ) {
			cast_shadow( type, &image, 1, x, y, clip, thread );
		}
	}
}


// The background outside of the map is not redrawn each frame. Hence not even the soft border of a shadow
// may touch it, or it would become darker with each frame.
#define NO_SHADOW (0x80)

/// Removes the shadows from a tile at this position; includes everything up to @p up pixels above of it.
/// The area is enlarged by @p border pixels and set to @p value.
static void clear_tile(scr_coord_val xpos, scr_coord_val ypos, int up, int border, uint8 value, const clip_dimension &clip)
{
	const int center = ypos + (raster * 3) / 4;
	for(  int y = max( center - raster / 4 - up, clip.y );  y < min( center + raster / 4, clip.yy );  y++  ) {
		const int dy = y >= center ? y - center : max( 0, center - up - y );
		const int half_width = raster / 2 - 2 * dy + border;
		const int x0 = max( xpos + raster / 2 - half_width, clip.x );
		const int x1 = min( xpos + raster / 2 + half_width, clip.xx );
		if(  x0 < x1  ) {
			memset( &raw_mask[(size_t)y * canvas_w + x0], value, x1 - x0 );
		}
	}
}


static void apply_shadows(const clip_dimension &clip  CLIP_NUM_DEF)
{
	std::vector<uint8> &opacity = opacity_mask[current_mask];
	const std::vector<uint8> &last = opacity_mask[current_mask ^ 1];
	const int width = clip.xx - clip.x;

	// soften the border; clamped to our part, since other threads may not be ready
	uint8 lookup[9];
	for(  int i = 0;  i < 9;  i++  ) {
		lookup[i] = (sun_opacity * i + 4) / 8;
	}
	static const uint8 zeros[64] = { 0 };

	for(  int y = clip.y;  y < clip.yy;  y++  ) {
		const size_t line = (size_t)y * canvas_w + clip.x;
		const uint8 *m = &raw_mask[line];
		const uint8 *up = y > clip.y ? m - canvas_w : m;
		const uint8 *down = y < clip.yy - 1 ? m + canvas_w : m;
		uint8 *o = &opacity[line];
		for(  int x = 0;  x < width;  x += 64  ) {
			const int end = min( x + 64, width );
			const int len = end - x;
			if(  memcmp( m + x, zeros, len ) == 0  &&  memcmp( up + x, zeros, len ) == 0  &&  memcmp( down + x, zeros, len ) == 0
				&&  (x == 0  ||  m[x-1] == 0)  &&  (end == width  ||  m[end] == 0)  ) {
				memset( o + x, 0, len );
				continue;
			}
			for(  int i = x;  i < end;  i++  ) {
				const uint8 left = m[ i > 0 ? i - 1 : i ];
				const uint8 right = m[ i < width - 1 ? i + 1 : i ];
				o[i] = m[i] & NO_SHADOW ? 0 : lookup[ m[i] * 4 + (left & 1) + (right & 1) + (up[i] & 1) + (down[i] & 1) ];
			}
			visual_fx_t::shade_pixels( canvas + line + x, line + x, len );
		}
	}

	// Only what differs from the last frame needs to be copied to the screen.
	const int cell = 16;
	for(  int y = clip.y;  y < clip.yy;  y = (y / cell + 1) * cell  ) {
		const int y_end = min( (y / cell + 1) * cell, clip.yy );
		for(  int x = clip.x;  x < clip.xx;  x = (x / cell + 1) * cell  ) {
			const int x_end = min( (x / cell + 1) * cell, clip.xx );
			for(  int row = y;  row < y_end;  row++  ) {
				const size_t pos = (size_t)row * canvas_w + x;
				if(  memcmp( &opacity[pos], &last[pos], x_end - x ) != 0  ) {
					mark_rect_dirty_clip( x, y, x_end - 1, y_end - 1  CLIP_NUM_PAR );
					break;
				}
			}
		}
	}
}


void visual_fx_t::shade_pixels(PIXVAL *dest, size_t offset, int count)
{
	const uint8 *o = &opacity_mask[current_mask][offset];
	for(  int i = 0;  i < count;  i++  ) {
		if(  o[i]  ) {
			dest[i] = unspread( (spread(dest[i]) * (32 - o[i])) >> 5 );
		}
	}
}


void visual_fx_t::display_shadows(karte_t *welt, scr_coord_val lt_x, scr_coord_val w, sint16 y_min, sint16 y_max  CLIP_NUM_DEF)
{
	clip_dimension clip = display_get_clip_wh( CLIP_NUM_VAR );
	clip.x  = max( clip.x, 0 );
	clip.y  = max( clip.y, 0 );
	clip.xx = min( clip.xx, canvas_w );
	clip.yy = min( clip.yy, canvas_h );
	if(  clip.x >= clip.xx  ||  clip.y >= clip.yy  ) {
		return;
	}
	for(  int y = clip.y;  y < clip.yy;  y++  ) {
		memset( &raw_mask[(size_t)y * canvas_w + clip.x], 0, clip.xx - clip.x );
	}

	// same loop as in main_view_t::display_region(), but with a margin for shadows of objects outside of the view
	const viewport_t *viewport = welt->get_viewport();
	const int i_off = viewport->get_world_position().x + viewport->get_viewport_ij_offset().x;
	const int j_off = viewport->get_world_position().y + viewport->get_viewport_ij_offset().y;
	const int const_x_off = viewport->get_x_off();
	const int const_y_off = viewport->get_y_off();
	const int dpy_width = display_get_width() / raster + 2;
	const int margin = MARGIN_TILES * raster;
	const koord cursor_pos = welt->get_zeiger() ? welt->get_zeiger()->get_pos().get_2d() : koord(-1000, -1000);

	// First bridges and elevated ways, which do not cast shadows on their own ramps, then everything else.
	std::vector<scr_coord> ramps, outside;
	std::vector<int> outside_up;
	for(  int pass = 0;  pass < 2;  pass++  ) {
		const bool decks = pass == 0;

		for(  int y = y_min - 8;  y < y_max + 8;  y++  ) {
			const int ypos = y * (raster / 4) + const_y_off;

			for(  int x = -2 - 2 * MARGIN_TILES - ((y + dpy_width) & 1);  x * (raster / 2) + const_x_off < lt_x + w + margin;  x += 2  ) {
				const int xpos = x * (raster / 2) + const_x_off;
				if(  xpos + raster <= lt_x - margin  ) {
					continue;
				}
				const koord k( ((y + x) >> 1) + i_off, ((y - x) >> 1) + j_off );
				const planquadrat_t *plan = welt->access( k );
				const grund_t *kb = plan ? plan->get_kartenboden() : NULL;
				if(  kb == NULL  ) {
					if(  decks  ) {
						// there is no ground outside of the map; assume it on the level of the border
						const koord border( max( 0, min( k.x, welt->get_size().x - 1 ) ), max( 0, min( k.y, welt->get_size().y - 1 ) ) );
						const grund_t *gr = welt->lookup_kartenboden( border );
						if(  gr  ) {
							outside.push_back( scr_coord( xpos, ypos - tile_raster_scale_y( gr->get_hoehe() * TILE_HEIGHT_STEP, raster ) ) );
							// behind the map is nothing else above
							outside_up.push_back( k.x < 0  ||  k.y < 0 ? raster : 0 );
						}
					}
					continue;
				}
				const int yypos = ypos - tile_raster_scale_y( kb->get_hoehe() * TILE_HEIGHT_STEP, raster );
				if(  yypos - 2 * raster >= clip.yy  ||  yypos + 3 * raster <= clip.y  ) {
					continue;
				}
				if(  env_t::hide_under_cursor  &&  shortest_distance( k, cursor_pos ) <= env_t::cursor_hide_range  ) {
					continue;
				}

				if(  !decks  ) {
					for(  uint8 i = 0;  i < kb->get_top();  i++  ) {
						cast_object( kb->obj_bei(i), xpos, yypos, clip, FX_THREAD );
					}
					continue;
				}

				if(  kb->ist_bruecke()  ) {
					ramps.push_back( scr_coord( xpos, yypos ) );
				}

				// bridges and elevated ways
				for(  uint b = 1;  b < plan->get_boden_count();  b++  ) {
					const grund_t *gr = plan->get_boden_bei( b );
					const int levels = gr->get_hoehe() - kb->get_hoehe();
					if(  levels <= 0  ||  gr->ist_tunnel()  ) {
						continue;
					}
					const int height = tile_raster_scale_y( levels * TILE_HEIGHT_STEP, raster );
					const float height_cap = fminf( (float)height, fminf( MAX_SHADOW_X * raster / fmaxf( fabsf(sun_kx), 0.01f ), MAX_SHADOW_Y * raster / fmaxf( fabsf(sun_ky), 0.01f ) ) );
					const int bx = xpos + (int)(sun_kx * height_cap);
					const int by = yypos + (int)(sun_ky * height_cap);
					for(  uint8 i = 0;  i < gr->get_top();  i++  ) {
						const obj_t *obj = gr->obj_bei( i );
						const image_id image = obj->get_image();
						if(  obj->get_typ() == obj_t::way  ||  obj->get_typ() == obj_t::bruecke  ) {
							if(  image != IMG_EMPTY  ) {
								cast_shadow( SHAPE_FLAT, &image, 1, bx, by, clip, FX_THREAD );
							}
						}
						else if(  obj->get_typ() == obj_t::gebaeude  ) {
							cast_object( obj, bx, by, clip, FX_THREAD );
						}
					}
				}
			}
		}

		if(  decks  ) {
			for(  size_t i = 0;  i < ramps.size();  i++  ) {
				clear_tile( ramps[i].x, ramps[i].y, tile_raster_scale_y( 2 * TILE_HEIGHT_STEP, raster ), 0, 0, clip );
			}
		}
	}
	for(  size_t i = 0;  i < outside.size();  i++  ) {
		clear_tile( outside[i].x, outside[i].y, outside_up[i], 2, NO_SHADOW, clip );
	}

	apply_shadows( clip  CLIP_NUM_PAR );
}


// ---------------------------------------------------------------- setup

bool visual_fx_t::begin_frame(karte_t *welt)
{
	shadows_on = false;
	water_on = false;
	if(  !(time_tint  ||  shadows  ||  water_sparkle)  ||  grund_t::underground_mode != grund_t::ugm_none  ) {
		return false;
	}

	// When days are very short, avoid recolouring all images too often
	static int day_step = -1;
	static uint32 last_change = 0;
	static sint32 last_fixed_hour = -1;
	const int new_step = get_day_step( welt );
	const uint32 now = dr_time();
	if(  new_step != day_step  &&  (day_step < 0  ||  now - last_change >= 250  ||  fixed_hour != last_fixed_hour)  ) {
		day_step = new_step;
		last_change = now;
		last_fixed_hour = fixed_hour;
	}
	const float hour = day_step * (24.0f / STEPS_PER_DAY);
	const light_key_t light = get_light( hour );

	if(  time_tint  ) {
		const float dim = powf( 0.75f, env_t::daynight_level );
		display_set_light( (int)(light.r * dim * 256.0f), (int)(light.g * dim * 256.0f), (int)(light.b * dim * 256.0f), (int)(fmaxf( light.lamps, env_t::daynight_level * 0.25f ) * 256.0f) );
	}

	canvas = display_get_framebuffer();
	canvas_w = display_get_width();
	canvas_h = display_get_height();
	raster = get_tile_raster_width();
	spread_mask = display_get_green_bits() == 6 ? 0x07E0F81F : 0x03E07C1F;

	// the sun shines from 6:00 to 20:00
	const float sun_progress = (hour - 6.0f) / 14.0f;
	const float daylight = fminf( ramp( hour, 6.5f, 8.0f ), 1.0f - ramp( hour, 18.75f, 19.75f ) );

	sun_opacity = (int)(shadow_strength * daylight * 0.32f + 0.5f);
	if(  shadows  &&  sun_opacity > 0  &&  raster >= 8  ) {
		const float elevation = 0.96f * sinf( sun_progress * (float)M_PI ); // 55 degrees at noon
		const float length = fminf( 2.4f, 1.0f / tanf( elevation ) );
		// Direction of the shadow on the map, 0 is east (lower right on the screen), 90 degrees is
		// north (upper right). All paksets paint the left walls bright and the right walls dark.
		// Hence the sun must stay on the left side: from up/right in the morning to right in the evening.
		const float azimuth = (115.0f - 100.0f * sun_progress) * (float)(M_PI / 180.0);
		const float wx = cosf( azimuth );
		const float wy = -sinf( azimuth );
		// 1.63: a cube of one tile length is drawn 0.61 raster widths high
		sun_kx = 1.63f * length * (wx - wy) * 0.5f;
		sun_ky = 1.63f * length * (wx + wy) * 0.25f;
		sun_step = day_step;

		const size_t pixels = (size_t)canvas_w * canvas_h;
		if(  raw_mask.size() != pixels  ) {
			raw_mask.assign( pixels, 0 );
			opacity_mask[0].assign( pixels, 0 );
			opacity_mask[1].assign( pixels, 0 );
		}
		current_mask ^= 1;

		// images may have changed after loading another pak or zooming
		if(  shape_cache_raster != raster  ||  shape_cache_images != get_image_count()  ) {
			for(  uint i = 0;  i < CACHE_PARTS;  i++  ) {
				shape_cache[i].clear();
			}
			shape_cache_raster = raster;
			shape_cache_images = get_image_count();
		}
		for(  int i = 0;  i < MAX_THREADS;  i++  ) {
			updates_left[i] = MAX_UPDATES_PER_FRAME;
		}
#ifdef MULTI_THREAD
		if(  !shape_cache_mutex_ready  ) {
			for(  uint i = 0;  i < CACHE_PARTS;  i++  ) {
				pthread_mutex_init( &shape_cache_mutex[i], NULL );
			}
			shape_cache_mutex_ready = true;
		}
#endif
		shadows_on = true;
	}

	if(  water_sparkle  &&  raster >= 16  ) {
		const int frame = welt->is_fast_forward() ? water_frame : (int)((welt->get_ticks() / WATER_FRAME_MS) % WATER_FRAMES);
		water_frame_changed = frame != water_frame;
		water_frame = frame;
		if(  water_frames[frame].raster != raster  ) {
			build_water_frame( frame );
		}
		// white at day, golden at sunrise and sunset, faint moonlight at night
		const float day = fminf( ramp( hour, 7.0f, 10.0f ), 1.0f - ramp( hour, 16.0f, 18.5f ) );
		const float night = 1.0f - fminf( ramp( hour, 5.5f, 6.75f ), 1.0f - ramp( hour, 19.5f, 20.75f ) );
		const float dusk = fmaxf( 0.0f, 1.0f - day - night );
		glint_color = spread( get_system_color(
			(uint)fminf( 255.0f, 255 * day + 255 * dusk + 150 * night ),
			(uint)fminf( 255.0f, 255 * day + 205 * dusk + 175 * night ),
			(uint)fminf( 255.0f, 250 * day + 130 * dusk + 235 * night ) ) );
		glint_brightness = (int)fminf( 32.0f, 22 * day + 32 * dusk + 13 * night );
		water_on = true;
	}
	return time_tint;
}


void visual_fx_t::end_frame()
{
	// other views, e.g. in windows, are drawn without effects
	shadows_on = false;
	water_on = false;
}

#endif
