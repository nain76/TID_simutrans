/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include "film.h"

#include <math.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
#include <string.h>
#include <vector>

#include "simgraph.h"
#include "viewport.h"
#include "visual_fx.h"
#include "../pathes.h"
#include "../simcity.h"
#include "../simconvoi.h"
#include "../simevent.h"
#include "../simhalt.h"
#include "../simintr.h"
#include "../simversion.h"
#include "../simworld.h"
#include "../dataobj/environment.h"
#include "../dataobj/loadsave.h"
#include "../dataobj/schedule.h"
#include "../dataobj/translator.h"
#include "../gui/photo_mode.h"
#include "../io/raw_image.h"
#include "../sys/child_process.h"
#include "../sys/simsys.h"
#include "../utils/searchfolder.h"
#include "../utils/simrandom.h"
#include "../vehicle/simvehicle.h"


struct shot_t {
	int line;
	float seconds;
	std::string at, to, wait;
	std::string look; // the camera stays there, e.g. a convoy drives through the picture
	std::string chapter; // the name in the list of chapters, "-" for none
	float zoom[2];
	float hour[2];
	float move[2]; // tiles to the right and down on the screen
	float speed;
	float fade;
	std::string text, say, load;
	int stops;       // end after this number of stations
	bool announce;   // names of the stations
	bool speech;     // ... also spoken
	visual_fx_t::settings_t fx;
};

struct film_script_t {
	int width, height, fps;
	int voice; // number of the speaker of VOICEVOX, -1: no voice
	bool captions; // in the picture
	bool clips;    // each shot also as a film of its own
	std::vector<shot_t> shots;

	bool is_portrait() const { return height > width; }
};

/// position on the endless map picture, 1.0 is the width of a tile
struct view_pos_t {
	float x, y;
};

struct target_t {
	convoihandle_t cnv;
	view_pos_t pos;
	const stadt_t *city;
	std::string name;
};


static bool parse_error( std::string &error, int line, const std::string &text )
{
	char buf[32];
	sprintf( buf, "line %d: ", line );
	error = buf + text;
	return false;
}


static bool parse_number( const std::string &s, float min_value, float max_value, float &v )
{
	char *end;
	const double d = strtod( s.c_str(), &end );
	if(  end == s.c_str()  ||  *end != 0  ||  !(d >= min_value  &&  d <= max_value)  ) {
		return false;
	}
	v = (float)d;
	return true;
}


/// either "1.5" or "1.5-2"
static bool parse_range( const std::string &s, float min_value, float max_value, float v[2] )
{
	const size_t dash = s.find( '-', 1 );
	if(  dash == std::string::npos  ) {
		const bool ok = parse_number( s, min_value, max_value, v[0] );
		v[1] = v[0];
		return ok;
	}
	return parse_number( s.substr( 0, dash ), min_value, max_value, v[0] )  &&  parse_number( s.substr( dash + 1 ), min_value, max_value, v[1] );
}


static bool parse_effect( const std::string &key, const std::string &value, visual_fx_t::settings_t &fx, bool &known )
{
	const struct { const char *name; bool *flag; } flags[] = {
		{ "tint", &fx.time_tint }, { "shadows", &fx.shadows }, { "sparkle", &fx.water_sparkle }, { "glow", &fx.night_glow },
		{ "clouds", &fx.cloud_shadows }, { "mist", &fx.morning_mist }, { "particles", &fx.particles },
		{ "reflections", &fx.reflections }, { "shafts", &fx.light_shafts }, { "lights", &fx.lights }
	};
	known = true;
	float v;
	for(  uint i = 0;  i < lengthof(flags);  i++  ) {
		if(  key == flags[i].name  ) {
			*flags[i].flag = value == "1";
			return value == "0"  ||  value == "1";
		}
	}
	if(  key == "rain"  ||  key == "fireworks"  ) {
		if(  value != "0"  &&  value != "1"  ) {
			return false;
		}
		if(  key == "rain"  ) {
			fx.rain = value == "1" ? visual_fx_t::RAIN_ALWAYS : visual_fx_t::RAIN_OFF;
		}
		else {
			fx.fireworks = value == "1" ? visual_fx_t::FIREWORKS_ALWAYS : visual_fx_t::FIREWORKS_OFF;
		}
		return true;
	}
	if(  key == "style"  ) {
		static const char *names[visual_fx_t::MAX_PICTURE_STYLES] = { "none", "vivid", "film", "miniature", "sepia" };
		for(  int i = 0;  i < visual_fx_t::MAX_PICTURE_STYLES;  i++  ) {
			if(  value == names[i]  ) {
				fx.picture_style = i;
				return true;
			}
		}
		return false;
	}
	if(  key == "shadow_strength"  ) {
		const bool ok = parse_number( value, 0, 100, v );
		fx.shadow_strength = (sint32)v;
		return ok;
	}
	known = false;
	return true;
}


static bool parse_shot( const std::vector<std::string> &keys, const std::vector<std::string> &values, int line, shot_t &shot, std::string &error )
{
	shot.line = line;
	shot.seconds = 5;
	shot.zoom[0] = shot.zoom[1] = 1;
	shot.hour[0] = shot.hour[1] = -1;
	shot.move[0] = shot.move[1] = 0;
	shot.speed = 1;
	shot.fade = 0;
	shot.stops = 0;
	shot.announce = shot.speech = false;
	photo_mode_t::get_scene( "day", shot.fx );

	// the scene is the start for all other settings
	for(  uint i = 0;  i < keys.size();  i++  ) {
		if(  keys[i] == "scene"  &&  !photo_mode_t::get_scene( values[i].c_str(), shot.fx )  ) {
			return parse_error( error, line, "unknown scene " + values[i] );
		}
	}
	for(  uint i = 0;  i < keys.size();  i++  ) {
		const std::string &key = keys[i], &value = values[i];
		bool ok = true;
		if(  key == "scene"  ) {
			// already done
		}
		else if(  key == "seconds"  ) {
			ok = parse_number( value, 0.1f, 600, shot.seconds );
		}
		else if(  key == "at"  ) {
			shot.at = value;
		}
		else if(  key == "to"  ) {
			shot.to = value;
		}
		else if(  key == "wait"  ) {
			shot.wait = value;
		}
		else if(  key == "look"  ) {
			shot.look = value;
		}
		else if(  key == "chapter"  ) {
			shot.chapter = value;
		}
		else if(  key == "zoom"  ) {
			ok = parse_range( value, 0.125f, 4, shot.zoom );
		}
		else if(  key == "hour"  ) {
			ok = parse_range( value, 0, 48, shot.hour );
		}
		else if(  key == "move"  ) {
			const size_t comma = value.find( ',' );
			ok = comma != std::string::npos  &&  parse_number( value.substr( 0, comma ), -1000, 1000, shot.move[0] )  &&  parse_number( value.substr( comma + 1 ), -1000, 1000, shot.move[1] );
		}
		else if(  key == "speed"  ) {
			ok = parse_number( value, 0, 100, shot.speed );
		}
		else if(  key == "fade"  ) {
			ok = parse_number( value, 0, 10, shot.fade );
		}
		else if(  key == "text"  ) {
			shot.text = value;
		}
		else if(  key == "say"  ) {
			shot.say = value;
		}
		else if(  key == "load"  ) {
			shot.load = value;
			ok = !value.empty()  &&  value.find_first_of( "/\\:\"*?<>|" ) == std::string::npos  &&  value.find( ".." ) == std::string::npos;
		}
		else if(  key == "stops"  ) {
			float n;
			ok = parse_number( value, 0, 100, n );
			shot.stops = (int)n;
		}
		else if(  key == "announce"  ) {
			ok = value == "0"  ||  value == "1"  ||  value == "voice";
			shot.announce = value != "0";
			shot.speech = value == "voice";
		}
		else {
			bool known;
			ok = parse_effect( key, value, shot.fx, known );
			if(  !known  ) {
				return parse_error( error, line, "unknown word " + key );
			}
		}
		if(  !ok  ) {
			return parse_error( error, line, "wrong value " + key + "=" + value );
		}
	}
	if(  shot.at.empty()  ) {
		return parse_error( error, line, "at=... is missing" );
	}
	if(  shot.hour[0] < 0  ) {
		shot.hour[0] = shot.hour[1] = shot.fx.fixed_hour;
	}
	return true;
}


