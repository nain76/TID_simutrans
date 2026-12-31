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
#include "../obj/baum.h"
#include "../obj/simobj.h"
#include "../obj/zeiger.h"
#include "../simcity.h"
#include "../simplan.h"
#include "../vehicle/simvehicle.h"
#include "../boden/wege/weg.h"
#include "../sys/simsys.h"
#ifdef MULTI_THREAD
#include "../utils/simthread.h"
#endif


bool visual_fx_t::time_tint = false;
bool visual_fx_t::shadows = false;
bool visual_fx_t::water_sparkle = false;
bool visual_fx_t::night_glow = false;
bool visual_fx_t::cloud_shadows = false;
bool visual_fx_t::morning_mist = false;
bool visual_fx_t::particles = false;
bool visual_fx_t::reflections = false;
bool visual_fx_t::light_shafts = false;
bool visual_fx_t::lights = false;
sint32 visual_fx_t::fireworks = visual_fx_t::FIREWORKS_OFF;
sint32 visual_fx_t::rain = visual_fx_t::RAIN_OFF;
sint32 visual_fx_t::picture_style = visual_fx_t::STYLE_NONE;
sint32 visual_fx_t::shadow_strength = 40;
sint32 visual_fx_t::fixed_hour = -1;
bool visual_fx_t::shadows_on = false;
bool visual_fx_t::water_on = false;
bool visual_fx_t::overlay_on = false;
bool visual_fx_t::glow_on = false;
bool visual_fx_t::reflections_on = false;
bool visual_fx_t::style_on = false;
bool visual_fx_t::lights_on = false;
bool visual_fx_t::fireworks_on = false;
bool visual_fx_t::ui_hidden = false;
bool visual_fx_t::photo_requested = false;
uint32 visual_fx_t::settings_revision = 0;
float visual_fx_t::film_hour = -1.0f;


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
	night_glow      = contents.get_int("night_glow", night_glow) != 0;
	cloud_shadows   = contents.get_int("cloud_shadows", cloud_shadows) != 0;
	morning_mist    = contents.get_int("morning_mist", morning_mist) != 0;
	particles       = contents.get_int("seasonal_particles", particles) != 0;
	reflections     = contents.get_int("reflections", reflections) != 0;
	light_shafts    = contents.get_int("light_shafts", light_shafts) != 0;
	lights          = contents.get_int("lights", lights) != 0;
	fireworks       = contents.get_int_clamped("fireworks", fireworks, 0, MAX_FIREWORKS_MODES - 1);
	rain            = contents.get_int_clamped("rain", rain, 0, MAX_RAIN_MODES - 1);
	picture_style   = contents.get_int_clamped("picture_style", picture_style, 0, MAX_PICTURE_STYLES - 1);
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
	fprintf(file, "night_glow=%d\n", night_glow);
	fprintf(file, "cloud_shadows=%d\n", cloud_shadows);
	fprintf(file, "morning_mist=%d\n", morning_mist);
	fprintf(file, "seasonal_particles=%d\n", particles);
	fprintf(file, "reflections=%d\n", reflections);
	fprintf(file, "light_shafts=%d\n", light_shafts);
	fprintf(file, "lights=%d\n", lights);
	fprintf(file, "# 0: off, 1: in summer, 2: always\nfireworks=%d\n", (int)fireworks);
	fprintf(file, "# 0: off, 1: sometimes, 2: always\nrain=%d\n", (int)rain);
	fprintf(file, "# 0: normal, 1: vivid, 2: film, 3: miniature, 4: sepia\npicture_style=%d\n", (int)picture_style);
	fprintf(file, "shadow_strength=%d\n", (int)shadow_strength);
	fprintf(file, "light_hour=%d\n", (int)fixed_hour);
	fclose(file);
}


visual_fx_t::settings_t visual_fx_t::get_settings()
{
	const settings_t s = { time_tint, shadows, water_sparkle, night_glow, cloud_shadows, morning_mist, particles, reflections, light_shafts, lights,
		rain, fireworks, picture_style, shadow_strength, fixed_hour };
	return s;
}


void visual_fx_t::set_settings(const settings_t &s)
{
	time_tint = s.time_tint;
	shadows = s.shadows;
	water_sparkle = s.water_sparkle;
	night_glow = s.night_glow;
	cloud_shadows = s.cloud_shadows;
	morning_mist = s.morning_mist;
	particles = s.particles;
	reflections = s.reflections;
	light_shafts = s.light_shafts;
	lights = s.lights;
	rain = s.rain;
	fireworks = s.fireworks;
	picture_style = s.picture_style;
	shadow_strength = s.shadow_strength;
	fixed_hour = s.fixed_hour;
	settings_revision++;
}


void visual_fx_t::hide_ui(bool yesno)
{
	ui_hidden = yesno;
	photo_requested = false;
	world()->set_dirty();
}


void visual_fx_t::request_photo()
{
	hide_ui( true );
	photo_requested = true;
}


#if COLOUR_DEPTH == 0

bool visual_fx_t::begin_frame(karte_t *) { return false; }
void visual_fx_t::end_frame() {}
void visual_fx_t::display_water(scr_coord_val, scr_coord_val, koord, bool  CLIP_NUM_DEF_NOUSE) {}
void visual_fx_t::display_shadows(karte_t *, scr_coord_val, scr_coord_val, sint16, sint16  CLIP_NUM_DEF_NOUSE) {}
void visual_fx_t::display_reflections(karte_t *, scr_coord_val, scr_coord_val, sint16, sint16  CLIP_NUM_DEF_NOUSE) {}
void visual_fx_t::display_lights(karte_t *, scr_coord_val, scr_coord_val, sint16, sint16  CLIP_NUM_DEF_NOUSE) {}
void visual_fx_t::display_lamps(const planquadrat_t *, scr_coord_val, scr_coord_val  CLIP_NUM_DEF_NOUSE) {}
void visual_fx_t::display_overlay(karte_t *, scr_coord_val, scr_coord_val, sint16, sint16  CLIP_NUM_DEF_NOUSE) {}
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
// films use smaller steps to be smooth; these steps start at FIRST_FILM_STEP
static const int FILM_STEPS_PER_HOUR = 30;
static const int FIRST_FILM_STEP = 1000;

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
	if(  visual_fx_t::film_hour >= 0.0f  ) {
		return FIRST_FILM_STEP + (int)(visual_fx_t::film_hour * FILM_STEPS_PER_HOUR);
	}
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
// one half for each channel; without rounding the picture would get greenish, since green has one more bit
static uint32 spread_half = 16 * 0x00200801;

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
			p = unspread( (spread(p) * (32 - a) + glint_color * a + spread_half) >> 5 );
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
			dest[i] = unspread( (spread(dest[i]) * (32 - o[i]) + spread_half) >> 5 );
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


// ---------------------------------------------------------------- clouds and mist

// Both are computed on a coarse grid of screen points and interpolated between them.
static const int NODE = 8;
static const int NOISE_SIZE = 256;       // must be a power of two
static const float NOISE_PER_TILE = 4.0f; // samples per tile
static const int MAX_CLOUD_OPACITY = 104; // of 256
static const int MAX_MIST_OPACITY = 175; // of 256
static const int MAX_BEAM_OPACITY = 80; // of 256
static const int RAIN_CLOUD_OPACITY = 62;
static const int RAIN_MIST_OPACITY = 34;

static uint8 noise_map[NOISE_SIZE * NOISE_SIZE];
static bool noise_ready = false;

static std::vector<uint8> cloud_node[2], mist_node[2], beam_node[2];
static int current_node = 0;
static int nodes_w = 0;
static int nodes_h = 0;
static float cloud_level = 0.0f, mist_level = 0.0f; // 0..1
static float cloud_x = 0.0f, cloud_y = 0.0f, mist_x = 0.0f, mist_y = 0.0f;
static uint32 mist_color = 0; // spread
static float beam_level = 0.0f, beam_shift = 0.0f;
static uint32 beam_color = 0; // spread
static float rain_level = 0.0f;
static int wetness = 0; // 0..8

// how close is water; for the visible part of the map only
static std::vector<uint8> damp;
static int damp_x = 0, damp_y = 0, damp_w = 0, damp_h = 0;

enum particle_t { PARTICLE_NONE, PARTICLE_PETAL, PARTICLE_FIREFLY, PARTICLE_LEAF, PARTICLE_SNOW };
static particle_t particle_type = PARTICLE_NONE;
static uint32 particle_time = 0;
static float light_r = 1.0f, light_g = 1.0f, light_b = 1.0f;


static inline uint32 hash_int(uint32 x)
{
	x = (x ^ (x >> 16)) * 0x45D9F3Bu;
	x = (x ^ (x >> 16)) * 0x45D9F3Bu;
	return x ^ (x >> 16);
}


/// smooth noise without seams at the borders
static void build_noise()
{
	std::vector<float> sum( NOISE_SIZE * NOISE_SIZE, 0.0f );
	float weight = 1.0f;
	for(  int period = 8;  period <= 64;  period *= 2  ) {
		const int step = NOISE_SIZE / period;
		for(  int y = 0;  y < NOISE_SIZE;  y++  ) {
			for(  int x = 0;  x < NOISE_SIZE;  x++  ) {
				const int x0 = x / step, y0 = y / step;
				const int x1 = (x0 + 1) % period, y1 = (y0 + 1) % period;
				float fx = (float)(x % step) / step;
				float fy = (float)(y % step) / step;
				fx = fx * fx * (3.0f - 2.0f * fx);
				fy = fy * fy * (3.0f - 2.0f * fy);
#define LATTICE(i,j) ((hash_int( (i) + (j) * 1000 + period * 1000003 ) & 0xFFFF) / 65535.0f)
				const float top = LATTICE(x0, y0) * (1.0f - fx) + LATTICE(x1, y0) * fx;
				const float bottom = LATTICE(x0, y1) * (1.0f - fx) + LATTICE(x1, y1) * fx;
#undef LATTICE
				sum[y * NOISE_SIZE + x] += (top * (1.0f - fy) + bottom * fy) * weight;
			}
		}
		weight *= 0.5f;
	}
	for(  int i = 0;  i < NOISE_SIZE * NOISE_SIZE;  i++  ) {
		noise_map[i] = (uint8)(sum[i] / 1.875f * 255.0f);
	}
	noise_ready = true;
}


/// @returns 0..255 for a position in tiles
static float get_noise(float x, float y)
{
	x *= NOISE_PER_TILE;
	y *= NOISE_PER_TILE;
	const float floor_x = floorf( x ), floor_y = floorf( y );
	const float fx = x - floor_x, fy = y - floor_y;
	const int x0 = (int)floor_x & (NOISE_SIZE-1), y0 = (int)floor_y & (NOISE_SIZE-1);
	const int x1 = (x0 + 1) & (NOISE_SIZE-1), y1 = (y0 + 1) & (NOISE_SIZE-1);
	const float top = noise_map[y0 * NOISE_SIZE + x0] * (1.0f - fx) + noise_map[y0 * NOISE_SIZE + x1] * fx;
	const float bottom = noise_map[y1 * NOISE_SIZE + x0] * (1.0f - fx) + noise_map[y1 * NOISE_SIZE + x1] * fx;
	return top * (1.0f - fy) + bottom * fy;
}


/// position on the map (in tiles, for ground at the sea level) for a point on the screen
struct map_transform_t
{
	float x_off, y_off;
	int i_off, j_off;

	map_transform_t(karte_t *welt)
	{
		const viewport_t *viewport = welt->get_viewport();
		i_off = viewport->get_world_position().x + viewport->get_viewport_ij_offset().x;
		j_off = viewport->get_world_position().y + viewport->get_viewport_ij_offset().y;
		x_off = (float)(viewport->get_x_off() + raster / 2);
		y_off = (float)(viewport->get_y_off() + raster / 2 - tile_raster_scale_y( welt->get_groundwater() * TILE_HEIGHT_STEP, raster ));
	}

	void get(int sx, int sy, float &i, float &j) const
	{
		const float x = (sx - x_off) * 2.0f / raster;
		const float y = (sy - y_off) * 4.0f / raster;
		i = (y + x) * 0.5f + i_off;
		j = (y - x) * 0.5f + j_off;
	}
};


static void blur_damp(int count, int step, int line_step, int lines)
{
	static const int RADIUS = 3;
	std::vector<uint8> line( count );
	for(  int l = 0;  l < lines;  l++  ) {
		uint8 *p = &damp[l * line_step];
		for(  int i = 0;  i < count;  i++  ) {
			line[i] = p[i * step];
		}
		for(  int i = 0;  i < count;  i++  ) {
			int sum = 0;
			for(  int d = -RADIUS;  d <= RADIUS;  d++  ) {
				sum += line[ max( 0, min( count - 1, i + d ) ) ];
			}
			p[i * step] = (uint8)(sum / (2 * RADIUS + 1));
		}
	}
}


static void update_damp(karte_t *welt)
{
	const map_transform_t transform( welt );
	float i0, i1, j0, j1, dummy;
	transform.get( 0, 0, i0, dummy );
	transform.get( canvas_w, canvas_h, i1, dummy );
	transform.get( canvas_w, 0, dummy, j0 );
	transform.get( 0, canvas_h, dummy, j1 );
	const int x = (int)i0 - 4, y = (int)j0 - 4;
	const int w = (int)i1 + 5 - x, h = (int)j1 + 5 - y;

	// terraforming is rare, no need to check this in every frame
	static uint32 last_update = 0;
	static karte_t *last_welt = NULL;
	const uint32 now = dr_time();
	if(  x == damp_x  &&  y == damp_y  &&  w == damp_w  &&  h == damp_h  &&  welt == last_welt  &&  now - last_update < 2000  ) {
		return;
	}
	last_update = now;
	last_welt = welt;
	damp_x = x;
	damp_y = y;
	damp_w = w;
	damp_h = h;
	damp.assign( (size_t)w * h, 0 );
	for(  int j = 0;  j < h;  j++  ) {
		for(  int i = 0;  i < w;  i++  ) {
			const grund_t *gr = welt->lookup_kartenboden( koord( x + i, y + j ) );
			if(  gr  &&  (gr->is_water()  ||  gr->hat_weg( water_wt ))  ) {
				damp[j * w + i] = 255;
			}
		}
	}
	for(  int pass = 0;  pass < 2;  pass++  ) {
		blur_damp( w, 1, w, h );
		blur_damp( h, w, 1, w );
	}
}


static int get_damp(int i, int j)
{
	i -= damp_x;
	j -= damp_y;
	return i >= 0  &&  j >= 0  &&  i < damp_w  &&  j < damp_h ? damp[j * damp_w + i] : 0;
}


static float get_damp_smooth(float i, float j)
{
	// the value of a tile is valid in its middle
	i -= 0.5f;
	j -= 0.5f;
	const float floor_i = floorf( i ), floor_j = floorf( j );
	const int i0 = (int)floor_i, j0 = (int)floor_j;
	const float fi = i - floor_i, fj = j - floor_j;
	return (get_damp( i0, j0 ) * (1.0f - fi) + get_damp( i0 + 1, j0 ) * fi) * (1.0f - fj)
		+ (get_damp( i0, j0 + 1 ) * (1.0f - fi) + get_damp( i0 + 1, j0 + 1 ) * fi) * fj;
}


static void display_clouds_and_mist(karte_t *welt, const clip_dimension &clip  CLIP_NUM_DEF)
{
	std::vector<uint8> &cloud = cloud_node[current_node];
	std::vector<uint8> &mist = mist_node[current_node];
	std::vector<uint8> &beam = beam_node[current_node];
	const std::vector<uint8> &old_beam = beam_node[current_node ^ 1];
	const std::vector<uint8> &old_cloud = cloud_node[current_node ^ 1];
	const std::vector<uint8> &old_mist = mist_node[current_node ^ 1];
	const map_transform_t transform( welt );
	const float size_x = welt->get_size().x, size_y = welt->get_size().y;

	const int nx0 = clip.x / NODE, nx1 = (clip.xx - 1) / NODE + 1;
	const int ny0 = clip.y / NODE, ny1 = (clip.yy - 1) / NODE + 1;
	const int row_len = nx1 - nx0 + 1;

	// The columns at the border belong to two threads, thus use own rows to calculate
	std::vector<uint8> rows( row_len * 6 );
	uint8 *c0 = &rows[0], *c1 = &rows[row_len], *m0 = &rows[row_len * 2], *m1 = &rows[row_len * 3];
	uint8 *b0 = &rows[row_len * 4], *b1 = &rows[row_len * 5];
	std::vector<uint8> changed( row_len * 2 );

	// ordered dithering, otherwise there would be visible steps
	static const uint8 bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

	for(  int ny = ny0;  ny <= ny1;  ny++  ) {
		for(  int n = 0;  n < row_len;  n++  ) {
			float i, j;
			transform.get( (nx0 + n) * NODE, ny * NODE, i, j );
			const float border = fminf( fminf( i, j ), fminf( size_x - i, size_y - j ) );
			const float fade = ramp( border, 0.0f, 3.0f );
			c1[n] = 0;
			m1[n] = 0;
			b1[n] = 0;
			if(  fade > 0.0f  ) {
				if(  beam_level > 0.0f  ) {
					// parallel to the light, which comes from the upper left
					const float across = (i - j) * 0.5f * 0.85f - (i + j) * 0.25f * 0.55f;
					const float d = ramp( get_noise( across * 8.0f + beam_shift, 7.3f ), 122.0f, 175.0f );
					if(  d > 0.0f  ) {
						b1[n] = (uint8)(MAX_BEAM_OPACITY * beam_level * fade * d * (0.4f + 0.6f * ramp( get_noise( i * 1.1f, j * 1.1f + 23.0f + beam_shift ), 90.0f, 150.0f )));
					}
				}
				if(  cloud_level > 0.0f  ) {
					// the noise is stretched: clouds are about 10 tiles large
					const float d = get_noise( i * 0.7f + cloud_x, j * 0.7f + cloud_y );
					c1[n] = (uint8)(MAX_CLOUD_OPACITY * cloud_level * fade * ramp( d, 132.0f, 162.0f ));
				}
				if(  mist_level > 0.0f  ) {
					const float d = get_damp_smooth( i, j );
					if(  d > 0.0f  ) {
						const float wisps = 0.35f + 0.65f * ramp( get_noise( i * 1.3f + mist_x, j * 1.3f + mist_y ), 85.0f, 165.0f );
						m1[n] = (uint8)(MAX_MIST_OPACITY * mist_level * fade * wisps * ramp( d, 0.0f, 110.0f ));
					}
				}
			}
			if(  rain_level > 0.0f  ) {
				c1[n] = (uint8)max( (int)c1[n], (int)(RAIN_CLOUD_OPACITY * rain_level * fade) );
				m1[n] = (uint8)max( (int)m1[n], (int)(RAIN_MIST_OPACITY * rain_level * fade) );
			}
			const size_t pos = (size_t)ny * nodes_w + nx0 + n;
			// the last column of this thread is the first one of the next thread
			if(  n < row_len - 1  ||  clip.xx >= display_get_width()  ||  clip.xx % NODE != 0  ) {
				cloud[pos] = c1[n];
				mist[pos] = m1[n];
				beam[pos] = b1[n];
			}
			changed[row_len + n] = c1[n] != old_cloud[pos]  ||  m1[n] != old_mist[pos]  ||  b1[n] != old_beam[pos];
		}

		if(  ny > ny0  ) {
			const int cell_y = (ny - 1) * NODE;
			const int y0 = max( cell_y, clip.y );
			const int y1 = min( cell_y + NODE, clip.yy );
			for(  int n = 0;  n < row_len - 1;  n++  ) {
				const int cell_x = (nx0 + n) * NODE;
				const int x0 = max( cell_x, clip.x );
				const int x1 = min( cell_x + NODE, clip.xx );
				if(  changed[n]  ||  changed[n+1]  ||  changed[row_len+n]  ||  changed[row_len+n+1]  ) {
					mark_rect_dirty_clip( x0, y0, x1 - 1, y1 - 1  CLIP_NUM_PAR );
				}
				const bool has_cloud = c0[n] | c0[n+1] | c1[n] | c1[n+1];
				const bool has_mist = m0[n] | m0[n+1] | m1[n] | m1[n+1];
				const bool has_beam = b0[n] | b0[n+1] | b1[n] | b1[n+1];
				if(  !has_cloud  &&  !has_mist  &&  !has_beam  ) {
					continue;
				}
				for(  int y = y0;  y < y1;  y++  ) {
					const int fy = y - cell_y;
					const uint8 *threshold = bayer[y & 3];
					PIXVAL *p = canvas + (size_t)y * canvas_w + x0;
					// opacity * NODE
					const int cl = c0[n] * (NODE - fy) + c1[n] * fy;
					const int cr = c0[n+1] * (NODE - fy) + c1[n+1] * fy;
					const int ml = m0[n] * (NODE - fy) + m1[n] * fy;
					const int mr = m0[n+1] * (NODE - fy) + m1[n+1] * fy;
					const int bl = b0[n] * (NODE - fy) + b1[n] * fy;
					const int br = b0[n+1] * (NODE - fy) + b1[n+1] * fy;
					for(  int x = x0;  x < x1;  x++, p++  ) {
						const int fx = x - cell_x;
						// from (256 * NODE * NODE) to 32 steps
						const int dither = threshold[x & 3] * (NODE * NODE / 2);
						const uint32 c = (cl * (NODE - fx) + cr * fx + dither) / (8 * NODE * NODE);
						const uint32 m = (ml * (NODE - fx) + mr * fx + dither) / (8 * NODE * NODE);
						const uint32 b = has_beam ? (bl * (NODE - fx) + br * fx + dither) / (8 * NODE * NODE) : 0;
						if(  c | m | b  ) {
							uint32 color = spread( *p );
							color = ((color * (32 - c) + spread_half) >> 5) & spread_mask;
							color = ((color * (32 - m) + mist_color * m + spread_half) >> 5) & spread_mask;
							*p = unspread( (color * (32 - b) + beam_color * b + spread_half) >> 5 );
						}
					}
				}
			}
		}
		// next row
		uint8 *swap_row = c0; c0 = c1; c1 = swap_row;
		swap_row = m0; m0 = m1; m1 = swap_row;
		swap_row = b0; b0 = b1; b1 = swap_row;
		memcpy( &changed[0], &changed[row_len], row_len );
	}
}


// ---------------------------------------------------------------- particles

static inline void blend_pixel(int x, int y, uint32 color, int alpha, const clip_dimension &clip)
{
	if(  alpha > 0  &&  x >= clip.x  &&  x < clip.xx  &&  y >= clip.y  &&  y < clip.yy  ) {
		PIXVAL &p = canvas[(size_t)y * canvas_w + x];
		p = unspread( (spread( p ) * (32 - alpha) + color * alpha + spread_half) >> 5 );
	}
}


static uint32 lit_color(int r, int g, int b)
{
	return spread( get_system_color( (uint)fminf( 255.0f, r * light_r ), (uint)fminf( 255.0f, g * light_g ), (uint)fminf( 255.0f, b * light_b ) ) );
}


/// All movements depend only on the tile and the time, there is no state to keep.
static void display_particle(uint32 seed, int xpos, int ypos, const clip_dimension &clip  CLIP_NUM_DEF)
{
	const uint32 r1 = hash_int( seed );
	const uint32 r2 = hash_int( r1 + 1 );
	const float a = (r1 & 0xFF) / 255.0f, b = ((r1 >> 8) & 0xFF) / 255.0f, c = ((r1 >> 16) & 0xFF) / 255.0f;
	const float pi2 = (float)(2.0 * M_PI);

	// start somewhere on the tile
	float x = xpos + raster * (0.5f + (a - b) * 0.5f);
	float y = ypos + raster * (0.5f + (a + b) * 0.25f);
	const int size = max( 1, (raster + 24) / 48 );

	if(  particle_type == PARTICLE_FIREFLY  ) {
		const float t = (particle_time % 3600000) / 1000.0f;
		const float blink = sinf( t * (1.2f + c * 0.8f) + a * pi2 );
		if(  blink <= 0.0f  ) {
			return;
		}
		x += raster * 0.25f * sinf( t * (0.25f + b * 0.2f) + c * pi2 );
		y += raster * 0.12f * sinf( t * (0.37f + a * 0.2f) + b * pi2 ) - raster * 0.15f;
		const uint32 color = spread( get_system_color( 210, 255, 90 ) );
		const int px = (int)x, py = (int)y;
		const int halo = size + max( 1, raster / 32 );
		for(  int dy = -halo;  dy <= halo;  dy++  ) {
			for(  int dx = -halo;  dx <= halo;  dx++  ) {
				const float d = sqrtf( (float)(dx * dx + dy * dy) ) / (halo + 0.5f);
				if(  d < 1.0f  ) {
					blend_pixel( px + dx, py + dy, color, (int)(blink * 14.0f * (1.0f - d)), clip );
				}
			}
		}
		for(  int dy = 0;  dy < size;  dy++  ) {
			for(  int dx = 0;  dx < size;  dx++  ) {
				blend_pixel( px + dx, py + dy, color, (int)(blink * 32.0f), clip );
			}
		}
		mark_rect_dirty_clip( px - halo, py - halo, px + halo, py + halo  CLIP_NUM_PAR );
		return;
	}

	// everything else falls down
	const bool snow = particle_type == PARTICLE_SNOW;
	const uint32 duration = snow ? 5000 + (r2 & 0x7FF) : 6500 + (r2 & 0xFFF);
	const float t = ((particle_time + (r2 >> 8)) % duration) / (float)duration; // 0..1
	const float height = raster * (snow ? 1.1f : 0.55f);
	const float drift = raster * (snow ? 0.3f : 0.55f);
	const float sway = sinf( t * pi2 * (2.0f + c) + b * pi2 );
	x += drift * t + sway * raster * (snow ? 0.02f : 0.05f);
	y -= height * (1.0f - t);
	const float fade = fminf( ramp( t, 0.0f, 0.1f ), 1.0f - ramp( t, 0.88f, 1.0f ) );
	const int alpha = (int)(fade * (snow ? 26.0f : 32.0f));
	if(  alpha <= 0  ) {
		return;
	}

	uint32 color;
	if(  snow  ) {
		color = lit_color( 250, 252, 255 );
	}
	else if(  particle_type == PARTICLE_PETAL  ) {
		color = r2 & 0x10 ? lit_color( 255, 196, 214 ) : lit_color( 255, 226, 234 );
	}
	else {
		static const uint8 leaf_colors[4][3] = { { 214, 92, 30 }, { 232, 160, 40 }, { 186, 52, 30 }, { 160, 104, 44 } };
		const uint8 *l = leaf_colors[(r2 >> 4) & 3];
		color = lit_color( l[0], l[1], l[2] );
	}
	// leaves turn while they are falling
	const int w = size + (!snow  &&  sway > 0.0f ? 1 : 0);
	const int h = size;
	const int px = (int)x, py = (int)y;
	for(  int dy = 0;  dy < h;  dy++  ) {
		for(  int dx = 0;  dx < w;  dx++  ) {
			blend_pixel( px + dx, py + dy, color, alpha, clip );
		}
	}
	mark_rect_dirty_clip( px, py, px + w - 1, py + h - 1  CLIP_NUM_PAR );
}