static bool parse_script( const std::string &text, film_script_t &script, std::string &error )
{
	script.width = 1280;
	script.height = 720;
	script.fps = 30;
	script.voice = -1;
	script.captions = true;
	script.clips = false;
	script.shots.clear();

	size_t pos = text.compare( 0, 3, "\xEF\xBB\xBF" ) == 0 ? 3 : 0;
	for(  int line = 1;  pos < text.size();  line++  ) {
		size_t end = text.find( '\n', pos );
		if(  end == std::string::npos  ) {
			end = text.size();
		}
		// split into words, "..." may contain blanks
		std::vector<std::string> words;
		bool quoted = false, in_word = false;
		for(  size_t i = pos;  i < end;  i++  ) {
			const char c = text[i];
			if(  c == '"'  ) {
				quoted = !quoted;
			}
			else if(  !quoted  &&  (c == ' '  ||  c == '\t'  ||  c == '\r')  ) {
				in_word = false;
			}
			else if(  !in_word  &&  !quoted  &&  c == '#'  ) {
				break;
			}
			else {
				if(  !in_word  ) {
					words.push_back( "" );
					in_word = true;
				}
				words.back() += c;
			}
		}
		pos = end + 1;
		if(  quoted  ) {
			return parse_error( error, line, "missing \"" );
		}
		if(  words.empty()  ) {
			continue;
		}

		if(  words[0] == "size"  ) {
			char rest;
			if(  words.size() != 2  ||  sscanf( words[1].c_str(), "%dx%d%c", &script.width, &script.height, &rest ) != 2
				||  script.width < 160  ||  script.width > 3840  ||  script.height < 120  ||  script.height > 2160  ||  ((script.width | script.height) & 1)  ) {
				return parse_error( error, line, "size must be like 1280x720, at most 3840x2160, even numbers" );
			}
		}
		else if(  words[0] == "fps"  ) {
			float fps;
			if(  words.size() != 2  ||  !parse_number( words[1], 1, 60, fps )  ) {
				return parse_error( error, line, "fps must be 1 to 60" );
			}
			script.fps = (int)fps;
		}
		else if(  words[0] == "captions"  ) {
			if(  words.size() != 2  ||  (words[1] != "0"  &&  words[1] != "1")  ) {
				return parse_error( error, line, "captions must be 0 or 1" );
			}
			script.captions = words[1] == "1";
		}
		else if(  words[0] == "clips"  ) {
			if(  words.size() != 2  ||  (words[1] != "0"  &&  words[1] != "1")  ) {
				return parse_error( error, line, "clips must be 0 or 1" );
			}
			script.clips = words[1] == "1";
		}
		else if(  words[0] == "voice"  ) {
			float voice;
			if(  words.size() != 2  ||  !parse_number( words[1], 0, 1000000, voice )  ) {
				return parse_error( error, line, "voice must be the number of a VOICEVOX speaker" );
			}
			script.voice = (int)voice;
		}
		else if(  words[0] == "shot"  ) {
			std::vector<std::string> keys, values;
			for(  uint i = 1;  i < words.size();  i++  ) {
				const size_t equal = words[i].find( '=' );
				if(  equal == std::string::npos  ) {
					return parse_error( error, line, "missing = in " + words[i] );
				}
				keys.push_back( words[i].substr( 0, equal ) );
				values.push_back( words[i].substr( equal + 1 ) );
			}
			shot_t shot;
			if(  !parse_shot( keys, values, line, shot, error )  ) {
				return false;
			}
			script.shots.push_back( shot );
		}
		else {
			return parse_error( error, line, "unknown command " + words[0] );
		}
	}
	if(  script.shots.empty()  ) {
		error = "there is no shot in the script";
		return false;
	}
	// scripts of the AI or of other programs must not start films of hours
	float total = 0;
	for(  size_t i = 0;  i < script.shots.size();  i++  ) {
		total += script.shots[i].seconds;
	}
	if(  total > film_t::MAX_SECONDS  ) {
		error = "the film is too long, at most 30 minutes";
		return false;
	}
	return true;
}


// ---------------------------------------------------------------- camera

static view_pos_t get_tile_pos( const koord3d &k )
{
	view_pos_t p;
	p.x = (k.x - k.y) * 0.5f + 0.5f;
	p.y = (k.x + k.y) * 0.25f + 0.75f - k.z * TILE_HEIGHT_STEP / 64.0f;
	return p;
}


static view_pos_t get_convoi_pos( convoihandle_t cnv )
{
	const vehicle_t *v = cnv->get_vehikel( cnv->get_vehicle_count() / 2 );
	view_pos_t p = get_tile_pos( v->get_pos() );
	int x = 0, y = 0;
	v->add_display_offset( x, y, 1024 );
	p.x += x / 1024.0f;
	p.y += y / 1024.0f;
	return p;
}


static bool is_on_map( convoihandle_t cnv )
{
	return cnv.is_bound()  &&  !cnv->in_depot()  &&  cnv->get_vehicle_count() > 0  &&  cnv->get_vehikel( 0 )->get_pos() != koord3d::invalid;
}


/// 1: the first one of the list etc., 0 if it is no number
static uint32 get_list_number( const std::string &name )
{
	float n;
	return parse_number( name, 1, 65535, n ) ? (uint32)n : 0;
}


static bool find_target( karte_t *welt, const std::string &what, target_t &target )
{
	const size_t colon = what.find( ':' );
	if(  colon == std::string::npos  ) {
		return false;
	}
	const std::string type = what.substr( 0, colon ), name = what.substr( colon + 1 );
	const uint32 number = get_list_number( name );
	target.cnv = convoihandle_t();
	target.city = NULL;
	target.name.clear();

	if(  type == "tile"  ) {
		int x, y;
		char rest;
		if(  sscanf( name.c_str(), "%d,%d%c", &x, &y, &rest ) != 2  ) {
			return false;
		}
		const grund_t *gr = welt->lookup_kartenboden( koord( x, y ) );
		if(  gr  ) {
			target.pos = get_tile_pos( gr->get_pos() );
		}
		return gr != NULL;
	}
	if(  type == "town"  ) {
		const stadt_t *best = NULL;
		uint32 n = 0;
		FOR( weighted_vector_tpl<stadt_t *>, const city, welt->get_cities() ) {
			n++;
			if(  name == "largest" ? !best  ||  city->get_einwohner() > best->get_einwohner() : n == number  ||  name == city->get_name()  ) {
				best = city;
			}
		}
		const grund_t *gr = best ? welt->lookup_kartenboden( best->get_pos() ) : NULL;
		if(  gr  ) {
			target.city = best;
			target.name = best->get_name();
			target.pos = get_tile_pos( gr->get_pos() );
		}
		return gr != NULL;
	}
	if(  type == "station"  ) {
		halthandle_t best;
		sint64 best_value = -1;
		uint32 n = 0;
		FOR( vector_tpl<halthandle_t>, const halt, haltestelle_t::get_alle_haltestellen() ) {
			n++;
			sint64 value = 0;
			for(  int month = 0;  month < 2;  month++  ) {
				value += halt->get_finance_history( month, HALT_ARRIVED ) + halt->get_finance_history( month, HALT_DEPARTED );
			}
			if(  name == "busiest" ? value > best_value : n == number  ||  name == halt->get_name()  ) {
				best = halt;
				best_value = value;
			}
		}
		if(  best.is_bound()  ) {
			target.name = best->get_name();
			target.pos = get_tile_pos( best->get_basis_pos3d() );
		}
		return best.is_bound();
	}
	if(  type == "convoy"  ) {
		sint64 best_value = 0;
		uint32 n = 0;
		FOR( vector_tpl<convoihandle_t>, const cnv, welt->convoys() ) {
			n++;
			if(  !is_on_map( cnv )  ) {
				continue;
			}
			sint64 value;
			const waytype_t wt = cnv->front()->get_waytype();
			if(  name == "ship"  ||  name == "plane"  ||  name == "road"  ||  name == "train"  ) {
				const bool rail = wt != water_wt  &&  wt != air_wt  &&  wt != road_wt;
				if(  name == "ship" ? wt != water_wt : name == "plane" ? wt != air_wt : name == "road" ? wt != road_wt : !rail  ) {
					continue;
				}
				value = cnv->get_jahresgewinn();
			}
			else if(  name == "best"  ) {
				value = cnv->get_jahresgewinn();
			}
			else if(  name == "longest"  ) {
				value = cnv->get_vehicle_count();
			}
			else {
				if(  n == number  ||  name == cnv->get_name()  ||  name == cnv->get_internal_name()  ) {
					target.cnv = cnv;
				}
				continue;
			}
			if(  !target.cnv.is_bound()  ||  value > best_value  ) {
				target.cnv = cnv;
				best_value = value;
			}
		}
		if(  target.cnv.is_bound()  ) {
			target.pos = get_convoi_pos( target.cnv );
			target.name = target.cnv->get_internal_name();
		}
		return target.cnv.is_bound();
	}
	return false;
}