/// falling drops and their splashes
static void display_rain(uint32 seed, int xpos, int ypos, bool water, const clip_dimension &clip  CLIP_NUM_DEF)
{
	static const uint32 FALL = 380, SPLASH = 260; // ms
	const uint32 r = hash_int( seed );
	const uint32 time = particle_time + (r & 0xFFFF);
	const uint32 duration = FALL + SPLASH + ((r >> 16) & 0xFF);
	// another place for each drop
	const uint32 r2 = hash_int( r + time / duration );
	if(  (r2 >> 24) >= rain_level * 256.0f  ) {
		return;
	}
	const uint32 t = time % duration;
	const float a = (r2 & 0xFF) / 255.0f, b = ((r2 >> 8) & 0xFF) / 255.0f;
	const int x = xpos + (int)(raster * (0.5f + (a - b) * 0.5f));
	const int y = ypos + (int)(raster * (0.5f + (a + b) * 0.25f));
	static const float SLANT = 0.22f;

	if(  t < FALL  ) {
		const int height = (int)(raster * 1.3f * (FALL - t) / FALL);
		const int length = max( 3, raster / 6 );
		const uint32 color = lit_color( 205, 218, 235 );
		const int px = x + (int)(height * SLANT);
		for(  int i = 0;  i < length;  i++  ) {
			blend_pixel( px + (int)(i * SLANT), y - height - i, color, 5 + 8 * (length - i) / length, clip );
		}
		mark_rect_dirty_clip( px, y - height - length + 1, px + (int)(length * SLANT) + 1, y - height  CLIP_NUM_PAR );
	}
	else if(  t < FALL + SPLASH  ) {
		const float age = (t - FALL) / (float)SPLASH;
		const uint32 color = lit_color( 215, 226, 240 );
		// rings on water, small ones elsewhere
		const float rx = fmaxf( 1.0f, raster * (water ? 0.07f : 0.03f) * (0.3f + age) );
		const int alpha = (int)((water ? 15.0f : 11.0f) * (1.0f - age));
		const int ix = (int)rx;
		for(  int dx = -ix;  dx <= ix;  dx++  ) {
			const int dy = (int)(0.5f * sqrtf( rx * rx - dx * dx ) + 0.5f);
			blend_pixel( x + dx, y - dy, color, alpha, clip );
			if(  dy > 0  &&  water  ) {
				blend_pixel( x + dx, y + dy, color, alpha, clip );
			}
		}
		mark_rect_dirty_clip( x - ix, y - ix - 1, x + ix, y + ix + 1  CLIP_NUM_PAR );
	}
}


void visual_fx_t::display_overlay(karte_t *welt, scr_coord_val lt_x, scr_coord_val w, sint16 y_min, sint16 y_max  CLIP_NUM_DEF)
{
	clip_dimension clip = display_get_clip_wh( CLIP_NUM_VAR );
	clip.x  = max( clip.x, 0 );
	clip.y  = max( clip.y, 0 );
	clip.xx = min( clip.xx, canvas_w );
	clip.yy = min( clip.yy, canvas_h );
	if(  clip.x >= clip.xx  ||  clip.y >= clip.yy  ) {
		return;
	}
	if(  cloud_level > 0.0f  ||  mist_level > 0.0f  ||  beam_level > 0.0f  ||  rain_level > 0.0f  ) {
		display_clouds_and_mist( welt, clip  CLIP_NUM_PAR );
	}
	const int drops = rain_level <= 0.0f  ||  raster < 16 ? 0 : (raster >= 96 ? 6 : (raster >= 48 ? 3 : 1));
	if(  particle_type == PARTICLE_NONE  &&  drops == 0  ) {
		return;
	}

	const viewport_t *viewport = welt->get_viewport();
	const int i_off = viewport->get_world_position().x + viewport->get_viewport_ij_offset().x;
	const int j_off = viewport->get_world_position().y + viewport->get_viewport_ij_offset().y;
	const int dpy_width = display_get_width() / raster + 2;

	for(  int y = y_min - 4;  y < y_max + 8;  y++  ) {
		const int ypos = y * (raster / 4) + viewport->get_y_off();
		for(  int x = -4 - ((y + dpy_width) & 1);  x * (raster / 2) + viewport->get_x_off() < lt_x + w + raster;  x += 2  ) {
			const int xpos = x * (raster / 2) + viewport->get_x_off();
			if(  xpos + 2 * raster <= lt_x  ) {
				continue;
			}
			const koord k( ((y + x) >> 1) + i_off, ((y - x) >> 1) + j_off );
			const grund_t *gr = welt->lookup_kartenboden( k );
			if(  gr == NULL  ) {
				continue;
			}
			const int yypos = ypos - tile_raster_scale_y( gr->get_hoehe() * TILE_HEIGHT_STEP, raster );
			if(  yypos - raster >= clip.yy  ||  yypos + 2 * raster <= clip.y  ) {
				continue;
			}
			const uint32 seed = hash_int( (uint32)(uint16)k.x | ((uint32)(uint16)k.y << 16) );
			for(  int i = 0;  i < drops;  i++  ) {
				display_rain( seed + i * 104729, xpos, yypos, gr->is_water(), clip  CLIP_NUM_PAR );
			}
			int count = 0;
			switch(  particle_type  ) {
				case PARTICLE_SNOW: {
					const climate cl = welt->get_climate( k );
					count = cl == desert_climate  ||  cl == tropic_climate ? 0 : 3;
					break;
				}
				case PARTICLE_NONE:
					break;
				case PARTICLE_FIREFLY:
					// near the water, but not above of the open sea
					if(  !gr->is_water()  ) {
						const int d = get_damp( k.x, k.y );
						count = d > 40 ? 1 + (seed & 1) : (gr->find<baum_t>()  &&  (seed & 7) == 0);
					}
					break;
				default:
					count = gr->find<baum_t>() ? 2 + (seed & 1) : 0;
					break;
			}
			for(  int i = 0;  i < count;  i++  ) {
				display_particle( seed + i * 7919, xpos, yypos, clip  CLIP_NUM_PAR );
			}
		}
	}
}


// ---------------------------------------------------------------- glow of lights

// Everything brighter than the light of the night must be a lamp or a window. These pixels
// are collected in small cells, blurred and added to the picture.
static const int GLOW_CELL = 4;
static float glow_level = 0.0f;
static int glow_threshold = 255;
static std::vector<uint16> glow_buffer, glow_temp, glow_wide; // three channels per cell
static std::vector<uint8> glow_final[2];
static int current_glow = 0;


/// box blur of three interleaved channels
static void blur_glow(const std::vector<uint16> &from, std::vector<uint16> &to, int count, int step, int lines, int line_step, int radius)
{
	const int size = 2 * radius + 1;
	const uint32 factor = 65536 / size;
	for(  int l = 0;  l < lines;  l++  ) {
		for(  int channel = 0;  channel < 3;  channel++  ) {
			const uint16 *src = &from[l * line_step * 3 + channel];
			uint16 *dest = &to[l * line_step * 3 + channel];
			const int s = step * 3;
			uint32 sum = 0;
			for(  int i = 0;  i < min( radius, count );  i++  ) {
				sum += src[i * s];
			}
			for(  int i = 0;  i < count;  i++  ) {
				if(  i + radius < count  ) {
					sum += src[(i + radius) * s];
				}
				dest[i * s] = (uint16)min( 65535u, (uint32)(((uint64)sum * factor) >> 16) );
				if(  i >= radius  ) {
					sum -= src[(i - radius) * s];
				}
			}
		}
	}
}


static void display_glow()
{
	clip_dimension clip = display_get_clip_wh();
	clip.x  = max( clip.x, 0 );
	clip.y  = max( clip.y, 0 );
	clip.xx = min( clip.xx, canvas_w );
	clip.yy = min( clip.yy, canvas_h );
	if(  clip.x >= clip.xx  ||  clip.y >= clip.yy  ) {
		return;
	}
	const int w = (canvas_w + GLOW_CELL - 1) / GLOW_CELL;
	const int h = (canvas_h + GLOW_CELL - 1) / GLOW_CELL;
	const size_t values = (size_t)w * h * 3;
	if(  glow_buffer.size() != values  ) {
		glow_temp.assign( values, 0 );
		glow_wide.assign( values, 0 );
		glow_final[0].assign( values, 0 );
		glow_final[1].assign( values, 0 );
	}
	glow_buffer.assign( values, 0 );
	current_glow ^= 1;

	const bool green6 = display_get_green_bits() == 6;
	const int red_shift = green6 ? 11 : 10;
	const int green_mask = green6 ? 0x3F : 0x1F;
	const int green_scale = green6 ? 2 : 3;

	for(  int y = clip.y;  y < clip.yy;  y++  ) {
		const PIXVAL *p = canvas + (size_t)y * canvas_w;
		uint16 *cells = &glow_buffer[(size_t)(y / GLOW_CELL) * w * 3];
		for(  int x = clip.x;  x < clip.xx;  x++  ) {
			const int r = ((p[x] >> red_shift) & 0x1F) << 3;
			const int g = ((p[x] >> 5) & green_mask) << green_scale;
			const int b = (p[x] & 0x1F) << 3;
			const int excess = ((r * 2 + g * 5 + b) >> 3) - glow_threshold;
			if(  excess > 0  ) {
				uint16 *cell = cells + (x / GLOW_CELL) * 3;
				const int weight = min( excess, 64 );
				cell[0] += (r * weight) >> 6;
				cell[1] += (g * weight) >> 6;
				cell[2] += (b * weight) >> 6;
			}
		}
	}

	// a bright one close to the lamp, and a faint and wide one
	const int radius = max( 1, raster / 64 );
	const int wide_radius = max( 2, raster / 20 );
	blur_glow( glow_buffer, glow_temp, w, 1, h, w, radius );
	blur_glow( glow_temp, glow_buffer, h, w, w, 1, radius );
	blur_glow( glow_buffer, glow_temp, w, 1, h, w, wide_radius );
	blur_glow( glow_temp, glow_wide, h, w, w, 1, wide_radius );
	blur_glow( glow_wide, glow_temp, w, 1, h, w, wide_radius / 2 + 1 );
	blur_glow( glow_temp, glow_wide, h, w, w, 1, wide_radius / 2 + 1 );

	std::vector<uint8> &glow = glow_final[current_glow];
	const std::vector<uint8> &old = glow_final[current_glow ^ 1];
	const int near_factor = (int)(glow_level * 22.0f);
	const int wide_factor = (int)(glow_level * 72.0f);
	for(  size_t i = 0;  i < values;  i++  ) {
		glow[i] = (uint8)min( 150, (glow_buffer[i] * near_factor + glow_wide[i] * wide_factor) >> 8 );
	}

	static const uint8 bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
	const int green_max = green6 ? 63 : 31;
	const int cx1 = (clip.xx - 1) / GLOW_CELL, cy1 = (clip.yy - 1) / GLOW_CELL;
	for(  int cy = clip.y / GLOW_CELL;  cy <= cy1;  cy++  ) {
		const size_t row = (size_t)cy * w * 3;
		const size_t next_row = cy + 1 < h ? row + w * 3 : row;
		const int y0 = max( cy * GLOW_CELL, clip.y );
		const int y1 = min( (cy + 1) * GLOW_CELL, clip.yy );
		for(  int cx = clip.x / GLOW_CELL;  cx <= cx1;  cx++  ) {
			const int next = cx + 1 < w ? 3 : 0;
			const uint8 *a = &glow[row + cx * 3], *c = &glow[next_row + cx * 3];
			const uint8 *old_a = &old[row + cx * 3], *old_c = &old[next_row + cx * 3];
			const int x0 = max( cx * GLOW_CELL, clip.x );
			const int x1 = min( (cx + 1) * GLOW_CELL, clip.xx );
			if(  memcmp( a, old_a, 3 + next )  ||  memcmp( c, old_c, 3 + next )  ) {
				mark_rect_dirty_clip( x0, y0, x1 - 1, y1 - 1  CLIP_NUM_DEFAULT );
			}
			int any = 0;
			for(  int i = 0;  i < 3 + next;  i++  ) {
				any |= a[i] | c[i];
			}
			if(  any < 2  ) {
				continue;
			}
			for(  int y = y0;  y < y1;  y++  ) {
				const int fy = y - cy * GLOW_CELL;
				PIXVAL *p = canvas + (size_t)y * canvas_w + x0;
				int left[3], right[3];
				for(  int i = 0;  i < 3;  i++  ) {
					left[i]  = a[i] * (GLOW_CELL - fy) + c[i] * fy;
					right[i] = a[i+next] * (GLOW_CELL - fy) + c[i+next] * fy;
				}
				for(  int x = x0;  x < x1;  x++, p++  ) {
					const int fx = x - cx * GLOW_CELL;
					const int dither = bayer[y & 3][x & 3];
					int g[3];
					for(  int i = 0;  i < 3;  i++  ) {
						g[i] = (left[i] * (GLOW_CELL - fx) + right[i] * fx) / (GLOW_CELL * GLOW_CELL); // 0..255
					}
					// "screen": never brighter than white
					const int pr = (*p >> red_shift) & 0x1F, pg = (*p >> 5) & green_mask, pb = *p & 0x1F;
					const int nr = pr + (((31 - pr) * g[0] + dither * 16) >> 8);
					const int ng = pg + (((green_max - pg) * g[1] + dither * 16) >> 8);
					const int nb = pb + (((31 - pb) * g[2] + dither * 16) >> 8);
					*p = (PIXVAL)((nr << red_shift) | (ng << 5) | nb);
				}
			}
		}
	}
}


// ---------------------------------------------------------------- reflections

// What a pixel of the ground is made of: 0 does not reflect at all
#define SURFACE_ROAD (0x80)
#define SURFACE_WATER (20) // opacity of the mirrored image, of 32
static std::vector<uint8> surface;
// All pixels with something mirrored, to find the changes from frame to frame
static std::vector<PIXVAL> mirrored[2];
static int current_mirrored = 0;
static int mirror_phase = 0;
static uint32 wet_color = 0; // spread, colour of the sky


static void fill_surface(int xpos, int ypos, int up, uint8 value, const clip_dimension &clip)
{
	const int center = ypos + (raster * 3) / 4;
	for(  int y = max( center - raster / 4 - up, clip.y );  y < min( center + raster / 4, clip.yy );  y++  ) {
		const int dy = y >= center ? y - center : max( 0, center - up - y );
		const int half_width = raster / 2 - 2 * dy;
		const int x0 = max( xpos + raster / 2 - half_width, clip.x );
		const int x1 = min( xpos + raster / 2 + half_width, clip.xx );
		if(  x0 < x1  ) {
			memset( &surface[(size_t)y * canvas_w + x0], value, x1 - x0 );
		}
	}
}


static uint8 get_surface(const grund_t *gr)
{
	if(  gr->is_water()  ) {
		return visual_fx_t::reflections ? SURFACE_WATER : 0;
	}
	// sloped tiles may be drawn again later
	if(  wetness > 0  &&  gr->hat_weg( road_wt )  &&  gr->get_grund_hang() == slope_t::flat  &&  !gr->ist_bruecke()  &&  !gr->get_flag( grund_t::draw_as_obj )  ) {
		return SURFACE_ROAD;
	}
	return 0;
}