/// same as in simgraph16.cc
static const float zoom_levels[] = { 2.0f, 1.5f, 4.0f/3.0f, 1.0f, 0.75f, 0.625f, 0.5f, 0.375f, 0.25f, 0.125f };


/// part of the screen buffer, which becomes the picture
struct crop_t {
	float x, y, w, h;
};


/**
 * Moves the map, so that pos is in the centre.
 * The game only knows some zoom levels and whole pixels. Therefore the picture
 * is drawn larger than needed, and the exact part is taken out of it.
 */
static crop_t set_camera( karte_t *welt, const view_pos_t &pos, float zoom, const film_script_t &script )
{
	const float canvas_width = display_get_width(), canvas_height = display_get_height();
	// the same script shows the same part of the map in all resolutions
	// a portrait film shows as much across as a landscape film shows from top to bottom
	const float raster = get_base_tile_raster_width() * zoom * min( script.width, script.height ) / 720.0f;

	// smallest level, which has enough pixels; but the part must fit into the buffer
	int new_level = 0;
	for(  int i = 0;  i < (int)lengthof(zoom_levels);  i++  ) {
		const float scale = get_base_tile_raster_width() * zoom_levels[i] / raster;
		const bool fits = script.width * scale <= canvas_width + 0.5f  &&  script.height * scale <= canvas_height + 0.5f;
		new_level = i;
		if(  fits  &&  (i + 1 == (int)lengthof(zoom_levels)  ||  get_base_tile_raster_width() * zoom_levels[i + 1] < raster * 0.999f)  ) {
			break;
		}
	}
	if(  (int)(get_base_tile_raster_width() * zoom_levels[new_level] + 0.01f) != get_tile_raster_width()  ) {
		set_zoom_factor_safe( new_level );
		welt->get_viewport()->metrics_updated();
		welt->set_dirty();
	}

	const float size = get_tile_raster_width();
	const koord3d centre( (sint16)floorf( pos.x + 2.0f * pos.y - 1.5f ), (sint16)floorf( 2.0f * pos.y - pos.x - 0.5f ), 0 );
	const view_pos_t tile = get_tile_pos( centre );
	viewport_t *viewport = welt->get_viewport();
	const scr_coord wanted( (scr_coord_val)(canvas_width * 0.5f - (pos.x - tile.x + 0.5f) * size), (scr_coord_val)(canvas_height * 0.5f - (pos.y - tile.y + 0.75f) * size) );
	viewport->change_world_position( centre, koord( 0, 0 ), wanted );

	// near the border of the map the position may be another one
	const scr_coord real = viewport->get_screen_coord( centre );
	crop_t crop;
	const float scale = size / raster;
	crop.w = fminf( script.width * scale, canvas_width );
	crop.h = fminf( script.height * scale, canvas_height );
	crop.x = real.x + (pos.x - tile.x + 0.5f) * size - crop.w * 0.5f;
	crop.y = real.y + (pos.y - tile.y + 0.75f) * size - crop.h * 0.5f;
	crop.x = fmaxf( 0.0f, fminf( crop.x, canvas_width - crop.w ) );
	crop.y = fmaxf( 0.0f, fminf( crop.y, canvas_height - crop.h ) );
	return crop;
}


/// Copies the part of the screen with bilinear interpolation
static void take_picture( const crop_t &crop, const film_script_t &script, std::vector<uint8> &picture )
{
	const PIXVAL *buffer = display_get_framebuffer();
	const int pitch = display_get_framebuffer_pitch();
	const int max_x = display_get_width() - 1, max_y = display_get_height() - 1;
	const bool green6 = display_get_green_bits() == 6;
	const int red_shift = green6 ? 11 : 10;

	std::vector<int> xi( script.width ), xf( script.width );
	for(  int x = 0;  x < script.width;  x++  ) {
		const float sx = fmaxf( 0.0f, crop.x + (x + 0.5f) * crop.w / script.width - 0.5f );
		xi[x] = min( (int)sx, max_x );
		xf[x] = (int)((sx - (int)sx) * 256.0f);
	}
	uint8 *dest = &picture[0];
	for(  int y = 0;  y < script.height;  y++  ) {
		const float sy = fmaxf( 0.0f, crop.y + (y + 0.5f) * crop.h / script.height - 0.5f );
		const int yi = min( (int)sy, max_y );
		const int yf = (int)((sy - (int)sy) * 256.0f);
		const PIXVAL *row[2] = { buffer + (size_t)yi * pitch, buffer + (size_t)min( yi + 1, max_y ) * pitch };
		for(  int x = 0;  x < script.width;  x++  ) {
			int r = 0, g = 0, b = 0;
			for(  int i = 0;  i < 4;  i++  ) {
				const PIXVAL p = row[i >> 1][min( xi[x] + (i & 1), max_x )];
				const int weight = ((i & 1) ? xf[x] : 256 - xf[x]) * ((i & 2) ? yf : 256 - yf);
				r += ((p >> red_shift) & 0x1F) * weight;
				g += (green6 ? (p >> 5) & 0x3F : ((p >> 5) & 0x1F) * 2) * weight;
				b += (p & 0x1F) * weight;
			}
			*dest++ = (uint8)((r * (int64_t)255 / 31 + 32768) >> 16);
			*dest++ = (uint8)((g * (int64_t)255 / (green6 ? 63 : 62) + 32768) >> 16);
			*dest++ = (uint8)((b * (int64_t)255 / 31 + 32768) >> 16);
		}
	}
}


/// The way in tiles from one position to the other
static float get_distance( const view_pos_t &a, const view_pos_t &b )
{
	const float dx = a.x - b.x, dy = (a.y - b.y) * 2.0f;
	return fmaxf( fabsf( dx + dy ), fabsf( dx - dy ) );
}


static void advance_game( karte_t *welt, float ms, bool display )
{
	static float rest = 0.0f;
	static uint32 since_step = 0;
	rest += ms;
	uint32 total = (uint32)rest;
	rest -= total;
	do {
		// long intervals are no problem for the vehicles, but for loading, signals etc.
		const uint32 delta = min( total, 200u );
		total -= delta;
		welt->sync_step( delta, delta > 0, display  &&  total == 0 );
		since_step += delta;
		if(  since_step >= 200  ) {
			since_step = 0;
			set_random_mode( STEP_RANDOM );
			welt->step();
			clear_random_mode( STEP_RANDOM );
		}
	} while(  total > 0  );
}


// ---------------------------------------------------------------- output

static bool is_safe_name( const std::string &name )
{
	return !name.empty()  &&  name[0] != '-'  &&  name.find_first_of( "\"'`$%!^&|<>;*?=\n\r" ) == std::string::npos;
}


static bool ends_with( const std::string &s, const char *end )
{
	const size_t len = strlen( end );
	return s.size() >= len  &&  s.compare( s.size() - len, len, end ) == 0;
}


static std::string get_srt_time( float seconds )
{
	const int ms = (int)(seconds * 1000.0f + 0.5f);
	char buf[64];
	sprintf( buf, "%02d:%02d:%02d,%03d", ms / 3600000, (ms / 60000) % 60, (ms / 1000) % 60, ms % 1000 );
	return buf;
}


static void replace_all( std::string &s, const std::string &what, const std::string &by )
{
	for(  size_t pos = 0;  (pos = s.find( what, pos )) != std::string::npos;  pos += by.size()  ) {
		s.replace( pos, what.size(), by );
	}
}


/// Number of bytes of the character at this position
static size_t get_char_size( const std::string &s, size_t pos )
{
	size_t len = 1;
	while(  pos + len < s.size()  &&  ((uint8)s[pos + len] & 0xC0) == 0x80  ) {
		len++;
	}
	return len;
}


/// Wide (e.g. Japanese) characters count as two
static int get_text_width( const std::string &s )
{
	int width = 0;
	for(  size_t pos = 0;  pos < s.size();  ) {
		const size_t len = get_char_size( s, pos );
		width += len >= 3 ? 2 : 1;
		pos += len;
	}
	return width;
}