/// Draws the image upside down, but only on water and wet roads, which are @p depth pixels below of the object.
static void mirror_image(const image_id *img, int layers, sint8 player_nr, bool upright, int xpos, int ypos, int depth, const clip_dimension &clip)
{
	std::vector<PIXVAL> &result = mirrored[current_mirrored];
	std::vector<sint16> bottom; // for each column
	int bottom_x = 0;
	const int max_height = (raster * 9) / 4;

	for(  int layer = 0;  layer < layers;  layer++  ) {
		scr_coord_val ix, iy, iw, ih;
		const PIXVAL *data = display_get_current_image_data( img[layer], player_nr, &ix, &iy, &iw, &ih );
		if(  data == NULL  ) {
			return;
		}
		iy -= layer * raster;

		if(  layer == 0  ) {
			if(  xpos + ix >= clip.xx  ||  xpos + ix + iw <= clip.x  ||  ypos + iy >= clip.yy  ||  ypos + iy + ih + max_height + 2 * depth <= clip.y  ) {
				// this is also sufficient for the upper layers, since they are mirrored below of the first one
				return;
			}
			bottom.assign( iw, -32768 );
			bottom_x = ix;
			int lowest = -32768;
			const PIXVAL *sp = data;
			for(  int row = 0;  row < ih;  row++  ) {
				int x = 0;
				uint16 run = *sp++;
				do {
					x += run & 0x7FFF;
					run = *sp++;
					const int len = run & 0x7FFF;
					for(  int i = x;  i < min( x + len, (int)iw );  i++  ) {
						bottom[i] = iy + row;
						lowest = iy + row;
					}
					x += len;
					sp += len;
				} while(  (run = *sp++) != 0  );
			}
			if(  upright  ) {
				// trees and poles stand on their lowest pixel
				bottom.assign( iw, lowest );
			}
		}

		const PIXVAL *sp = data;
		for(  int row = 0;  row < ih;  row++  ) {
			int x = ix;
			uint16 run = *sp++;
			do {
				x += run & 0x7FFF;
				run = *sp++;
				const int len = run & 0x7FFF;
				if(  !(run & 0x8000)  ) {
					for(  int i = 0;  i < len;  i++  ) {
						const int col = x + i - bottom_x;
						if(  col < 0  ||  col >= (int)bottom.size()  ||  bottom[col] == -32768  ) {
							continue;
						}
						const int height = bottom[col] - (iy + row);
						if(  height < 0  ||  height >= max_height  ) {
							continue;
						}
						const int py = ypos + bottom[col] + height + 2 * depth + 1;
						if(  py < clip.y  ||  py >= clip.yy  ) {
							continue;
						}
						// small waves
						static const sint8 wobble[16] = { 0, 1, 1, 0, 0, -1, 0, 0, 1, 0, -1, -1, 0, 0, 1, 0 };
						const int px = xpos + x + i + (raster >= 48 ? wobble[(py / 2 + mirror_phase) & 15] : 0);
						if(  px < clip.x  ||  px >= clip.xx  ) {
							continue;
						}
						const size_t pos = (size_t)py * canvas_w + px;
						const int alpha = (surface[pos] * (max_height - height)) / max_height;
						if(  alpha > 0  ) {
							// replace what was mirrored here before by something farther away
							PIXVAL &p = canvas[pos];
							p = unspread( (spread( p ) * (32 - alpha) + spread( sp[i] ) * alpha + spread_half) >> 5 );
							result[pos] = p != 0 ? p : 1;
						}
					}
				}
				x += len;
				sp += len;
			} while(  (run = *sp++) != 0  );
		}
	}
}


// ---------------------------------------------------------------- lights of vehicles and streets

struct light_stamp_t {
	int x, y, w, h; // position relative to the lamp
	std::vector<uint8> a;
};

enum { STAMP_LAMP, STAMP_ROAD, STAMP_RAIL = STAMP_ROAD + 9, MAX_STAMPS = STAMP_RAIL + 9 };
static light_stamp_t light_stamps[MAX_STAMPS];
static int light_stamp_raster = -1;

// brightness of the artificial light for each pixel of the ground, this frame and the last one
static std::vector<uint8> light_map[2];
static int current_light_map = 0;
// Head lights are put on after the objects of each tile, since slopes, bridges and elevated ways are drawn with the
// objects and would cover them: their brightness (this frame and the last one), the height of the vehicle and
// whether a pixel got its light already in this frame.
static std::vector<uint8> beam_map[2];
static std::vector<uint8> beam_height;
static std::vector<uint8> beam_done;
static float lamp_level = 0.0f;
// factor (8.8 fixed point) for the ground in full light, and what is added to it
static int light_factor[3];
static int light_base[3];


/// directions on the map, x is lower right and y is lower left on the screen
static bool get_direction_vector(ribi_t::ribi dir, int &dx, int &dy)
{
	dx = ((dir & ribi_t::east)  != 0) - ((dir & ribi_t::west)  != 0);
	dy = ((dir & ribi_t::south) != 0) - ((dir & ribi_t::north) != 0);
	return dx != 0  ||  dy != 0;
}


static void build_light_stamps()
{
	light_stamp_raster = raster;
	for(  int i = 0;  i < MAX_STAMPS;  i++  ) {
		light_stamp_t &s = light_stamps[i];
		const bool lamp = i == STAMP_LAMP;
		const bool rail = i >= STAMP_RAIL;
		const int dir = lamp ? 0 : (i - (rail ? STAMP_RAIL : STAMP_ROAD));
		float dx = (float)(dir % 3 - 1), dy = (float)(dir / 3 - 1);
		if(  !lamp  &&  dx == 0.0f  &&  dy == 0.0f  ) {
			continue;
		}
		const float norm = sqrtf( dx * dx + dy * dy );
		if(  !lamp  ) {
			dx /= norm;
			dy /= norm;
		}
		const float length = lamp ? 0.85f : (rail ? 2.6f : 1.35f); // tiles
		s.w = (int)(2.0f * length * raster) + 1;
		s.h = s.w / 2 + 1;
		s.x = -s.w / 2;
		s.y = -s.h / 2;
		s.a.assign( (size_t)s.w * s.h, 0 );
		for(  int y = 0;  y < s.h;  y++  ) {
			for(  int x = 0;  x < s.w;  x++  ) {
				const float sx = (x + s.x) / (float)raster, sy = (y + s.y) / (float)raster;
				const float u = sx + 2.0f * sy, v = 2.0f * sy - sx;
				float value;
				if(  lamp  ) {
					const float d = (u * u + v * v) / (length * length);
					value = d < 1.0f ? 0.8f * (1.0f - d) * (1.0f - d) : 0.0f;
				}
				else {
					const float along = u * dx + v * dy;
					const float across = v * dx - u * dy;
					const float width = (rail ? 0.13f : 0.11f) + along * 0.3f;
					const float q = across / width;
					value = along > 0.0f  &&  along < length  &&  q > -1.0f  &&  q < 1.0f
						? ramp( along, 0.0f, 0.12f ) * powf( 1.0f - along / length, 1.4f ) * (1.0f - q * q) : 0.0f;
				}
				s.a[(size_t)y * s.w + x] = (uint8)(255.0f * value);
			}
		}
	}
}


/// @param height for head lights the height of the vehicle (+64, and 128 if it is on a slope), or -1 for lamps on the ground
static void add_light(const light_stamp_t &s, int px, int py, const clip_dimension &clip, int height = -1)
{
	const int x0 = max( px + s.x, clip.x ), x1 = min( px + s.x + s.w, clip.xx );
	const int y0 = max( py + s.y, clip.y ), y1 = min( py + s.y + s.h, clip.yy );
	std::vector<uint8> &map = height < 0 ? light_map[current_light_map] : beam_map[current_light_map];
	for(  int y = y0;  y < y1;  y++  ) {
		const uint8 *src = &s.a[(size_t)(y - py - s.y) * s.w] - (px + s.x);
		uint8 *dest = &map[(size_t)y * canvas_w];
		uint8 *h = height < 0 ? NULL : &beam_height[(size_t)y * canvas_w];
		for(  int x = x0;  x < x1;  x++  ) {
			// overlapping lights add up, but are never brighter than full light
			dest[x] = (uint8)(dest[x] + ((255 - dest[x]) * src[x]) / 255);
			if(  h  &&  src[x] > 0  ) {
				h[x] = (uint8)height;
			}
		}
	}
}


/// makes a pixel brighter by the artificial light of the given level (0..255)
static inline PIXVAL lit_pixel(PIXVAL p, int level, int dither, int red_shift, int green_max, bool green6)
{
	const int r = (p >> red_shift) & 0x1F, g = (p >> 5) & green_max, b = p & 0x1F;
	const int nr = (r * (256 * 255 + light_factor[0] * level) + light_base[0] * level + dither * 255) / (256 * 255);
	const int ng = (g * (256 * 255 + light_factor[1] * level) + light_base[1] * level * (green6 ? 2 : 1) + dither * 255) / (256 * 255);
	const int nb = (b * (256 * 255 + light_factor[2] * level) + light_base[2] * level + dither * 255) / (256 * 255);
	return (PIXVAL)((min( nr, 31 ) << red_shift) | (min( ng, green_max ) << 5) | min( nb, 31 ));
}

static const uint8 bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };


/// @returns true if there is a street lamp on this tile; its position is relative to the image of the tile
static bool get_street_lamp(const grund_t *gr, int &x, int &y)
{
	if(  gr->ist_bruecke()  ||  gr->ist_tunnel()  ||  gr->get_grund_hang() != slope_t::flat  ) {
		return false;
	}
	const weg_t *road = gr->get_weg( road_wt );
	if(  road == NULL  ||  !road->hat_gehweg()  ) {
		return false;
	}
	const koord k = gr->get_pos().get_2d();
	const ribi_t::ribi ribi = road->get_ribi_unmasked();
	const int side = ((k.x + k.y) >> 1) & 1 ? 1 : -1;
	float u, v; // on the sidewalk
	if(  ribi_t::is_straight( ribi )  ) {
		if(  (k.x + k.y) & 1  ) {
			return false;
		}
		const bool east_west = (ribi & ribi_t::eastwest) != 0;
		u = east_west ? 0.0f : side * 0.4f;
		v = east_west ? side * 0.4f : 0.0f;
	}
	else {
		u = -0.4f;
		v = 0.4f;
	}
	x = (int)(raster * (0.5f + (u - v) * 0.5f));
	y = (int)(raster * (0.75f + (u + v) * 0.25f));
	return true;
}


struct vehicle_light_t {
	int dx, dy;            // direction on the map
	int front_x, front_y;  // ends of the vehicle on the screen
	int rear_x, rear_y;
	int image_x, image_y;  // origin of the image on the screen
	bool head, tail, rail;
};


/// Lamps at one end of a vehicle
struct lamp_places_t {
	int count;
	int x[2], y[2]; // in pixels of the original image
	bool painted;   // the image has its own lamps there
};


/**
 * Finds the places of the lamps on the image of a vehicle, since the bodies differ a lot in length, width and shape.
 * @param ex,ey screen direction to this end: (+-2,1), (0,1) or (+-1,0)
 */
static void find_lamps(image_id image, int ex, int ey, bool tail, lamp_places_t &lamps)
{
	lamps.count = 0;
	lamps.painted = false;
	const PIXVAL *sp = display_get_base_image_data( image );
	scr_coord_val ix, iy, iw = 0, ih = 0;
	display_get_base_image_offset( image, &ix, &iy, &iw, &ih );
	if(  sp == NULL  ||  iw <= 0  ||  ih <= 0  ) {
		return;
	}

	// For each line along the vehicle: the last pixel at this end. The lines are numbered from the roof to the ground.
	const bool upright = ex == 0;
	const bool slanted = !upright  &&  ey != 0;
	const int sign = ex < 0 ? -1 : 1;
	static thread_local std::vector<sint16> ends;
	const int line_count = slanted ? 2 * ih + iw : ih;
	const int none = -32768;
	ends.assign( line_count, none );
	int first = line_count, last = -1, end = none, start = 32767;
	struct { int count, x, y; } group_sum[2] = {};
	static thread_local std::vector<std::pair<sint16, sint16> > lights;
	lights.clear();

	for(  int row = 0;  row < ih;  row++  ) {
		int x = 0;
		uint16 run = *sp++;
		do {
			x += run & 0x7FFF;
			run = *sp++;
			const int len = run & 0x7FFF;
			if(  !(run & 0x8000)  ) {
				for(  int i = 0;  i < len;  i++  ) {
					const int from_end = upright ? row : sign * (x + i);
					// slope of 1:2; mirrored for the other direction
					const int line = slanted ? 2 * row + (sign > 0 ? iw - 1 - (x + i) : x + i) : row;
					if(  line >= 0  &&  line < line_count  ) {
						ends[line] = max( (int)ends[line], upright ? x + i : from_end );
						first = min( first, line );
						last = max( last, line );
					}
					end = max( end, from_end );
					start = min( start, from_end );
					// the special colours of simutrans, which are bright at night
					const uint16 light = sp[i] - 0x8010;
					if(  tail ? light == 3 : (light == 2  ||  light == 10)  ) {
						lights.push_back( std::make_pair( (sint16)(x + i), (sint16)row ) );
					}
				}
			}
			sp += len;
			x += len;
		} while(  (run = *sp++) != 0  );
	}
	if(  last < first  ) {
		return;
	}

	// painted lamps: up to two groups
	const int near_end = end - max( 2, (end - start) / (upright || tail ? 3 : 7) );
	for(  size_t i = 0;  i < lights.size();  i++  ) {
		const int x = lights[i].first, y = lights[i].second;
		if(  (upright ? y : sign * x) < near_end  ) {
			continue;
		}
		const int group = group_sum[0].count > 0  &&  abs( x - group_sum[0].x / group_sum[0].count ) + abs( y - group_sum[0].y / group_sum[0].count ) > 2 ? 1 : 0;
		group_sum[group].count++;
		group_sum[group].x += x;
		group_sum[group].y += y;
	}
	if(  group_sum[0].count > 0  ) {
		lamps.painted = true;
		for(  int i = 0;  i < 2  &&  group_sum[i].count > 0;  i++  ) {
			lamps.x[i] = ix + group_sum[i].x / group_sum[i].count;
			lamps.y[i] = iy + group_sum[i].y / group_sum[i].count;
			lamps.count++;
		}
		return;
	}

	if(  upright  ) {
		// width of the body; the height of its end is about the same
		int left = 32767, right = -1;
		const PIXVAL *p = display_get_base_image_data( image );
		for(  int row = 0;  row < ih;  row++  ) {
			int x = 0;
			uint16 run = *p++;
			do {
				x += run & 0x7FFF;
				run = *p++;
				const int len = run & 0x7FFF;
				if(  len > 0  &&  !(run & 0x8000)  &&  row > last / 2  ) {
					left = min( left, x );
					right = max( right, x + len - 1 );
				}
				p += len;
				x += len;
			} while(  (run = *p++) != 0  );
		}
		if(  right < left  ) {
			return;
		}
		const int inset = (right - left) / 5;
		lamps.count = 2;
		lamps.x[0] = ix + left + inset;
		lamps.x[1] = ix + right - inset;
		lamps.y[0] = lamps.y[1] = iy + last - (right - left + 1) * 3 / 10;
		return;
	}

	// The end of a slanted vehicle is seen from the ground at the near side to about the middle of all lines at the far side
	static const int near_far[2] = { 25, 50 };
	for(  int i = 0;  i < (slanted ? 2 : 1);  i++  ) {
		int line = last - (last - first) * near_far[i] / 100;
		while(  line > first  &&  ends[line] == none  ) {
			line--;
		}
		if(  ends[line] == none  ) {
			continue;
		}
		// one pixel inside of the body
		const int x = sign * (ends[line] - (slanted ? 2 : 1));
		const int row = slanted ? (line - (sign > 0 ? iw - 1 - x : x)) / 2 : line;
		lamps.x[lamps.count] = ix + x;
		lamps.y[lamps.count] = iy + row;
		lamps.count++;
	}
}