/// Splits after sentences, and long ones also after commas, so that each part fits on the screen
static std::vector<std::string> split_caption( const std::string &text )
{
	static const char *sentence_ends[] = { "。", "！", "？", ". ", "! ", "? " };
	static const char *commas[] = { "、", ", " };
	std::vector<std::string> parts;
	std::string part;
	for(  size_t pos = 0;  pos < text.size();  ) {
		const size_t len = get_char_size( text, pos );
		part += text.substr( pos, len );
		pos += len;
		bool split = false;
		for(  uint i = 0;  i < lengthof(sentence_ends);  i++  ) {
			split |= ends_with( part, sentence_ends[i] );
		}
		if(  get_text_width( part ) > 46  ) {
			for(  uint i = 0;  i < lengthof(commas);  i++  ) {
				split |= ends_with( part, commas[i] );
			}
		}
		if(  split  ||  pos >= text.size()  ||  (get_text_width( part ) >= 84  &&  (len > 1  ||  text[pos - 1] == ' '))  ) {
			parts.push_back( part );
			part.clear();
		}
	}
	return parts;
}


/// The program for the captions breaks lines only at blanks, i.e. not in Japanese texts
/// @param max_width in half width characters
static std::string break_lines( const std::string &text, int max_width = 46 )
{
	std::string result, line;
	size_t comma = 0; // end of the last comma in this line
	for(  size_t pos = 0;  pos < text.size();  ) {
		const size_t len = get_char_size( text, pos );
		const std::string c = text.substr( pos, len );
		const bool sign = c == "。"  ||  c == "、"  ||  c == "」"  ||  c == "！"  ||  c == "？"  ||  c == "ー";
		if(  len >= 3  &&  !sign  &&  get_text_width( line ) + 2 > max_width  ) {
			// better after a comma, if this line does not get too short
			const size_t end = comma > line.size() / 3 ? comma : line.size();
			result += line.substr( 0, end ) + "\n";
			line.erase( 0, end );
			comma = 0;
		}
		line += c;
		if(  c == "、"  ||  c == "。"  ) {
			comma = line.size();
		}
		pos += len;
	}
	return result + line;
}


static uint32 get_le( const std::vector<uint8> &data, size_t pos, int bytes )
{
	uint32 v = 0;
	for(  int i = 0;  i < bytes  &&  pos + i < data.size();  i++  ) {
		v |= (uint32)data[pos + i] << (8 * i);
	}
	return v;
}


/// Reads a sound file with 16 bit; stereo becomes mono
static bool read_wav( const std::string &filename, std::vector<sint16> &samples, uint32 &rate )
{
	FILE *file = dr_fopen( filename.c_str(), "rb" );
	if(  file == NULL  ) {
		return false;
	}
	std::vector<uint8> data;
	uint8 buf[4096];
	while(  size_t n = fread( buf, 1, sizeof(buf), file )  ) {
		data.insert( data.end(), buf, buf + n );
	}
	fclose( file );
	if(  data.size() < 12  ||  memcmp( &data[0], "RIFF", 4 ) != 0  ||  memcmp( &data[8], "WAVE", 4 ) != 0  ) {
		return false;
	}
	uint32 channels = 0, bits = 0;
	rate = 0;
	for(  size_t pos = 12;  pos + 8 <= data.size();  ) {
		const size_t size = get_le( data, pos + 4, 4 );
		if(  memcmp( &data[pos], "fmt ", 4 ) == 0  ) {
			channels = get_le( data, pos + 10, 2 );
			rate = get_le( data, pos + 12, 4 );
			bits = get_le( data, pos + 22, 2 );
		}
		else if(  memcmp( &data[pos], "data", 4 ) == 0  ) {
			if(  bits != 16  ||  channels < 1  ||  channels > 2  ||  rate < 8000  ||  rate > 96000  ) {
				return false;
			}
			const size_t end = std::min( data.size(), pos + 8 + size );
			for(  size_t i = pos + 8;  i + channels * 2 <= end;  i += channels * 2  ) {
				samples.push_back( (sint16)get_le( data, i, 2 ) );
			}
			return !samples.empty();
		}
		if(  size > data.size() - pos - 8  ) {
			break;
		}
		pos += 8 + size + (size & 1);
	}
	return false;
}


static bool write_wav( const std::string &filename, const std::vector<sint16> &samples, uint32 rate )
{
	FILE *file = dr_fopen( filename.c_str(), "wb" );
	if(  file == NULL  ) {
		return false;
	}
	const uint32 size = (uint32)samples.size() * 2;
	const uint32 values[] = { size + 36, 16, 1 | (1 << 16), rate, rate * 2, 2 | (16 << 16), size };
	uint8 header[44];
	memcpy( header, "RIFF....WAVEfmt ", 16 );
	memcpy( header + 36, "data", 4 );
	const int positions[] = { 4, 16, 20, 24, 28, 32, 40 };
	for(  int i = 0;  i < 7;  i++  ) {
		for(  int j = 0;  j < 4;  j++  ) {
			header[positions[i] + j] = (uint8)(values[i] >> (8 * j));
		}
	}
	fwrite( header, 1, sizeof(header), file );
	std::vector<uint8> bytes( size );
	for(  size_t i = 0;  i < samples.size();  i++  ) {
		bytes[i * 2] = (uint8)samples[i];
		bytes[i * 2 + 1] = (uint8)((uint16)samples[i] >> 8);
	}
	if(  size  ) {
		fwrite( &bytes[0], 1, size, file );
	}
	return fclose( file ) == 0;
}


static bool save_png( const film_script_t &script, const std::vector<uint8> &picture, const std::string &filename )
{
	raw_image_t image( script.width, script.height, raw_image_t::FMT_RGB888 );
	for(  int y = 0;  y < script.height;  y++  ) {
		memcpy( image.access_pixel( 0, y ), &picture[(size_t)y * script.width * 3], script.width * 3 );
	}
	return image.write_png( filename.c_str() );
}


// ---------------------------------------------------------------- helper program

/// Keeps the window alive, @returns false if the user pressed ESC or closed the game
static bool check_events()
{
	event_t ev;
	for(  int i = 0;  i < 100;  i++  ) {
		display_poll_event( &ev );
		if(  ev.ev_class == EVENT_NONE  ) {
			break;
		}
		if(  ev.ev_class == EVENT_SYSTEM  &&  ev.ev_code == SYSTEM_QUIT  ) {
			env_t::quit_simutrans = true;
			return false;
		}
		if(  ev.ev_class == EVENT_KEYBOARD  &&  ev.ev_code == SIM_KEY_ESCAPE  ) {
			return false;
		}
	}
	return true;
}


/// @returns exit code, -1 if stopped or not found
static int wait_for_end( child_process_t &child )
{
	int code = -1;
	while(  !child.has_ended( code )  ) {
		if(  !check_events()  ) {
			child.kill();
			return -1;
		}
	}
	return code;
}


bool film_t::run_helper( const std::vector<std::string> &arguments, const std::string &log_file )
{
	const std::string script = std::string( env_t::data_dir ) + "film_helper.ps1";
	std::vector<std::string> args;
#ifdef _WIN32
	args.push_back( "powershell.exe" );
#else
	args.push_back( "pwsh" );
#endif
	args.push_back( "-NoProfile" );
	args.push_back( "-NonInteractive" );
#ifdef _WIN32
	args.push_back( "-ExecutionPolicy" );
	args.push_back( "Bypass" );
#endif
	args.push_back( "-File" );
	args.push_back( script );
	args.insert( args.end(), arguments.begin(), arguments.end() );

	struct stat st;
	if(  stat( script.c_str(), &st ) != 0  ) {
		// tell the caller, why nothing happened
		write_file( log_file, "NO_HELPER " + script );
		return false;
	}
	child_process_t child;
	return child.start( args, "", log_file, false )  &&  wait_for_end( child ) == 0;
}


bool film_t::read_file( const std::string &filename, std::string &text )
{
	text.clear();
	FILE *file = dr_fopen( filename.c_str(), "rb" );
	if(  file == NULL  ) {
		return false;
	}
	char buf[4096];
	while(  size_t n = fread( buf, 1, sizeof(buf), file )  ) {
		text.append( buf, n );
	}
	fclose( file );
	if(  text.compare( 0, 3, "\xEF\xBB\xBF" ) == 0  ) {
		text.erase( 0, 3 );
	}
	return true;
}


bool film_t::write_file( const std::string &filename, const std::string &text )
{
	FILE *file = dr_fopen( filename.c_str(), "wb" );
	if(  file == NULL  ) {
		return false;
	}
	const bool ok = fwrite( text.c_str(), 1, text.size(), file ) == text.size();
	return fclose( file ) == 0  &&  ok;
}


// ---------------------------------------------------------------- recording

struct caption_t {
	float start, end;
	std::string text;
};


/// Everything, which grows while recording
class recorder_t
{
private:
	karte_t *const welt;
	const film_script_t &script;
	const std::string name;
	const bool preview, mp4;

	child_process_t video;
	std::vector<uint8> picture, last_picture;
	int number;
	bool video_started;

	std::vector<caption_t> captions;
	struct chapter_t { float start, fade; std::string label; };
	std::vector<chapter_t> chapters; // one for each shot
	std::string lines; // of the narration
	std::vector<sint16> voice;
	uint32 voice_rate;
	bool voice_failed;

	float get_time() const { return number / (float)script.fps; }

	std::string get_temp( const char *suffix ) const { return name + suffix; }

	void add_caption( float start, float end, const std::string &text );
	float speak( const std::string &text );
	std::string fill_in( const std::string &text, const target_t &target ) const;
	bool load( const shot_t &shot, std::string &error );
	bool start_video( std::string &error );
	bool wait_for_shot( const shot_t &shot, target_t &target, std::string &error );
	bool record_shot( const shot_t &shot, bool first, int shot_number, std::string &error );
	bool finish_video( std::string &error );
	void write_chapters() const;
	void cut_clips( const std::string &folder, const std::string &base ) const;

public:
	bool has_loaded;
	std::string last_load; // the savegame loaded for the shot before

	recorder_t( karte_t *w, const film_script_t &s, const std::string &n, bool p, bool m ) :
		welt( w ), script( s ), name( n ), preview( p ), mp4( m ), picture( (size_t)s.width * s.height * 3 ), number( 0 ),
		video_started( false ), voice_rate( 0 ), voice_failed( p  ||  !m  ||  s.voice < 0 ), has_loaded( false ) {}

	bool record( std::string &error );
	bool has_voice() const { return !voice.empty(); }
	bool has_lines() const { return mp4  &&  !preview  &&  !lines.empty(); }
};


void recorder_t::add_caption( float start, float end, const std::string &text )
{
	if(  !captions.empty()  &&  captions.back().end > start  ) {
		captions.back().end = start;
	}
	// narrow portrait films get shorter lines
	caption_t caption = { start, end, break_lines( text, script.is_portrait() ? 24 : 46 ) };
	captions.push_back( caption );
}


/// Adds the captions, and the voice if possible. @returns the needed time in seconds
float recorder_t::speak( const std::string &text )
{
	const float start = get_time() + 0.3f;
	lines += text + "\n";
	float length = 0;
	if(  !voice_failed  ) {
		const std::string text_file = get_temp( "_say.txt" ), wav_file = get_temp( "_say.wav" );
		char speaker[16];
		sprintf( speaker, "%d", script.voice );
		std::vector<std::string> args;
		args.push_back( "voice" );
		args.push_back( text_file );
		args.push_back( wav_file );
		args.push_back( speaker );
		std::vector<sint16> samples;
		uint32 rate = 0;
		dr_remove( wav_file.c_str() );
		if(  film_t::write_file( text_file, text )  &&  film_t::run_helper( args, get_temp( "_say_log.txt" ) )
			&&  read_wav( wav_file, samples, rate )  &&  (voice.empty()  ||  rate == voice_rate)  ) {
			voice_rate = rate;
			const size_t offset = std::max( voice.size(), (size_t)(start * rate) );
			voice.resize( offset, 0 );
			voice.insert( voice.end(), samples.begin(), samples.end() );
			length = samples.size() / (float)rate;
		}
		else {
			// e.g. VOICEVOX does not run: do not try it for each sentence
			voice_failed = true;
			film_t::add_note( "No voice, only captions: VOICEVOX does not run." );
		}
		dr_remove( text_file.c_str() );
		dr_remove( wav_file.c_str() );
		dr_remove( get_temp( "_say_log.txt" ).c_str() );
	}
	const int width = max( 1, get_text_width( text ) );
	if(  length == 0  ) {
		// time to read it
		length = fmaxf( 2.0f, width / 14.0f );
	}
	const std::vector<std::string> parts = split_caption( text );
	float t = start;
	for(  uint i = 0;  i < parts.size();  i++  ) {
		const float part = length * get_text_width( parts[i] ) / width;
		add_caption( t, t + part, parts[i] );
		t += part;
	}
	return length + 0.8f;
}


std::string recorder_t::fill_in( const std::string &text, const target_t &target ) const
{
	std::string result = text;
	char buf[64];
	const int year = welt->get_last_year(), month = welt->get_last_month() + 1;
	const bool ja = strcmp( translator::get_lang()->iso_base, "ja" ) == 0;
	sprintf( buf, ja ? "%d年%d月" : "%d/%d", ja ? year : month, ja ? month : year );
	replace_all( result, "{date}", buf );
	sprintf( buf, "%d", year );
	replace_all( result, "{year}", buf );
	replace_all( result, "{name}", target.name );
	const stadt_t *city = target.city;
	if(  city == NULL  ) {
		FOR( weighted_vector_tpl<stadt_t *>, const c, welt->get_cities() ) {
			if(  city == NULL  ||  c->get_einwohner() > city->get_einwohner()  ) {
				city = c;
			}
		}
	}
	replace_all( result, "{town}", city ? city->get_name() : "" );
	sprintf( buf, "%u", city ? city->get_einwohner() : 0 );
	replace_all( result, "{population}", buf );
	return result;
}


bool film_t::is_own_pak( const std::string &save )
{
	loadsave_t file;
	if(  file.rd_open( (std::string( env_t::user_dir ) + SAVE_PATH_X + save).c_str() ) != loadsave_t::FILE_STATUS_OK  ) {
		return false;
	}
	std::string pak = file.get_pak_extension(), own = env_t::objfilename;
	file.close();
	while(  !pak.empty()  &&  (pak[pak.size() - 1] == '/'  ||  pak[pak.size() - 1] == '\\')  ) {
		pak.erase( pak.size() - 1 );
	}
	while(  !own.empty()  &&  (own[own.size() - 1] == '/'  ||  own[own.size() - 1] == '\\')  ) {
		own.erase( own.size() - 1 );
	}
	return pak == own;
}


bool recorder_t::load( const shot_t &shot, std::string &error )
{
	const std::string save = searchfolder_t::complete( shot.load, "sve" );
	if(  save == last_load  ) {
		// still the same game, e.g. the title and the first picture of a film of changes
		return true;
	}
	if(  !film_t::is_own_pak( save )  ) {
		return parse_error( error, shot.line, "cannot load " + shot.load + " (not found, or another pak)" );
	}
	const std::string backup = std::string( env_t::user_dir ) + SAVE_PATH_X + film_t::BACKUP_SAVE;
	if(  !has_loaded  ) {
		// a backup left by a film, which did not end, may be the only copy of a game: keep it
		FILE *old = dr_fopen( backup.c_str(), "rb" );
		if(  old  ) {
			fclose( old );
			const std::string kept = std::string( env_t::user_dir ) + SAVE_PATH_X + film_t::OLD_BACKUP_SAVE;
			dr_remove( kept.c_str() );
			if(  dr_rename( backup.c_str(), kept.c_str() ) != 0  ) {
				return parse_error( error, shot.line, std::string( "cannot keep the backup of an earlier film, rename " ) + film_t::BACKUP_SAVE );
			}
			film_t::add_note( "A backup of an earlier film was kept as _film_backup_old.sve." );
		}
	}
	if(  !has_loaded  &&  !welt->save( backup.c_str(), false, SAVEGAME_VER_NR, true )  ) {
		return parse_error( error, shot.line, "cannot save the current game" );
	}
	has_loaded = true;
	const bool ok = welt->load( (std::string( env_t::user_dir ) + SAVE_PATH_X + save).c_str() );
	last_load = ok ? save : "";
	// loading resets these
	welt->get_viewport()->set_follow_convoi( convoihandle_t() );
	visual_fx_t::hide_ui( true );
	intr_disable();
	return ok  ||  parse_error( error, shot.line, "cannot load " + shot.load );
}