static bool get_vehicle_light(const obj_t *obj, int xpos, int ypos, vehicle_light_t &l)
{
	float length;
	ribi_t::ribi dir;
	switch(  obj->get_typ()  ) {
		case obj_t::road_user:
			l.head = l.tail = true;
			l.rail = false;
			length = 0.2f;
			dir = static_cast<const vehicle_base_t *>( obj )->get_direction();
			break;
		case obj_t::road_vehicle:
		case obj_t::rail_vehicle:
		case obj_t::monorail_vehicle:
		case obj_t::maglev_vehicle:
		case obj_t::narrowgauge_vehicle: {
			const vehicle_t *v = static_cast<const vehicle_t *>( obj );
			l.head = v->is_leading();
			l.tail = v->is_last();
			if(  !l.head  &&  !l.tail  ) {
				return false;
			}
			l.rail = obj->get_typ() != obj_t::road_vehicle;
			length = v->get_desc()->get_length() / 16.0f;
			dir = v->get_direction();
			break;
		}
		default:
			return false;
	}
	if(  obj->get_image() == IMG_EMPTY  ||  !get_direction_vector( dir, l.dx, l.dy )  ) {
		return false;
	}
	int x = xpos, y = ypos;
	obj->add_display_offset( x, y, raster );
	l.image_x = x;
	l.image_y = y;
	x += raster / 2;
	y += (raster * 3) / 4;
	const float half = length * 0.5f / sqrtf( (float)(l.dx * l.dx + l.dy * l.dy) );
	int ex = (int)(raster * half * (l.dx - l.dy) * 0.5f);
	int ey = (int)(raster * half * (l.dx + l.dy) * 0.25f);
	// Many vehicles are shorter than their nominal length: get the ends from the image
	scr_coord_val ix, iy, iw, ih;
	if(  l.dx != l.dy  &&  display_get_current_image_data( obj->get_image(), obj->get_owner_nr(), &ix, &iy, &iw, &ih ) != NULL  ) {
		const bool sideways = l.dx == -l.dy;
		const int extent = max( 1, iw / 2 - (sideways ? 1 : (int)(raster * (l.rail ? 0.045f : 0.035f))) );
		x += ix + iw / 2 - raster / 2;
		const int bottom = y - (raster * 3) / 4 + iy + ih;
		ex = l.dx - l.dy > 0 ? extent : -extent;
		ey = sideways ? 0 : (l.dx + l.dy > 0 ? extent / 2 : -extent / 2);
		y = bottom - (int)(raster * 0.025f) - abs( ey );
	}
	l.front_x = x + ex;
	l.front_y = y + ey;
	l.rear_x = x - ex;
	l.rear_y = y - ey;
	return true;
}


/// true for grounds, which are drawn together with the objects (and so after display_lights())
static bool beams_after_objects(const grund_t *gr)
{
	return gr->get_flag( grund_t::draw_as_obj )  ||  gr->ist_bruecke()  ||  !gr->ist_karten_boden();
}


/**
 * Puts the head lights on one tile: in its diamond (up to one step higher for slopes and ramps) and only the light of
 * vehicles at about the same height. Each pixel gets its light only once in a frame.
 */
static void apply_beams(const grund_t *gr, int xpos, int yypos, const clip_dimension &clip  CLIP_NUM_DEF)
{
	const std::vector<uint8> &beams = beam_map[current_light_map];
	const bool green6 = display_get_green_bits() == 6;
	const int red_shift = green6 ? 11 : 10;
	const int green_max = green6 ? 63 : 31;
	const int step = tile_raster_scale_y( TILE_HEIGHT_STEP, raster );
	const bool raised = gr->get_grund_hang() != slope_t::flat  ||  gr->get_weg_hang() != slope_t::flat;
	const int mid = yypos + (raster * 3) / 4;
	const int top = yypos + raster / 2 - (raised ? 2 * step : 0);
	const int x0 = max( xpos, clip.x ), x1 = min( xpos + raster, clip.xx );
	const int y0 = max( top, clip.y ), y1 = min( yypos + raster, clip.yy );
	const int height = gr->get_hoehe() + 64;
	bool lit = false;
	for(  int y = y0;  y < y1;  y++  ) {
		const size_t row = (size_t)y * canvas_w;
		const int dy = abs( 2 * (y - mid) );
		const int dy_up = abs( 2 * (y - (mid - 2 * step)) );
		for(  int x = x0;  x < x1;  x++  ) {
			const int level = beams[row + x];
			// the same height; from or onto a slope also one level up or down (but not from a bridge onto the ground below)
			const int h = beam_height[row + x];
			if(  level < 3  ||  beam_done[row + x]  ||  abs( (h & 127) - height ) > ((raised  ||  (h & 128)) ? 1 : 0)  ) {
				continue;
			}
			const int dx = abs( 2 * (x - xpos) + 1 - raster );
			const bool inside = dx + dy <= raster  ||  (raised  &&  (dx + dy_up <= raster  ||  (dx <= raster  &&  y < mid  &&  y > mid - 2 * step)));
			if(  !inside  ) {
				continue;
			}
			canvas[row + x] = lit_pixel( canvas[row + x], level, bayer[y & 3][x & 3] * 16, red_shift, green_max, green6 );
			beam_done[row + x] = 1;
			lit = true;
		}
	}
	if(  lit  ) {
		mark_rect_dirty_clip( x0, y0, x1 - 1, y1 - 1  CLIP_NUM_PAR );
	}
}


void visual_fx_t::display_lights(karte_t *welt, scr_coord_val lt_x, scr_coord_val w, sint16 y_min, sint16 y_max  CLIP_NUM_DEF)
{
	clip_dimension clip = display_get_clip_wh( CLIP_NUM_VAR );
	clip.x  = max( clip.x, 0 );
	clip.y  = max( clip.y, 0 );
	clip.xx = min( clip.xx, canvas_w );
	clip.yy = min( clip.yy, canvas_h );
	if(  clip.x >= clip.xx  ||  clip.y >= clip.yy  ) {
		return;
	}
	std::vector<uint8> &map = light_map[current_light_map];
	const std::vector<uint8> &last = light_map[current_light_map ^ 1];
	std::vector<uint8> &beams = beam_map[current_light_map];
	const std::vector<uint8> &last_beams = beam_map[current_light_map ^ 1];
	for(  int y = clip.y;  y < clip.yy;  y++  ) {
		memset( &map[(size_t)y * canvas_w + clip.x], 0, clip.xx - clip.x );
		memset( &beams[(size_t)y * canvas_w + clip.x], 0, clip.xx - clip.x );
		memset( &beam_done[(size_t)y * canvas_w + clip.x], 0, clip.xx - clip.x );
	}

	const viewport_t *viewport = welt->get_viewport();
	const int i_off = viewport->get_world_position().x + viewport->get_viewport_ij_offset().x;
	const int j_off = viewport->get_world_position().y + viewport->get_viewport_ij_offset().y;
	const int dpy_width = display_get_width() / raster + 2;

	for(  int y = y_min - 12;  y < y_max + 12;  y++  ) {
		const int ypos = y * (raster / 4) + viewport->get_y_off();
		for(  int x = -6 - ((y + dpy_width) & 1);  x * (raster / 2) + viewport->get_x_off() < lt_x + w + 3 * raster;  x += 2  ) {
			const int xpos = x * (raster / 2) + viewport->get_x_off();
			if(  xpos + 4 * raster <= lt_x  ) {
				continue;
			}
			const koord k( ((y + x) >> 1) + i_off, ((y - x) >> 1) + j_off );
			const planquadrat_t *plan = welt->access( k );
			if(  plan == NULL  ) {
				continue;
			}
			// the ground and bridges or elevated ways above it
			for(  uint n = 0;  n < plan->get_boden_count();  n++  ) {
				const grund_t *gr = plan->get_boden_bei( n );
				if(  !gr->hat_wege()  ||  gr->ist_tunnel()  ) {
					continue;
				}
				const int yypos = ypos - tile_raster_scale_y( gr->get_hoehe() * TILE_HEIGHT_STEP, raster );
				if(  yypos - 2 * raster >= clip.yy  ||  yypos + 3 * raster <= clip.y  ) {
					continue;
				}
				int lx, ly;
				if(  n == 0  &&  get_street_lamp( gr, lx, ly )  ) {
					add_light( light_stamps[STAMP_LAMP], xpos + lx, yypos + ly, clip );
				}
				for(  uint8 i = 0;  i < gr->get_top();  i++  ) {
					vehicle_light_t l;
					if(  get_vehicle_light( gr->obj_bei( i ), xpos, yypos, l )  &&  l.head  ) {
						const bool sloped = gr->get_grund_hang() != slope_t::flat  ||  gr->get_weg_hang() != slope_t::flat;
						add_light( light_stamps[(l.rail ? STAMP_RAIL : STAMP_ROAD) + (l.dy + 1) * 3 + l.dx + 1], l.front_x, l.front_y, clip,
							max( 0, min( 127, gr->get_hoehe() + 64 ) ) | (sloped ? 128 : 0) );
					}
				}
			}
		}
	}

	// head lights on the ground, which is already drawn (the rest follows in display_lamps())
	for(  int y = y_min - 12;  y < y_max + 12;  y++  ) {
		const int ypos = y * (raster / 4) + viewport->get_y_off();
		for(  int x = -6 - ((y + dpy_width) & 1);  x * (raster / 2) + viewport->get_x_off() < lt_x + w + 3 * raster;  x += 2  ) {
			const int xpos = x * (raster / 2) + viewport->get_x_off();
			if(  xpos + raster <= lt_x  ) {
				continue;
			}
			const grund_t *gr = welt->lookup_kartenboden( koord( ((y + x) >> 1) + i_off, ((y - x) >> 1) + j_off ) );
			if(  gr == NULL  ||  beams_after_objects( gr )  ) {
				continue;
			}
			const int yypos = ypos - tile_raster_scale_y( gr->get_hoehe() * TILE_HEIGHT_STEP, raster );
			if(  yypos - raster >= clip.yy  ||  yypos + raster <= clip.y  ) {
				continue;
			}
			apply_beams( gr, xpos, yypos, clip  CLIP_NUM_PAR );
		}
	}

	const bool green6 = display_get_green_bits() == 6;
	const int red_shift = green6 ? 11 : 10;
	const int green_max = green6 ? 63 : 31;
	const int cell = 16;
	for(  int y = clip.y;  y < clip.yy;  y = (y / cell + 1) * cell  ) {
		const int y_end = min( (y / cell + 1) * cell, clip.yy );
		for(  int x = clip.x;  x < clip.xx;  x = (x / cell + 1) * cell  ) {
			const int x_end = min( (x / cell + 1) * cell, clip.xx );
			bool changed = false;
			for(  int row = y;  row < y_end;  row++  ) {
				const uint8 *m = &map[(size_t)row * canvas_w];
				changed |= memcmp( m + x, &last[(size_t)row * canvas_w + x], x_end - x ) != 0;
				changed |= memcmp( &beams[(size_t)row * canvas_w + x], &last_beams[(size_t)row * canvas_w + x], x_end - x ) != 0;
				PIXVAL *p = canvas + (size_t)row * canvas_w;
				for(  int col = x;  col < x_end;  col++  ) {
					if(  m[col] >= 3  ) {
						p[col] = lit_pixel( p[col], m[col], bayer[row & 3][col & 3] * 16, red_shift, green_max, green6 );
					}
				}
			}
			if(  changed  ) {
				mark_rect_dirty_clip( x, y, x_end - 1, y_end - 1  CLIP_NUM_PAR );
			}
		}
	}
}


/// bright spot with a soft halo
static void display_lamp(int x, int y, uint32 color, int size, float strength, const clip_dimension &clip  CLIP_NUM_DEF, bool only_halo = false)
{
	const int halo = size + max( 1, raster / 40 );
	for(  int dy = -halo;  dy <= halo;  dy++  ) {
		for(  int dx = -halo;  dx <= halo;  dx++  ) {
			const float d = sqrtf( (float)(dx * dx + dy * dy) ) / (halo + 0.5f);
			if(  d < 1.0f  ) {
				blend_pixel( x + dx, y + dy, color, (int)(strength * 16.0f * (1.0f - d)), clip );
			}
		}
	}
	for(  int dy = 0;  dy < size  &&  !only_halo;  dy++  ) {
		for(  int dx = 0;  dx < size;  dx++  ) {
			blend_pixel( x + dx, y + dy, color, (int)(strength * 32.0f), clip );
		}
	}
	mark_rect_dirty_clip( x - halo, y - halo, x + halo, y + halo  CLIP_NUM_PAR );
}


void visual_fx_t::display_lamps(const planquadrat_t *plan, scr_coord_val xpos, scr_coord_val ypos  CLIP_NUM_DEF)
{
	const grund_t *ground = plan->get_kartenboden();
	if(  plan->get_boden_count() == 1  &&  !ground->hat_wege()  &&  !beams_after_objects( ground )  ) {
		return;
	}
	clip_dimension clip = display_get_clip_wh( CLIP_NUM_VAR );
	clip.x  = max( clip.x, 0 );
	clip.y  = max( clip.y, 0 );
	clip.xx = min( clip.xx, canvas_w );
	clip.yy = min( clip.yy, canvas_h );

	const int size = max( 1, (raster + 16) / 64 );
	const uint32 white = spread( get_system_color( 255, 250, 225 ) );

	for(  uint n = 0;  n < plan->get_boden_count();  n++  ) {
		const grund_t *gr = plan->get_boden_bei( n );
		if(  gr->ist_tunnel()  ) {
			continue;
		}
		const int yypos = ypos - tile_raster_scale_y( (gr->get_hoehe() - ground->get_hoehe()) * TILE_HEIGHT_STEP, raster );

		// the head lights on a tile drawn with the objects, now that its slope, bridge or elevated way is drawn
		if(  n > 0  ||  beams_after_objects( gr )  ) {
			apply_beams( gr, xpos, yypos, clip  CLIP_NUM_PAR );
		}
		for(  uint8 i = 0;  i < gr->get_top();  i++  ) {
			vehicle_light_t l;
			if(  !get_vehicle_light( gr->obj_bei( i ), xpos, yypos, l )  ) {
				continue;
			}
			// lamps on the other side of the vehicle are hidden
			const int towards = l.dx + l.dy;
			const bool show_head = l.head  &&  towards >= 0;
			const bool show_tail = l.tail  &&  towards <= 0;
			const float scale = (float)raster / get_base_tile_raster_width();
			for(  int is_tail = 0;  is_tail < 2;  is_tail++  ) {
				if(  !(is_tail ? show_tail : show_head)  ) {
					continue;
				}
				const int sign = is_tail ? -1 : 1;
				lamp_places_t lamps;
				find_lamps( gr->obj_bei( i )->get_image(), sign * (l.dx - l.dy), sign * towards, is_tail, lamps );
				const uint32 color = is_tail ? spread( get_system_color( 255, 40, 25 ) ) : white;
				for(  int j = 0;  j < lamps.count;  j++  ) {
					const int x = l.image_x + (int)floorf( (lamps.x[j] + 0.5f) * scale ) - size / 2;
					const int y = l.image_y + (int)floorf( (lamps.y[j] + 0.5f) * scale ) - size / 2;
					display_lamp( x, y, color, size, lamp_level * (lamps.painted && is_tail ? 0.6f : is_tail ? 0.9f : 1.0f), clip  CLIP_NUM_PAR, lamps.painted );
				}
			}
		}
	}

	int lx, ly;
	if(  raster >= 32  &&  get_street_lamp( ground, lx, ly )  ) {
		const int x = xpos + lx, y = ypos + ly;
		const int height = (int)(raster * 0.24f);
		const uint32 post = lit_color( 90, 92, 98 );
		for(  int i = 0;  i < height;  i++  ) {
			blend_pixel( x, y - i, post, (int)(lamp_level * 26.0f), clip );
		}
		display_lamp( x, y - height, spread( get_system_color( 255, 226, 160 ) ), size, lamp_level, clip  CLIP_NUM_PAR );
	}
}


// ---------------------------------------------------------------- fireworks

struct firework_site_t {
	int x, y; // on the ground, screen coordinates
	uint32 seed;
	int launchers;
};
static std::vector<firework_site_t> firework_sites;

static const uint32 FIREWORK_RISE = 1100, FIREWORK_BURN = 2300, FIREWORK_PERIOD = 1700; // ms


/**
 * Draws all shells, which are in the air. Like everything else they depend only on the time.
 * @param mirror draw the reflections on the water instead
 */
static void display_fireworks(bool mirror, const clip_dimension &clip  CLIP_NUM_DEF)
{
	static const uint8 colors[8][3] = { {255,90,70}, {255,200,80}, {110,255,130}, {100,170,255}, {225,120,255}, {255,140,200}, {255,245,215}, {90,240,240} };
	const int size = max( 1, (raster + 32) / 48 );
	std::vector<PIXVAL> *result = mirror ? &mirrored[current_mirrored] : NULL;

	for(  uint i = 0;  i < firework_sites.size();  i++  ) {
		const firework_site_t &site = firework_sites[i];
		for(  int launcher = 0;  launcher < site.launchers;  launcher++  ) {
			const uint32 launcher_seed = hash_int( site.seed + launcher * 7919 );
			const uint32 time = particle_time + (launcher_seed & 0xFFFF);
			for(  uint32 back = 0;  back <= (FIREWORK_RISE + FIREWORK_BURN) / FIREWORK_PERIOD;  back++  ) {
				const uint32 shot = time / FIREWORK_PERIOD;
				if(  back > shot  ) {
					continue;
				}
				const uint32 age = time % FIREWORK_PERIOD + back * FIREWORK_PERIOD;
				const uint32 h1 = hash_int( launcher_seed + (shot - back) * 31 );
				const uint32 h2 = hash_int( h1 + 1 );
				if(  age >= FIREWORK_RISE + FIREWORK_BURN  ||  (h1 & 7) == 0  ) {
					continue; // short breaks now and then
				}
				const float radius = raster * (1.2f + ((h1 >> 8) & 0xFF) / 255.0f * 0.9f);
				const float height = raster * (3.0f + ((h1 >> 16) & 0xFF) / 255.0f * 1.5f);
				const int cx = site.x + (int)(raster * ((h2 & 0xFF) / 255.0f - 0.5f) * 5.0f);
				const int ground = site.y + (int)(raster * (((h2 >> 8) & 0xFF) / 255.0f - 0.5f) * 1.5f);
				if(  cx + 2 * radius < clip.x  ||  cx - 2 * radius >= clip.xx
					||  (mirror ? ground >= clip.yy  ||  ground + height + 2 * radius < clip.y : ground < clip.y  ||  ground - height - 2 * radius >= clip.yy)  ) {
					continue;
				}

				int x_min = 32000, x_max = -32000, y_min = 32000, y_max = -32000;
				// dx, dy: position relative to the ground, dy is the height
				const auto spark = [&](float dx, float dy, uint32 color, int alpha, int s) {
					const int x = cx + (int)dx;
					const int y = mirror ? ground + (int)dy : ground - (int)dy;
					for(  int py = y;  py < y + s;  py++  ) {
						for(  int px = x;  px < x + s;  px++  ) {
							if(  !mirror  ) {
								blend_pixel( px, py, color, alpha, clip );
							}
							else if(  px >= clip.x  &&  px < clip.xx  &&  py >= clip.y  &&  py < clip.yy  ) {
								const size_t pos = (size_t)py * canvas_w + px;
								const int a = (alpha * (surface[pos] & 0x7F)) >> 5;
								if(  a > 0  ) {
									blend_pixel( px, py, color, a, clip );
									(*result)[pos] = canvas[pos] != 0 ? canvas[pos] : 1;
								}
							}
						}
					}
					x_min = min( x_min, x );
					x_max = max( x_max, x + s );
					y_min = min( y_min, y );
					y_max = max( y_max, y + s );
				};

				if(  age < FIREWORK_RISE  ) {
					const uint32 color = spread( get_system_color( 255, 214, 150 ) );
					for(  int k = 0;  k < 9;  k++  ) {
						const float t = age / (float)FIREWORK_RISE - k * 0.014f;
						if(  t > 0.0f  ) {
							spark( sinf( t * 9.0f + h1 ) * raster * 0.015f, height * (1.0f - (1.0f - t) * (1.0f - t)), color, 30 - 3 * k, k < 2 ? size : 1 );
						}
					}
				}
				else {
					const float t = (age - FIREWORK_RISE) / (float)FIREWORK_BURN;
					const int type = (h2 >> 16) & 3; // sphere, two colours, willow, ring
					const bool willow = type == 2, ring = type == 3;
					const uint8 *c1 = willow ? colors[1] : colors[(h2 >> 18) & 7];
					const uint8 *c2 = type == 1 ? colors[(h2 >> 21) & 7] : c1;
					const int count = ring ? 48 : 130;
					const float tilt = (((h2 >> 24) & 0xFF) / 255.0f - 0.5f) * 2.0f;
					// all sparks are white at the beginning
					const float white = 1.0f - ramp( t, 0.0f, 0.12f );
					uint32 c[2];
					for(  int j = 0;  j < 2;  j++  ) {
						const uint8 *col = j ? c2 : c1;
						c[j] = spread( get_system_color( (uint)(col[0] + (255 - col[0]) * white), (uint)(col[1] + (255 - col[1]) * white), (uint)(col[2] + (255 - col[2]) * white) ) );
					}
					if(  t < 0.06f  ) {
						// flash
						const int s = max( 2, raster / 10 );
						spark( -s * 0.5f, height + s * 0.5f, c[0], 28, s );
					}
					for(  int n = 0;  n < count;  n++  ) {
						const uint32 hs = hash_int( h1 + n * 131 );
						float dx, dy;
						const float angle = n * 2.399963f; // golden angle
						if(  ring  ) {
							const float phi = n * (float)(2.0 * M_PI) / count;
							dx = cosf( phi );
							dy = sinf( phi ) * (0.35f + 0.3f * fabsf( tilt )) + dx * tilt * 0.4f;
						}
						else {
							const float z = 1.0f - 2.0f * (n + 0.5f) / count;
							const float q = sqrtf( 1.0f - z * z );
							dx = q * cosf( angle );
							dy = z;
						}
						const bool inner = type == 1  &&  (n & 1);
						const float speed = radius * (inner ? 0.55f : 1.0f) * (0.93f + (hs & 0xFF) / 255.0f * 0.14f);
						for(  int k = 0;  k < (willow ? 12 : 8);  k++  ) {
							const float tt = t - k * (willow ? 0.022f : 0.012f);
							if(  tt <= 0.0f  ) {
								break;
							}
							const float spread_out = 1.0f - expf( -4.5f * tt );
							const float fall = raster * (willow ? 1.0f : 0.42f) * tt * tt;
							float fade = 1.0f - ramp( tt, willow ? 0.55f : 0.4f, 1.0f );
							if(  tt > 0.55f  &&  ((hs >> 8) + particle_time / 70) % 3 == 0  ) {
								fade *= 0.35f; // twinkle
							}
							spark( dx * speed * spread_out, height + dy * speed * spread_out - fall, c[inner], (int)(fade * (k == 0 ? 32.0f : (willow ? 24.0f - 1.7f * k : 23.0f - 2.6f * k))), k < 3 ? size : max( 1, size - 1 ) );
							if(  k == 0  ) {
								// halo
								const int o = max( 1, size - 1 );
								spark( dx * speed * spread_out - o, height + dy * speed * spread_out - fall + o, c[inner], (int)(fade * 9.0f), size + 2 * o );
							}
						}
					}
				}
				if(  !mirror  &&  x_min <= x_max  ) {
					mark_rect_dirty_clip( x_min, y_min, x_max, y_max  CLIP_NUM_PAR );
				}
			}
		}
	}
}


// ---------------------------------------------------------------- reflections of everything