/**
 * Runs the game without recording: for some seconds, until the convoy of this
 * shot stops at a station, or until it comes near to the given place.
 */
bool recorder_t::wait_for_shot( const shot_t &shot, target_t &target, std::string &error )
{
	// at normal speed, long lines need some time
	static const float MAX_WAIT_MS = 1200000.0f;
	// towns and stations are larger than one tile
	const float near_tiles = shot.wait.compare( 0, 5, "tile:" ) == 0 ? 3.0f : 8.0f;

	float ms;
	const bool only_time = parse_number( shot.wait, 0, 600, ms );
	const float end = only_time ? ms * 1000.0f : MAX_WAIT_MS;
	const bool for_stop = shot.wait == "stop";
	target_t place;
	if(  !only_time  ) {
		if(  !for_stop  &&  !find_target( welt, shot.wait, place )  ) {
			return parse_error( error, shot.line, "cannot find " + shot.wait );
		}
		if(  !target.cnv.is_bound()  ) {
			return parse_error( error, shot.line, "this wait needs at=convoy:..." );
		}
	}
	// a fixed camera: until the convoy comes driving towards it
	target_t look;
	const bool for_look = !only_time  &&  !for_stop  &&  !shot.look.empty()  &&  find_target( welt, shot.look, look );
	float last_distance = 1e9f;
	int n = 0;
	for(  ms = 0;  ms < end;  ms += 200.0f  ) {
		if(  for_look  &&  is_on_map( target.cnv )  ) {
			const float distance = get_distance( get_convoi_pos( target.cnv ), look.pos );
			if(  !target.cnv->is_loading()  &&  distance <= 6.0f  &&  distance < last_distance - 0.01f  ) {
				break;
			}
			last_distance = distance;
		}
		else if(  !only_time  &&  is_on_map( target.cnv )
			&&  (for_stop ? target.cnv->is_loading() : get_distance( get_convoi_pos( target.cnv ), place.pos ) <= near_tiles)  ) {
			break;
		}
		advance_game( welt, fminf( end - ms, 200.0f ), false );
		if(  !only_time  &&  !target.cnv.is_bound()  ) {
			ms = end;
		}
		if(  ++n % 20 == 0  &&  !check_events()  ) {
			error = film_t::STOPPED;
			return false;
		}
	}
	if(  !only_time  &&  ms >= end  ) {
		// still better than no film at all
		film_t::add_note( (shot.at + " does not come to " + shot.wait).c_str() );
	}
	if(  is_on_map( target.cnv )  ) {
		target.pos = get_convoi_pos( target.cnv );
	}
	return true;
}


bool recorder_t::start_video( std::string &error )
{
	char size[32], fps[16];
	sprintf( size, "%dx%d", script.width, script.height );
	sprintf( fps, "%d", script.fps );
	const std::string out = get_temp( "_raw.mp4" );
	const char *args[] = { "ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", size, "-r", fps, "-i", "-",
		"-c:v", "libx264", "-preset", "veryfast", "-crf", "12", "-pix_fmt", "yuv420p", out.c_str() };
	if(  !video.start( std::vector<std::string>( args, args + lengthof(args) ), "", get_temp( "_log.txt" ), true )  ) {
		error = "The program ffmpeg was not found.";
		return false;
	}
	video_started = true;
	return true;
}


/// @param base name of the film without folder @param portrait smaller letters for the narrow picture
static std::string get_caption_filter( const std::string &base, bool portrait )
{
	std::string filter = base + ".srt";
	replace_all( filter, ":", "\\\\:" );
	replace_all( filter, ",", "\\\\," );
	replace_all( filter, "[", "\\\\[" );
	replace_all( filter, "]", "\\\\]" );
	return "subtitles=" + filter + (portrait ? ":force_style='FontSize=11,MarginV=60'" : "");
}


bool film_t::add_captions( const std::string &name, std::string &error )
{
	const size_t slash = name.find_last_of( "/\\" );
	const std::string folder = slash == std::string::npos ? "" : name.substr( 0, slash + 1 );
	const std::string base = name.substr( folder.size() );
	if(  !is_safe_name( base )  ) {
		error = "this file name is not allowed";
		return false;
	}
	const std::string log_file = name + "_log.txt";
	const char *start[] = { "ffmpeg", "-y", "-loglevel", "error", "-i" };
	std::vector<std::string> args( start, start + lengthof(start) );
	args.push_back( base + ".mp4" );
	args.push_back( "-vf" );
	// the size of the film is in its script
	std::string script_text;
	int width = 16, height = 9;
	read_file( name + ".txt", script_text );
	const size_t size_pos = script_text.find( "size " );
	if(  size_pos != std::string::npos  ) {
		sscanf( script_text.c_str() + size_pos + 5, "%dx%d", &width, &height );
	}
	args.push_back( get_caption_filter( base, height > width ) );
	const char *codec[] = { "-c:v", "libx264", "-crf", "18", "-pix_fmt", "yuv420p", "-movflags", "+faststart", "-c:a", "copy" };
	args.insert( args.end(), codec, codec + lengthof(codec) );
	// an older film with captions stays, until the new one is complete
	args.push_back( base + "_new.mp4" );

	bool ok = false;
	child_process_t child;
	if(  !child.start( args, folder, log_file, false )  ) {
		error = "The program ffmpeg was not found.";
	}
	else {
		const int code = wait_for_end( child );
		ok = code == 0;
		if(  code == -1  ) {
			error = STOPPED;
		}
		else if(  !ok  ) {
			std::string log;
			read_file( log_file, log );
			error = "ffmpeg: " + log.substr( 0, 300 );
		}
	}
	const std::string new_file = name + "_new.mp4", old_file = name + CAPTIONS_SUFFIX;
	if(  ok  ) {
		dr_remove( old_file.c_str() );
		ok = dr_rename( new_file.c_str(), old_file.c_str() ) == 0;
		if(  !ok  ) {
			error = "The film with captions cannot be written, maybe it is still open in another program.";
		}
	}
	if(  !ok  ) {
		dr_remove( new_file.c_str() );
	}
	dr_remove( log_file.c_str() );
	return ok;
}


bool recorder_t::finish_video( std::string &error )
{
	video.close_input();
	const int code = wait_for_end( video );
	const std::string raw = get_temp( "_raw.mp4" ), wav = get_temp( "_voice.wav" ), srt = name + ".srt", lines_file = name + film_t::LINES_SUFFIX;
	bool ok = code == 0;
	if(  ok  ) {
		std::string text;
		for(  uint i = 0;  i < captions.size();  i++  ) {
			const float end = fminf( captions[i].end, get_time() );
			if(  end > captions[i].start  ) {
				char buf[16];
				sprintf( buf, "%u\n", i + 1 );
				text += buf + get_srt_time( captions[i].start ) + " --> " + get_srt_time( end ) + "\n" + captions[i].text + "\n\n";
			}
		}
		if(  text.empty()  ) {
			dr_remove( srt.c_str() );
		}
		else {
			ok = film_t::write_file( srt, text );
		}
		if(  lines.empty()  ) {
			dr_remove( lines_file.c_str() );
		}
		else {
			ok &= film_t::write_file( lines_file, lines );
		}
		const bool sound = has_voice();
		if(  sound  ) {
			voice.resize( (size_t)(get_time() * voice_rate), 0 );
			ok &= write_wav( wav, voice, voice_rate );
		}

		// run in the folder of the film: the path could have characters, which are special inside of a filter
		const size_t slash = name.find_last_of( "/\\" );
		const std::string folder = slash == std::string::npos ? "" : name.substr( 0, slash + 1 );
		const std::string base = name.substr( folder.size() );
		std::vector<std::string> args;
		const char *start[] = { "ffmpeg", "-y", "-loglevel", "error", "-i" };
		args.assign( start, start + lengthof(start) );
		args.push_back( base + "_raw.mp4" );
		if(  sound  ) {
			args.push_back( "-i" );
			args.push_back( base + "_voice.wav" );
		}
		if(  !text.empty()  &&  script.captions  ) {
			args.push_back( "-vf" );
			args.push_back( get_caption_filter( base, script.is_portrait() ) );
		}
		const char *codec[] = { "-c:v", "libx264", "-crf", "18", "-pix_fmt", "yuv420p", "-movflags", "+faststart" };
		args.insert( args.end(), codec, codec + lengthof(codec) );
		if(  sound  ) {
			const char *audio[] = { "-c:a", "aac", "-b:a", "160k" };
			args.insert( args.end(), audio, audio + lengthof(audio) );
		}
		args.push_back( base + ".mp4" );
		child_process_t child;
		ok = ok  &&  child.start( args, folder, get_temp( "_log.txt" ), false )  &&  wait_for_end( child ) == 0;
		if(  !ok  ) {
			dr_remove( (name + ".mp4").c_str() );
			dr_remove( srt.c_str() );
			dr_remove( lines_file.c_str() );
		}
		else {
			write_chapters();
			if(  script.clips  ) {
				cut_clips( folder, base );
			}
		}
	}
	if(  !ok  ) {
		std::string log;
		film_t::read_file( get_temp( "_log.txt" ), log );
		error = "ffmpeg: " + log.substr( 0, 300 );
	}
	dr_remove( raw.c_str() );
	dr_remove( wav.c_str() );
	dr_remove( get_temp( "_log.txt" ).c_str() );
	return ok;
}