void visual_fx_t::display_reflections(karte_t *welt, scr_coord_val lt_x, scr_coord_val w, sint16 y_min, sint16 y_max  CLIP_NUM_DEF)
{
	clip_dimension clip = display_get_clip_wh( CLIP_NUM_VAR );
	clip.x  = max( clip.x, 0 );
	clip.y  = max( clip.y, 0 );
	clip.xx = min( clip.xx, canvas_w );
	clip.yy = min( clip.yy, canvas_h );
	if(  clip.x >= clip.xx  ||  clip.y >= clip.yy  ) {
		return;
	}
	std::vector<PIXVAL> &result = mirrored[current_mirrored];
	const std::vector<PIXVAL> &last = mirrored[current_mirrored ^ 1];
	for(  int y = clip.y;  y < clip.yy;  y++  ) {
		memset( &surface[(size_t)y * canvas_w + clip.x], 0, clip.xx - clip.x );
		memset( &result[(size_t)y * canvas_w + clip.x], 0, (clip.xx - clip.x) * sizeof(PIXVAL) );
	}

	const viewport_t *viewport = welt->get_viewport();
	const int i_off = viewport->get_world_position().x + viewport->get_viewport_ij_offset().x;
	const int j_off = viewport->get_world_position().y + viewport->get_viewport_ij_offset().y;
	const int dpy_width = display_get_width() / raster + 2;
	const koord cursor_pos = welt->get_zeiger() ? welt->get_zeiger()->get_pos().get_2d() : koord(-1000, -1000);
	bool found = false;

	// first find out where is water, then draw all objects there
	for(  int pass = 0;  pass < 2;  pass++  ) {
		for(  int y = y_min - 10;  y < y_max + 8;  y++  ) {
			const int ypos = y * (raster / 4) + viewport->get_y_off();
			for(  int x = -4 - ((y + dpy_width) & 1);  x * (raster / 2) + viewport->get_x_off() < lt_x + w + raster;  x += 2  ) {
				const int xpos = x * (raster / 2) + viewport->get_x_off();
				if(  xpos + 2 * raster <= lt_x  ) {
					continue;
				}
				const koord k( ((y + x) >> 1) + i_off, ((y - x) >> 1) + j_off );
				const grund_t *gr = welt->lookup_kartenboden( k );
				if(  gr == NULL  ) {
					continue;
				}
				const int yypos = ypos - tile_raster_scale_y( gr->get_hoehe() * TILE_HEIGHT_STEP, raster );
				if(  yypos - 2 * raster >= clip.yy  ||  yypos + 4 * raster <= clip.y  ) {
					continue;
				}

				if(  pass == 0  ) {
					const uint8 s = get_surface( gr );
					// something in front may hide the water
					if(  s  ||  found  ) {
						fill_surface( xpos, yypos, gr->get_grund_hang() == slope_t::flat ? 0 : tile_raster_scale_y( 2 * TILE_HEIGHT_STEP, raster ), s, clip );
					}
					found |= s != 0;
					continue;
				}

				if(  gr->get_top() == 0  ||  (env_t::hide_under_cursor  &&  shortest_distance( k, cursor_pos ) <= env_t::cursor_hide_range)  ) {
					continue;
				}
				// is there anything to be mirrored in?
				static const sint8 below[7][2] = { {0,0}, {1,0}, {0,1}, {1,1}, {2,1}, {1,2}, {2,2} };
				bool near_surface = false;
				int depth = 0;
				for(  uint i = 0;  i < lengthof(below)  &&  !near_surface;  i++  ) {
					const grund_t *other = welt->lookup_kartenboden( k + koord( below[i][0], below[i][1] ) );
					if(  other  &&  get_surface( other ) != 0  &&  other->get_hoehe() <= gr->get_hoehe() + 1  ) {
						// beaches start below the water level
						near_surface = true;
						depth = tile_raster_scale_y( max( 0, gr->get_hoehe() - other->get_hoehe() ) * TILE_HEIGHT_STEP, raster );
					}
				}
				if(  !near_surface  ) {
					continue;
				}
				for(  uint8 i = 0;  i < gr->get_top();  i++  ) {
					const obj_t *obj = gr->obj_bei( i );
					bool building = false, upright = false;
					switch(  obj->get_typ()  ) {
						case obj_t::gebaeude:
							building = true;
							break;
						case obj_t::baum:
						case obj_t::signal:
						case obj_t::roadsign:
						case obj_t::pedestrian:
							upright = true;
							break;
						case obj_t::road_user:
						case obj_t::road_vehicle:
						case obj_t::rail_vehicle:
						case obj_t::water_vehicle:
							break;
						default:
							continue;
					}
					if(  (upright  &&  obj->get_typ() == obj_t::baum  &&  env_t::hide_trees)  ||  (building  &&  env_t::hide_buildings == env_t::ALL_HIDDEN_BUILDING)  ) {
						continue;
					}
					image_id img[MAX_LAYERS];
					int layers = 0;
					image_id image = obj->get_image();
					while(  image != IMG_EMPTY  &&  layers < MAX_LAYERS  ) {
						img[layers++] = image;
						if(  !building  ) {
							break;
						}
						image = obj->get_image( layers );
					}
					if(  layers > 0  ) {
						scr_coord_val ox = xpos, oy = yypos;
						obj->add_display_offset( ox, oy, raster );
						mirror_image( img, layers, obj->get_owner_nr(), upright, ox, oy, depth, clip );
					}
				}
			}
		}

		if(  pass == 0  ) {
			if(  !found  ) {
				break;
			}
			if(  wetness > 0  ) {
				// Roads get darker and have puddles, which are fixed to the map.
				const int wx = raster / 2 * (i_off - j_off) - viewport->get_x_off();
				const int wy = raster / 4 * (i_off + j_off) - viewport->get_y_off();
				for(  int y = clip.y;  y < clip.yy;  y++  ) {
					uint8 *s = &surface[(size_t)y * canvas_w];
					PIXVAL *p = canvas + (size_t)y * canvas_w;
					const uint8 *noise = &noise_map[(((y + wy) * 64 / raster) & (NOISE_SIZE-1)) * NOISE_SIZE];
					for(  int x = clip.x;  x < clip.xx;  x++  ) {
						if(  s[x] == SURFACE_ROAD  ) {
							const int n = noise[((x + wx) * 32 / raster) & (NOISE_SIZE-1)];
							const int puddle = max( 0, min( 8, (n - 128) / 3 ) );
							const int dark = wetness;
							const int sky = (puddle * wetness) >> 4;
							p[x] = unspread( (((spread( p[x] ) * (32 - dark) + spread_half) >> 5 & spread_mask) * (32 - sky) + wet_color * sky + spread_half) >> 5 );
							s[x] = (uint8)(((6 + puddle) * wetness) >> 3);
						}
					}
				}
			}
		}
	}

	if(  found  &&  fireworks_on  ) {
		display_fireworks( true, clip  CLIP_NUM_PAR );
	}

	const int cell = 16;
	for(  int y = clip.y;  y < clip.yy;  y = (y / cell + 1) * cell  ) {
		const int y_end = min( (y / cell + 1) * cell, clip.yy );
		for(  int x = clip.x;  x < clip.xx;  x = (x / cell + 1) * cell  ) {
			const int x_end = min( (x / cell + 1) * cell, clip.xx );
			for(  int row = y;  row < y_end;  row++  ) {
				const size_t pos = (size_t)row * canvas_w + x;
				if(  memcmp( &result[pos], &last[pos], (x_end - x) * sizeof(PIXVAL) ) != 0  ) {
					mark_rect_dirty_clip( x, y, x_end - 1, y_end - 1  CLIP_NUM_PAR );
					break;
				}
			}
		}
	}
}


// ---------------------------------------------------------------- picture styles

static std::vector<PIXVAL> style_map;
static int style_map_type = -1;


static void build_style_map(int style)
{
	style_map.resize( 65536 );
	const bool green6 = display_get_green_bits() == 6;
	for(  uint32 i = 0;  i < 65536;  i++  ) {
		float r = ((green6 ? i >> 11 : i >> 10) & 0x1F) / 31.0f;
		float g = green6 ? ((i >> 5) & 0x3F) / 63.0f : ((i >> 5) & 0x1F) / 31.0f;
		float b = (i & 0x1F) / 31.0f;
		const float grey = 0.3f * r + 0.59f * g + 0.11f * b;
		float saturation = 1.0f, contrast = 0.0f;
		switch(  style  ) {
			case visual_fx_t::STYLE_VIVID:     saturation = 1.3f;  contrast = 0.35f; break;
			case visual_fx_t::STYLE_FILM:      saturation = 0.78f; contrast = 0.3f;  break;
			case visual_fx_t::STYLE_MINIATURE: saturation = 1.4f;  contrast = 0.3f;  break;
			case visual_fx_t::STYLE_SEPIA:     saturation = 0.0f;  contrast = 0.2f;  break;
		}
		float c[3] = { grey + (r - grey) * saturation, grey + (g - grey) * saturation, grey + (b - grey) * saturation };
		for(  int j = 0;  j < 3;  j++  ) {
			const float v = fminf( 1.0f, fmaxf( 0.0f, c[j] ) );
			c[j] = v + (v * v * (3.0f - 2.0f * v) - v) * contrast;
		}
		if(  style == visual_fx_t::STYLE_FILM  ) {
			// faded blacks, bluish shadows and warm highlights
			c[0] = 0.050f + c[0] * 0.95f;
			c[1] = 0.055f + c[1] * 0.90f;
			c[2] = 0.095f + c[2] * 0.78f;
		}
		else if(  style == visual_fx_t::STYLE_SEPIA  ) {
			c[0] = 0.07f + c[0] * 0.93f;
			c[1] = 0.05f + c[1] * 0.80f;
			c[2] = 0.03f + c[2] * 0.60f;
		}
		const int red   = max( 0, min( 31, (int)(c[0] * 31.0f + 0.5f) ) );
		const int green = green6 ? max( 0, min( 63, (int)(c[1] * 63.0f + 0.5f) ) ) : max( 0, min( 31, (int)(c[1] * 31.0f + 0.5f) ) );
		const int blue  = max( 0, min( 31, (int)(c[2] * 31.0f + 0.5f) ) );
		style_map[i] = (PIXVAL)((red << (green6 ? 11 : 10)) | (green << 5) | blue);
	}
	style_map_type = style;
}


/// Blurs a horizontal stripe with the same radius everywhere
static void blur_stripe(const PIXVAL *source, int source_y, int source_h, int x0, int x1, int y0, int y1, int radius)
{
	const int w = x1 - x0;
	const int size = 2 * radius + 1;
	const bool green6 = display_get_green_bits() == 6;
	const int red_shift = green6 ? 11 : 10;
	const int green_mask = green6 ? 0x3F : 0x1F;
	const uint32 factor = 65536 / (size * size) + 1;
	const int rows = y1 - y0 + 2 * radius;

	// horizontal sums of all rows needed, one plane for each colour
	static std::vector<uint16> sums;
	static std::vector<uint32> total;
	sums.resize( (size_t)rows * w * 3 );
	total.assign( w * 3, 0 );
	for(  int row = 0;  row < rows;  row++  ) {
		const int y = max( source_y, min( source_y + source_h - 1, y0 - radius + row ) );
		const PIXVAL *src = source + (size_t)(y - source_y) * w;
		uint16 *out = &sums[(size_t)row * w * 3];
		uint32 r = 0, g = 0, b = 0;
#define ADD_PIXEL(op, pos) { const PIXVAL c = src[ max( 0, min( w - 1, pos ) ) ]; r op (c >> red_shift) & 0x1F; g op (c >> 5) & green_mask; b op c & 0x1F; }
		for(  int i = -radius;  i < radius;  i++  ) {
			ADD_PIXEL( +=, i );
		}
		for(  int x = 0;  x < w;  x++  ) {
			ADD_PIXEL( +=, x + radius );
			out[x] = r;
			out[x + w] = g;
			out[x + 2 * w] = b;
			ADD_PIXEL( -=, x - radius );
		}
#undef ADD_PIXEL
	}

	for(  int row = 0;  row < size - 1;  row++  ) {
		const uint16 *in = &sums[(size_t)row * w * 3];
		for(  int i = 0;  i < 3 * w;  i++  ) {
			total[i] += in[i];
		}
	}
	for(  int y = y0;  y < y1;  y++  ) {
		const uint16 *in = &sums[(size_t)(y - y0 + size - 1) * w * 3];
		const uint16 *old = &sums[(size_t)(y - y0) * w * 3];
		uint32 *t = &total[0];
		for(  int i = 0;  i < 3 * w;  i++  ) {
			t[i] += in[i];
		}
		PIXVAL *dest = canvas + (size_t)y * canvas_w + x0;
		for(  int x = 0;  x < w;  x++  ) {
			dest[x] = (PIXVAL)( (((t[x] * factor) >> 16) << red_shift) | (((t[x + w] * factor) >> 16) << 5) | ((t[x + 2 * w] * factor) >> 16) );
		}
		for(  int i = 0;  i < 3 * w;  i++  ) {
			t[i] -= old[i];
		}
	}
}


static void display_style()
{
	clip_dimension clip = display_get_clip_wh();
	clip.x  = max( clip.x, 0 );
	clip.y  = max( clip.y, 0 );
	clip.xx = min( clip.xx, canvas_w );
	clip.yy = min( clip.yy, canvas_h );
	const int w = clip.xx - clip.x, h = clip.yy - clip.y;
	if(  w <= 0  ||  h <= 0  ) {
		return;
	}
	const int style = visual_fx_t::picture_style;
	if(  style_map_type != style  ) {
		build_style_map( style );
	}
	const PIXVAL *map = &style_map[0];

	if(  style == visual_fx_t::STYLE_FILM  ||  style == visual_fx_t::STYLE_SEPIA  ) {
		// darker corners
		static const uint8 bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
		std::vector<int> dark_x( w );
		for(  int x = 0;  x < w;  x++  ) {
			const float d = (2.0f * x - w) / w;
			dark_x[x] = (int)(d * d * 100.0f);
		}
		for(  int y = 0;  y < h;  y++  ) {
			const float d = (2.0f * y - h) / h;
			const int dark_y = (int)(d * d * 100.0f) - 60;
			PIXVAL *p = canvas + (size_t)(clip.y + y) * canvas_w + clip.x;
			for(  int x = 0;  x < w;  x++  ) {
				const int dark = (dark_x[x] + dark_y + bayer[y & 3][x & 3]) >> 4;
				p[x] = map[p[x]];
				if(  dark > 0  ) {
					p[x] = unspread( (spread( p[x] ) * (32 - dark) + spread_half) >> 5 );
				}
			}
		}
		return;
	}

	for(  int y = clip.y;  y < clip.yy;  y++  ) {
		PIXVAL *p = canvas + (size_t)y * canvas_w + clip.x;
		for(  int x = 0;  x < w;  x++  ) {
			p[x] = map[p[x]];
		}
	}

	if(  style == visual_fx_t::STYLE_MINIATURE  ) {
		// Only the middle is sharp. Since the blur spreads every change, search for the changes here.
		static std::vector<PIXVAL> source, last;
		static int last_w = 0, last_h = 0;
		if(  last_w != w  ||  last_h != h  ) {
			last.assign( (size_t)w * h, 0 );
			last_w = w;
			last_h = h;
		}
		const int max_radius = max( 2, min( 7, h / 130 ) );
		const int blurred = (h * 36) / 100;
		const int stripe = blurred / max_radius;
		const int part_h = stripe * max_radius + max_radius + 1;
		for(  int part = 0;  part < 2;  part++  ) {
			const int part_y = part == 0 ? clip.y : clip.yy - part_h;
			source.resize( (size_t)part_h * w );
			for(  int y = 0;  y < part_h;  y++  ) {
				memcpy( &source[(size_t)y * w], canvas + (size_t)(part_y + y) * canvas_w + clip.x, w * sizeof(PIXVAL) );
			}
			for(  int i = 0;  i < max_radius;  i++  ) {
				const int y0 = part == 0 ? clip.y + i * stripe : clip.yy - (i + 1) * stripe;
				blur_stripe( &source[0], part_y, part_h, clip.x, clip.xx, y0, y0 + stripe, max_radius - i );
			}
			for(  int y = part_y;  y < part_y + part_h;  y += 16  ) {
				const int y_end = min( y + 16, part_y + part_h );
				for(  int x = 0;  x < w;  x += 32  ) {
					const int len = min( 32, w - x );
					bool changed = false;
					for(  int row = y;  row < y_end;  row++  ) {
						const PIXVAL *now = canvas + (size_t)row * canvas_w + clip.x + x;
						PIXVAL *old = &last[(size_t)(row - clip.y) * w + x];
						if(  memcmp( now, old, len * sizeof(PIXVAL) ) != 0  ) {
							memcpy( old, now, len * sizeof(PIXVAL) );
							changed = true;
						}
					}
					if(  changed  ) {
						mark_rect_dirty_clip( clip.x + x, y, clip.x + x + len - 1, y_end - 1  CLIP_NUM_DEFAULT );
					}
				}
			}
		}
	}
}


// ---------------------------------------------------------------- setup

/// Rain falls about a quarter of the time, for one or two minutes. @returns 0..1
static float get_rain(uint32 ticks)
{
	static const uint32 PERIOD = 60000;
	const uint32 n = ticks / PERIOD;
	const float t = (ticks % PERIOD) / (float)PERIOD;
	const float a = (hash_int( n + 4711 ) & 0xFFFF) / 65535.0f;
	const float b = (hash_int( n + 4712 ) & 0xFFFF) / 65535.0f;
	return ramp( a + (b - a) * t, 0.62f, 0.75f );
}


// effects, which were part of the last picture
static int last_effects = 0;

bool visual_fx_t::begin_frame(karte_t *welt)
{
	shadows_on = false;
	water_on = false;
	overlay_on = false;
	glow_on = false;
	reflections_on = false;
	style_on = false;
	lights_on = false;
	fireworks_on = false;
	if(  !(time_tint  ||  shadows  ||  water_sparkle  ||  night_glow  ||  cloud_shadows  ||  morning_mist  ||  particles
		||  reflections  ||  light_shafts  ||  lights  ||  fireworks != FIREWORKS_OFF  ||  rain != RAIN_OFF  ||  picture_style != STYLE_NONE)  ||  grund_t::underground_mode != grund_t::ugm_none  ) {
		if(  last_effects  ) {
			last_effects = 0;
			mark_screen_dirty();
		}
		return false;
	}

	// When days are very short, avoid recolouring all images too often
	static int day_step = -1;
	static uint32 last_change = 0;
	static sint32 last_fixed_hour = -1;
	const int new_step = get_day_step( welt );
	const uint32 now = dr_time();
	if(  new_step != day_step  &&  (day_step < 0  ||  now - last_change >= 250  ||  fixed_hour != last_fixed_hour  ||  film_hour >= 0.0f)  ) {
		day_step = new_step;
		last_change = now;
		last_fixed_hour = fixed_hour;
	}
	const float hour = day_step >= FIRST_FILM_STEP ? (day_step - FIRST_FILM_STEP) / (float)FILM_STEPS_PER_HOUR : day_step * (24.0f / STEPS_PER_DAY);
	const light_key_t light = get_light( hour );

	if(  time_tint  ) {
		const float dim = powf( 0.75f, env_t::daynight_level );
		display_set_light( (int)(light.r * dim * 256.0f), (int)(light.g * dim * 256.0f), (int)(light.b * dim * 256.0f), (int)(fmaxf( light.lamps, env_t::daynight_level * 0.25f ) * 256.0f) );
	}

	canvas = display_get_framebuffer();
	// lines may be longer than the visible width; all drawing is limited by the clip rectangle
	canvas_w = display_get_framebuffer_pitch();
	canvas_h = display_get_height();
	raster = get_tile_raster_width();
	spread_mask = display_get_green_bits() == 6 ? 0x07E0F81F : 0x03E07C1F;
	spread_half = display_get_green_bits() == 6 ? 16 * 0x00200801 : 16 * 0x00200401;

	// rain
	const uint32 ticks = welt->get_ticks();
	rain_level = 0.0f;
	wetness = 0;
	if(  rain == RAIN_ALWAYS  ) {
		rain_level = 1.0f;
		wetness = 8;
	}
	else if(  rain == RAIN_SOMETIMES  ) {
		rain_level = get_rain( ticks );
		// drying takes some time
		wetness = (int)(8.0f * fmaxf( rain_level, fmaxf( get_rain( ticks - 15000 ) * 0.9f, get_rain( ticks - 30000 ) * 0.5f ) ) + 0.5f);
		if(  welt->get_season() == 2  ) {
			// no rain in winter
			rain_level = 0.0f;
			wetness = 0;
		}
	}
	if(  (rain_level > 0.0f  ||  wetness > 0  ||  light_shafts)  &&  !noise_ready  ) {
		build_noise();
	}
	const float overcast = (int)(rain_level * 8.0f + 0.5f) / 8.0f;

	// the sun shines from 6:00 to 20:00
	const float sun_progress = (hour - 6.0f) / 14.0f;
	const float daylight = fminf( ramp( hour, 6.5f, 8.0f ), 1.0f - ramp( hour, 18.75f, 19.75f ) );

	sun_opacity = (int)(shadow_strength * daylight * (1.0f - 0.75f * overcast) * 0.32f + 0.5f);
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
		// Each new frame redraws every water tile on the screen. Thus the glints follow the real time, not the faster
		// game time, and change less often when zoomed out (many tiles, tiny glints). Films use the game time.
		const uint32 frame_ms = WATER_FRAME_MS * (uint32)clamp( 64 / max( raster, 1 ), 1, 4 );
		const uint32 now_ms = film_hour >= 0.0f ? welt->get_ticks() : dr_time();
		const int frame = welt->is_fast_forward() ? water_frame : (int)((now_ms / frame_ms) % WATER_FRAMES);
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
		glint_brightness = (int)fminf( 32.0f, (22 * day + 32 * dusk + 13 * night) * (1.0f - 0.7f * overcast) );
		water_on = true;
	}

	light_r = light_g = light_b = 1.0f;
	const bool dark_nights = time_tint  ||  (env_t::night_shift  &&  fixed_hour < 0);
	if(  dark_nights  ) {
		light_r = light.r;
		light_g = light.g;
		light_b = light.b;
	}
	const float night = dark_nights ? light.lamps : 0.0f;

	// clouds and mist
	cloud_level = cloud_shadows ? 1.0f - fminf( 1.0f, 2.0f * light.lamps ) : 0.0f;
	mist_level = morning_mist ? fminf( ramp( hour, 4.0f, 5.5f ), 1.0f - ramp( hour, 7.5f, 9.5f ) ) : 0.0f;
	const bool morning = hour < 12.0f;
	beam_level = !light_shafts ? 0.0f : (1.0f - overcast) * (morning ? fminf( ramp( hour, 6.0f, 7.0f ), 1.0f - ramp( hour, 8.5f, 10.0f ) ) : fminf( ramp( hour, 15.5f, 17.0f ), 1.0f - ramp( hour, 18.75f, 19.75f ) ));
	if(  raster < 8  ) {
		cloud_level = mist_level = beam_level = 0.0f;
	}
	if(  cloud_level > 0.0f  ||  mist_level > 0.0f  ||  beam_level > 0.0f  ||  rain_level > 0.0f  ) {
		if(  !noise_ready  ) {
			build_noise();
		}
		// The noise repeats after 64 tiles. Move in small steps to update the screen less often.
		const float t = (float)((ticks / 64) % 40960) / 40960.0f * 64.0f;
		cloud_x = -4.0f * t * 2.0f;
		cloud_y = -4.0f * t;
		mist_x = 3.0f * t;
		mist_y = -2.0f * t;
		beam_shift = t;
		beam_color = morning ? spread( get_system_color( 255, 240, 205 ) ) : spread( get_system_color( 255, 208, 140 ) );
		mist_color = spread( get_system_color( (uint)fminf( 255.0f, 235 * light_r ), (uint)fminf( 255.0f, 240 * light_g ), (uint)fminf( 255.0f, 248 * light_b ) ) );
		nodes_w = (canvas_w - 1) / NODE + 2;
		nodes_h = (canvas_h - 1) / NODE + 2;
		const size_t nodes = (size_t)nodes_w * nodes_h;
		if(  cloud_node[0].size() != nodes  ) {
			for(  int i = 0;  i < 2;  i++  ) {
				cloud_node[i].assign( nodes, 0 );
				mist_node[i].assign( nodes, 0 );
				beam_node[i].assign( nodes, 0 );
			}
		}
		current_node ^= 1;
	}

	// particles
	particle_type = PARTICLE_NONE;
	if(  particles  &&  raster >= 24  ) {
		static const particle_t by_season[4] = { PARTICLE_FIREFLY, PARTICLE_LEAF, PARTICLE_SNOW, PARTICLE_PETAL };
		particle_type = by_season[welt->get_season() & 3];
		if(  particle_type == PARTICLE_FIREFLY  &&  night < 0.6f  ) {
			particle_type = PARTICLE_NONE;
		}
		if(  rain_level > 0.0f  ) {
			// nothing flies in the rain
			particle_type = PARTICLE_NONE;
		}
	}
	particle_time = ticks;
	if(  mist_level > 0.0f  ||  particle_type == PARTICLE_FIREFLY  ) {
		update_damp( welt );
	}
	overlay_on = cloud_level > 0.0f  ||  mist_level > 0.0f  ||  beam_level > 0.0f  ||  rain_level > 0.0f  ||  particle_type != PARTICLE_NONE;

	// reflections
	reflections_on = (reflections  ||  wetness > 0)  &&  raster >= 16;
	if(  reflections_on  ) {
		const size_t pixels = (size_t)canvas_w * canvas_h;
		if(  surface.size() != pixels  ) {
			surface.assign( pixels, 0 );
			mirrored[0].assign( pixels, 0 );
			mirrored[1].assign( pixels, 0 );
		}
		current_mirrored ^= 1;
		mirror_phase = (int)((ticks / 180) & 15);
		wet_color = lit_color( 150, 165, 185 );
	}

	// lights of vehicles and streets
	lights_on = lights  &&  night > 0.0f  &&  raster >= 16;
	if(  lights_on  ) {
		lamp_level = night;
		if(  light_stamp_raster != raster  ) {
			build_light_stamps();
		}
		const size_t pixels = (size_t)canvas_w * canvas_h;
		if(  light_map[0].size() != pixels  ) {
			light_map[0].assign( pixels, 0 );
			light_map[1].assign( pixels, 0 );
			beam_map[0].assign( pixels, 0 );
			beam_map[1].assign( pixels, 0 );
			beam_height.assign( pixels, 0 );
			beam_done.assign( pixels, 0 );
		}
		current_light_map ^= 1;
		// full light nearly restores the colours of the day, but warmer
		static const float lamp_color[3] = { 1.05f, 0.88f, 0.62f };
		const float dark[3] = { light_r, light_g, light_b };
		for(  int i = 0;  i < 3;  i++  ) {
			light_factor[i] = (int)(256.0f * lamp_level * fmaxf( 0.0f, lamp_color[i] * 0.95f / dark[i] - 1.0f ));
			light_base[i] = (int)(256.0f * lamp_level * lamp_color[i] * 1.6f);
		}
	}

	// fireworks above the towns, only in dry nights
	const bool firework_time = fireworks == FIREWORKS_ALWAYS  ||  (fireworks == FIREWORKS_SUMMER  &&  welt->get_season() == 0);
	fireworks_on = firework_time  &&  night > 0.5f  &&  (hour >= 19.0f  ||  hour < 1.0f)  &&  rain_level <= 0.0f  &&  raster >= 8;
	if(  fireworks_on  ) {
		firework_sites.clear();
		FOR( weighted_vector_tpl<stadt_t *>, const city, welt->get_cities() ) {
			const grund_t *gr = welt->lookup_kartenboden( city->get_pos() );
			if(  gr == NULL  ) {
				continue;
			}
			const scr_coord pos = welt->get_viewport()->get_screen_coord( gr->get_pos() );
			firework_site_t site;
			site.x = pos.x + raster / 2;
			site.y = pos.y + (raster * 3) / 4;
			site.seed = hash_int( (uint32)(uint16)city->get_pos().x | ((uint32)(uint16)city->get_pos().y << 16) );
			site.launchers = city->get_einwohner() > 5000 ? 4 : (city->get_einwohner() > 1000 ? 3 : 2);
			if(  site.x > -5 * raster  &&  site.x < canvas_w + 5 * raster  &&  site.y > -6 * raster  &&  site.y < canvas_h + 7 * raster  ) {
				firework_sites.push_back( site );
			}
		}
	}

	style_on = picture_style != STYLE_NONE;

	// glow
	if(  night_glow  &&  night > 0.0f  ) {
		// also the lamps are dimmed by the rain
		glow_level = night * (1.0f + 0.5f * rain_level);
		const float dim = powf( 0.75f, env_t::daynight_level );
		const float brightness = (light.r * 2.0f + light.g * 5.0f + light.b) / 8.0f * dim;
		glow_threshold = (int)(brightness * 265.0f * (1.0f - 0.32f * rain_level)) + 15;
		glow_on = glow_threshold < 240;
	}

	// the old picture must be replaced, when an effect starts or ends
	const int effects = shadows_on + water_on * 2 + (cloud_level > 0.0f) * 4 + (mist_level > 0.0f) * 8 + glow_on * 16
		+ (beam_level > 0.0f) * 32 + (rain_level > 0.0f) * 64 + reflections_on * 128 + wetness * 256 + picture_style * 4096 + lights_on * 32768 + fireworks_on * 65536 + ui_hidden * 131072;
	if(  effects != last_effects  ) {
		last_effects = effects;
		mark_screen_dirty();
	}
	return time_tint;
}


void visual_fx_t::end_frame()
{
	if(  fireworks_on  ) {
		clip_dimension clip = display_get_clip_wh();
		clip.x  = max( clip.x, 0 );
		clip.y  = max( clip.y, 0 );
		clip.xx = min( clip.xx, canvas_w );
		clip.yy = min( clip.yy, canvas_h );
		display_fireworks( false, clip  CLIP_NUM_DEFAULT );
	}
	if(  glow_on  ) {
		display_glow();
	}
	if(  style_on  ) {
		display_style();
	}
	// other views, e.g. in windows, are drawn without effects
	reflections_on = false;
	style_on = false;
	lights_on = false;
	fireworks_on = false;
	overlay_on = false;
	glow_on = false;
	shadows_on = false;
	water_on = false;
}

#endif