/// "0:00 Name" for the description of a video: YouTube needs 0:00 first, and at least 10 seconds for each
void recorder_t::write_chapters() const
{
	std::string text;
	float last = -100;
	for(  uint i = 0;  i < chapters.size();  i++  ) {
		if(  chapters[i].start - last < 10.0f  ||  chapters[i].label.empty()  ) {
			continue;
		}
		const int t = i == 0 ? 0 : (int)chapters[i].start;
		char buf[32];
		sprintf( buf, "%d:%02d ", t / 60, t % 60 );
		text += buf + chapters[i].label + "\n";
		last = t;
	}
	const std::string file = name + film_t::CHAPTERS_SUFFIX;
	if(  text.empty()  ) {
		dr_remove( file.c_str() );
	}
	else {
		film_t::write_file( file, text );
	}
}


/// each shot as a film of its own, without the fade from the shot before
void recorder_t::cut_clips( const std::string &folder, const std::string &base ) const
{
	for(  uint i = 0;  i < chapters.size();  i++  ) {
		const float start = chapters[i].start + chapters[i].fade;
		const float end = i + 1 < chapters.size() ? chapters[i + 1].start : get_time();
		if(  end - start < 0.5f  ) {
			continue;
		}
		char from[32], length[32], clip[32];
		sprintf( from, "%.3f", start );
		sprintf( length, "%.3f", end - start );
		sprintf( clip, "_clip%02u.mp4", i + 1 );
		const char *args_list[] = { "ffmpeg", "-y", "-loglevel", "error", "-ss", from, "-i" };
		std::vector<std::string> args( args_list, args_list + lengthof(args_list) );
		args.push_back( base + ".mp4" );
		const char *rest[] = { "-t", length, "-c:v", "libx264", "-crf", "18", "-pix_fmt", "yuv420p", "-c:a", "aac", "-movflags", "+faststart" };
		args.insert( args.end(), rest, rest + lengthof(rest) );
		args.push_back( base + clip );
		child_process_t child;
		if(  !child.start( args, folder, get_temp( "_clip_log.txt" ), false )  ||  wait_for_end( child ) != 0  ) {
			film_t::add_note( "The clips of the shots could not be written." );
			break;
		}
	}
	dr_remove( get_temp( "_clip_log.txt" ).c_str() );
}


bool recorder_t::record_shot( const shot_t &shot, bool first, int shot_number, std::string &error )
{
	if(  !shot.load.empty()  &&  !load( shot, error )  ) {
		return false;
	}
	target_t from, to;
	if(  !find_target( welt, shot.at, from )  ) {
		return parse_error( error, shot.line, "cannot find " + shot.at );
	}
	// "best" etc. may be another convoy after waiting, so keep the one found above
	if(  !shot.wait.empty()  &&  !wait_for_shot( shot, from, error )  ) {
		return false;
	}
	if(  !shot.to.empty()  &&  !find_target( welt, shot.to, to )  ) {
		return parse_error( error, shot.line, "cannot find " + shot.to );
	}
	target_t look;
	if(  !shot.look.empty()  &&  !find_target( welt, shot.look, look )  ) {
		return parse_error( error, shot.line, "cannot find " + shot.look );
	}
	visual_fx_t::set_settings( shot.fx );
	welt->set_dirty();

	const float start = get_time();
	if(  shot.chapter != "-"  ) {
		// the chapter is the caption, or the place
		std::string label = fill_in( !shot.chapter.empty() ? shot.chapter : !shot.text.empty() ? shot.text : shot.say, from );
		if(  label.empty()  ) {
			label = from.name;
		}
		std::string cut;
		for(  size_t pos = 0;  pos < label.size()  &&  get_text_width( cut ) < 50;  ) {
			const size_t len = get_char_size( label, pos );
			const char c = label[pos];
			cut += c == '\n'  ||  c == '\r' ? std::string( " " ) : label.substr( pos, len );
			pos += len;
		}
		chapter_t chapter = { start, first ? 0.0f : shot.fade, cut };
		chapters.push_back( chapter );
	}
	float seconds = shot.seconds;
	if(  !shot.say.empty()  ) {
		seconds = fmaxf( seconds, speak( fill_in( shot.say, from ) ) );
	}
	else if(  !shot.text.empty()  ) {
		const float margin = fminf( 0.4f, seconds * 0.1f );
		add_caption( start + margin, start + seconds - margin, fill_in( shot.text, from ) );
	}
	float quiet = start + (shot.say.empty() ? 0.0f : seconds);

	const int frames = max( 1, (int)(seconds * script.fps + 0.5f) );
	const int fade_frames = first  ||  preview ? 0 : min( frames, (int)(shot.fade * script.fps + 0.5f) );
	view_pos_t offset = { 0, 0 };
	view_pos_t follow = from.pos;
	bool loading = false;
	int stops = 0, last_frame = frames - 1;

	for(  int frame = 0;  frame <= last_frame;  frame++  ) {
		if(  frame % 5 == 0  &&  !check_events()  ) {
			error = film_t::STOPPED;
			return false;
		}
		const float t = frames > 1 ? frame / (float)(frames - 1) : 0.0f;
		// starts and stops softly
		const float smooth = t * t * (3.0f - 2.0f * t);
		const bool shown = !preview  ||  frame == frames / 2;

		// move the game first, the camera needs the new position of the vehicle
		const uint32 ms = (uint32)((frame + 1) * 1000.0f / script.fps) - (uint32)(frame * 1000.0f / script.fps);
		advance_game( welt, ms * shot.speed, false );

		if(  is_on_map( from.cnv )  ) {
			const view_pos_t now = get_convoi_pos( from.cnv );
			if(  fabsf( now.x - from.pos.x ) + fabsf( now.y - from.pos.y ) > 3.0f  ) {
				// no jumps, e.g. when the convoy reverses
				offset.x += follow.x - now.x;
				offset.y += follow.y - now.y;
			}
			from.pos = now;
			offset.x *= 0.9f;
			offset.y *= 0.9f;
			follow.x = now.x + offset.x;
			follow.y = now.y + offset.y;

			if(  from.cnv->is_loading() != loading  &&  (shot.stops > 0  ||  shot.announce)  ) {
				loading = !loading;
				const player_t *owner = from.cnv->get_owner();
				const schedule_t *schedule = from.cnv->get_schedule();
				halthandle_t halt = haltestelle_t::get_halt( loading  ||  !schedule ? from.cnv->get_pos() : schedule->get_current_entry().pos, owner );
				if(  loading  ) {
					stops++;
					if(  shot.stops > 0  &&  stops >= shot.stops  &&  frame > 0  ) {
						// stay a moment at the last station
						last_frame = min( last_frame, frame + script.fps * 3 );
					}
				}
				if(  shot.announce  &&  halt.is_bound()  &&  !preview  ) {
					char buf[512];
					snprintf( buf, sizeof(buf), translator::translate( loading ? "film_arrival %s" : "film_departure %s" ), halt->get_name() );
					if(  shot.speech  &&  get_time() >= quiet  ) {
						quiet = get_time() + speak( buf );
					}
					else if(  get_time() >= quiet  ) {
						add_caption( get_time(), get_time() + 3.0f, buf );
					}
				}
			}
		}
		if(  !shown  ) {
			continue;
		}

		view_pos_t pos = shot.look.empty() ? follow : look.pos;
		if(  !shot.to.empty()  ) {
			if(  is_on_map( to.cnv )  ) {
				to.pos = get_convoi_pos( to.cnv );
			}
			pos.x += (to.pos.x - pos.x) * smooth;
			pos.y += (to.pos.y - pos.y) * smooth;
		}
		pos.x += shot.move[0] * smooth;
		pos.y += shot.move[1] * smooth;
		// the same factor for each picture looks like a constant speed
		const float zoom = shot.zoom[0] * powf( shot.zoom[1] / shot.zoom[0], smooth );
		visual_fx_t::film_hour = shot.hour[0] < 0 ? -1.0f : fmodf( shot.hour[0] + (shot.hour[1] - shot.hour[0]) * t, 24.0f );

		const crop_t crop = set_camera( welt, pos, zoom, script );
		welt->sync_step( 0, false, true );
		take_picture( crop, script, picture );

		if(  frame < fade_frames  ) {
			const int weight = (frame + 1) * 256 / (fade_frames + 1);
			for(  size_t i = 0;  i < picture.size();  i++  ) {
				picture[i] = (uint8)((picture[i] * weight + last_picture[i] * (256 - weight)) >> 8);
			}
		}

		number++;
		if(  video_started  ) {
			if(  !video.write( &picture[0], picture.size() )  ) {
				error = "cannot write the video";
				return false;
			}
		}
		else {
			char suffix[32];
			sprintf( suffix, preview ? "_shot%02d.png" : "_%05d.png", preview ? shot_number : number );
			if(  !save_png( script, picture, name + suffix )  ) {
				error = "cannot write " + name + suffix;
				return false;
			}
		}
	}
	last_picture = picture;
	return true;
}


bool recorder_t::record( std::string &error )
{
	bool ok = preview  ||  !mp4  ||  start_video( error );
	for(  uint s = 0;  ok  &&  s < script.shots.size();  s++  ) {
		ok = record_shot( script.shots[s], s == 0, s + 1, error );
		if(  ok  ) {
			printf( "film: shot %u of %u done\n", s + 1, (uint)script.shots.size() );
			fflush( stdout );
		}
	}
	if(  video_started  &&  !ok  &&  error != "cannot write the video"  ) {
		// stopped or failed while ffmpeg still runs: do not encode the rest
		video.kill();
		dr_remove( get_temp( "_raw.mp4" ).c_str() );
		dr_remove( get_temp( "_log.txt" ).c_str() );
		dr_remove( (name + ".srt").c_str() );
		dr_remove( (name + film_t::LINES_SUFFIX).c_str() );
	}
	else if(  video_started  ) {
		std::string video_error;
		if(  !finish_video( video_error )  ) {
			error = ok  ||  error == "cannot write the video" ? video_error : error;
			ok = false;
		}
		if(  !ok  ) {
			// a part of a film cannot be used
			dr_remove( (name + ".mp4").c_str() );
			dr_remove( (name + ".srt").c_str() );
			dr_remove( (name + film_t::LINES_SUFFIX).c_str() );
		}
	}
	return ok;
}


// ---------------------------------------------------------------- main

const char *const film_t::STOPPED = "Recording was stopped.";
const char *const film_t::CAPTIONS_SUFFIX = "_jimaku.mp4";
const char *const film_t::CHAPTERS_SUFFIX = "_chapters.txt";
const char *const film_t::LINES_SUFFIX = "_serifu.txt";
const char *const film_t::BACKUP_SAVE = "_film_backup.sve";
const char *const film_t::OLD_BACKUP_SAVE = "_film_backup_old.sve";
std::string film_t::notes;


void film_t::add_note( const char *text )
{
	notes += std::string( translator::translate( text ) ) + "\n";
	child_process_t::print_line( (std::string( "film: " ) + text).c_str() );
}


bool film_t::get_size( const std::string &text, int &width, int &height, std::string &error )
{
	film_script_t script;
	if(  !parse_script( text, script, error )  ) {
		return false;
	}
	width = script.width;
	height = script.height;
	return true;
}


bool film_t::check( karte_t *welt, const std::string &text, std::string &error )
{
	film_script_t script;
	if(  !parse_script( text, script, error )  ) {
		return false;
	}
	bool same_map = true;
	for(  uint i = 0;  i < script.shots.size();  i++  ) {
		const shot_t &shot = script.shots[i];
		target_t target;
		if(  !shot.load.empty()  ) {
			same_map = false;
			if(  !is_own_pak( searchfolder_t::complete( shot.load, "sve" ) )  ) {
				return parse_error( error, shot.line, "cannot load " + shot.load );
			}
		}
		if(  !same_map  ) {
			continue;
		}
		if(  !find_target( welt, shot.at, target )  ) {
			return parse_error( error, shot.line, "cannot find " + shot.at );
		}
		const bool convoy = target.cnv.is_bound();
		if(  !shot.to.empty()  &&  !find_target( welt, shot.to, target )  ) {
			return parse_error( error, shot.line, "cannot find " + shot.to );
		}
		float ms;
		if(  !shot.wait.empty()  &&  !parse_number( shot.wait, 0, 600, ms )  ) {
			if(  !convoy  ) {
				return parse_error( error, shot.line, "this wait needs at=convoy:..." );
			}
			if(  shot.wait != "stop"  &&  !find_target( welt, shot.wait, target )  ) {
				return parse_error( error, shot.line, "cannot find " + shot.wait );
			}
		}
	}
	return true;
}


bool film_t::record( karte_t *welt, const std::string &text, const std::string &out, bool preview, std::string &error )
{
	film_script_t script;
	if(  !parse_script( text, script, error )  ) {
		return false;
	}
	if(  env_t::networkmode  ) {
		error = "not possible in network games";
		return false;
	}
	// the folder may have any name
	const size_t slash = out.find_last_of( "/\\" );
	if(  !is_safe_name( slash == std::string::npos ? out : out.substr( slash + 1 ) )  ) {
		error = "this file name is not allowed";
		return false;
	}
	const bool mp4 = ends_with( out, ".mp4" );

	const visual_fx_t::settings_t old_settings = visual_fx_t::get_settings();
	const int old_raster = get_tile_raster_width();
	viewport_t *viewport = welt->get_viewport();
	const koord old_pos = viewport->get_world_position();
	const sint16 old_x = viewport->get_x_off(), old_y = viewport->get_y_off();
	const convoihandle_t old_follow = viewport->get_follow_convoi();
	const sint32 old_autosave = env_t::autosave;
	const std::string old_filename = welt->get_settings().get_filename();
	const bool old_pause = welt->is_paused();
	env_t::autosave = 0;
	viewport->set_follow_convoi( convoihandle_t() );
	visual_fx_t::hide_ui( true );
	// no additional frames according to the real time
	intr_disable();

	bool restored = true;
	bool ok;
	{
		recorder_t recorder( welt, script, mp4 ? out.substr( 0, out.size() - 4 ) : out, preview, mp4 );
		ok = recorder.record( error );
		if(  ok  &&  recorder.has_lines()  &&  !recorder.has_voice()  ) {
			add_note( "The lines to speak are in the file _serifu.txt, their times in the file .srt." );
		}
		if(  ok  &&  recorder.has_voice()  ) {
			add_note( "Name the voice when you publish the film, e.g. \"VOICEVOX:Zundamon\"." );
		}
		if(  recorder.has_loaded  ) {
			// back to the own game
			const std::string backup = std::string( env_t::user_dir ) + SAVE_PATH_X + BACKUP_SAVE;
			restored = welt->load( backup.c_str() );
			if(  restored  ) {
				dr_remove( backup.c_str() );
				welt->get_settings().set_filename( old_filename.c_str() );
			}
			else {
				error = std::string( "cannot return to the own game, load " ) + BACKUP_SAVE;
				ok = false;
			}
			welt->set_pause( old_pause );
		}
	}

	visual_fx_t::film_hour = -1.0f;
	visual_fx_t::hide_ui( false );
	visual_fx_t::set_settings( old_settings );
	env_t::autosave = old_autosave;
	for(  int i = 0;  i < (int)lengthof(zoom_levels)  &&  get_tile_raster_width() != old_raster;  i++  ) {
		set_zoom_factor_safe( i );
	}
	viewport = welt->get_viewport();
	viewport->metrics_updated();
	if(  restored  ) {
		viewport->change_world_position( old_pos, old_x, old_y );
	}
	viewport->set_follow_convoi( old_follow.is_bound() ? old_follow : convoihandle_t() );
	welt->set_dirty();
	welt->reset_timer();
	return ok;
}
