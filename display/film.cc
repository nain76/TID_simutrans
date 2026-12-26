/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include "film.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <signal.h>
#endif
#include <vector>

#include "simgraph.h"
#include "viewport.h"
#include "visual_fx.h"
#include "../simcity.h"
#include "../simconvoi.h"
#include "../simhalt.h"
#include "../simintr.h"
#include "../simworld.h"
#include "../dataobj/environment.h"
#include "../gui/photo_mode.h"
#include "../io/raw_image.h"
#include "../sys/simsys.h"
#include "../utils/simrandom.h"
#include "../vehicle/simvehicle.h"

#ifdef _WIN32
#define popen _popen
#define pclose _pclose
#define PIPE_MODE "wb"
#else
#define PIPE_MODE "w"
#endif


struct shot_t {
	int line;
	float seconds;
	std::string at, to, wait;
	float zoom[2];
	float hour[2];
	float move[2]; // tiles to the right and down on the screen
	float speed;
	float fade;
	std::string text;
	visual_fx_t::settings_t fx;
};

struct film_script_t {
	int width, height, fps;
	std::vector<shot_t> shots;
};

/// position on the endless map picture, 1.0 is the width of a tile
struct view_pos_t {
	float x, y;
};

struct target_t {
	convoihandle_t cnv;
	view_pos_t pos;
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
			if(  name == "best"  ) {
				value = cnv->get_jahresgewinn();
			}
			else if(  name == "longest"  ) {
				value = cnv->get_vehicle_count();
			}
			else {
				if(  n == number  ||  name == cnv->get_name()  ) {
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
	const float raster = get_base_tile_raster_width() * zoom * script.height / 720.0f;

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
	return !name.empty()  &&  name[0] != '-'  &&  name.find_first_of( "\"'`$%!^&|<>;*?\n\r" ) == std::string::npos;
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


/// @returns false if there are no captions
static bool write_captions( const film_script_t &script, const std::string &filename )
{
	std::string text;
	float time = 0;
	int n = 0;
	for(  uint i = 0;  i < script.shots.size();  i++  ) {
		const shot_t &shot = script.shots[i];
		if(  !shot.text.empty()  ) {
			const float margin = fminf( 0.4f, shot.seconds * 0.1f );
			char number[16];
			sprintf( number, "%d\n", ++n );
			text += number + get_srt_time( time + margin ) + " --> " + get_srt_time( time + shot.seconds - margin ) + "\n" + shot.text + "\n\n";
		}
		time += shot.seconds;
	}
	if(  n == 0  ) {
		return false;
	}
	FILE *file = dr_fopen( filename.c_str(), "wb" );
	if(  file == NULL  ) {
		return false;
	}
	fwrite( text.c_str(), 1, text.size(), file );
	fclose( file );
	return true;
}


static FILE *open_video( const film_script_t &script, const std::string &out )
{
	char buf[256];
	sprintf( buf, "ffmpeg -y -loglevel error -f rawvideo -pix_fmt rgb24 -s %dx%d -r %d -i - ", script.width, script.height, script.fps );
	std::string command = buf;

	const std::string captions = out.substr( 0, out.size() - 4 ) + ".srt";
	if(  write_captions( script, captions )  ) {
		// inside of a filter, the colon after a drive letter needs a backslash
		std::string name;
		for(  size_t i = 0;  i < captions.size();  i++  ) {
			if(  captions[i] == ':'  ) {
				name += "\\\\:";
			}
			else if(  strchr( "[],", captions[i] )  ) {
				name += std::string( "\\\\" ) + captions[i];
			}
			else {
				name += captions[i] == '\\' ? '/' : captions[i];
			}
		}
		command += "-vf \"subtitles=" + name + "\" ";
	}
	command += "-c:v libx264 -crf 18 -pix_fmt yuv420p -movflags +faststart \"" + out + "\"";
	return popen( command.c_str(), PIPE_MODE );
}


static bool save_png( const film_script_t &script, const std::vector<uint8> &picture, const std::string &filename )
{
	raw_image_t image( script.width, script.height, raw_image_t::FMT_RGB888 );
	for(  int y = 0;  y < script.height;  y++  ) {
		memcpy( image.access_pixel( 0, y ), &picture[(size_t)y * script.width * 3], script.width * 3 );
	}
	return image.write_png( filename.c_str() );
}


// ---------------------------------------------------------------- main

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


/**
 * Runs the game without recording: either for some seconds, or until the
 * convoy of this shot comes near to the given place.
 */
static bool wait_for_shot( karte_t *welt, const shot_t &shot, const target_t &target, std::string &error )
{
	// ten minutes at normal speed
	static const float MAX_WAIT_MS = 600000.0f;
	// towns and stations are larger than one tile
	const float near_tiles = shot.wait.compare( 0, 5, "tile:" ) == 0 ? 3.0f : 8.0f;

	float ms;
	if(  parse_number( shot.wait, 0, MAX_WAIT_MS / 1000.0f, ms )  ) {
		for(  ms *= 1000.0f;  ms > 0;  ms -= 200.0f  ) {
			advance_game( welt, fminf( ms, 200.0f ), false );
		}
		return true;
	}
	target_t place;
	if(  !find_target( welt, shot.wait, place )  ) {
		return parse_error( error, shot.line, "cannot find " + shot.wait );
	}
	if(  !target.cnv.is_bound()  ) {
		return parse_error( error, shot.line, "wait for a place needs at=convoy:..." );
	}
	for(  ms = 0;  ms < MAX_WAIT_MS;  ms += 200.0f  ) {
		if(  is_on_map( target.cnv )  &&  get_distance( get_convoi_pos( target.cnv ), place.pos ) <= near_tiles  ) {
			return true;
		}
		advance_game( welt, 200.0f, false );
		if(  !target.cnv.is_bound()  ) {
			break;
		}
	}
	return parse_error( error, shot.line, shot.at + " does not come to " + shot.wait );
}


static bool record_shots( karte_t *welt, const film_script_t &script, FILE *video, const std::string &out, bool preview, std::string &error )
{
	std::vector<uint8> picture( (size_t)script.width * script.height * 3 ), last_picture;
	int number = 0;

	for(  uint s = 0;  s < script.shots.size();  s++  ) {
		const shot_t &shot = script.shots[s];
		target_t from, to;
		if(  !find_target( welt, shot.at, from )  ) {
			return parse_error( error, shot.line, "cannot find " + shot.at );
		}
		if(  !shot.wait.empty()  ) {
			// "best" etc. may be another convoy later, so keep the one found above
			if(  !wait_for_shot( welt, shot, from, error )  ) {
				return false;
			}
			if(  is_on_map( from.cnv )  ) {
				from.pos = get_convoi_pos( from.cnv );
			}
		}
		if(  !shot.to.empty()  &&  !find_target( welt, shot.to, to )  ) {
			return parse_error( error, shot.line, "cannot find " + shot.to );
		}
		visual_fx_t::set_settings( shot.fx );
		welt->set_dirty();

		const int frames = max( 1, (int)(shot.seconds * script.fps + 0.5f) );
		const int fade_frames = s > 0  &&  !preview ? min( frames, (int)(shot.fade * script.fps + 0.5f) ) : 0;
		view_pos_t offset = { 0, 0 };
		view_pos_t follow = from.pos;

		for(  int frame = 0;  frame < frames;  frame++  ) {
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
			}
			if(  !shown  ) {
				continue;
			}

			view_pos_t pos = follow;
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
			if(  video  ) {
				if(  fwrite( &picture[0], 1, picture.size(), video ) != picture.size()  ) {
					error = "cannot write the video, is the program ffmpeg installed?";
					return false;
				}
			}
			else {
				char suffix[32];
				sprintf( suffix, preview ? "_shot%02d.png" : "_%05d.png", number );
				if(  !save_png( script, picture, out + suffix )  ) {
					error = "cannot write " + out + suffix;
					return false;
				}
			}
		}
		last_picture = picture;
		printf( "film: shot %u of %u done\n", s + 1, (uint)script.shots.size() );
		fflush( stdout );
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
	if(  !is_safe_name( out )  ) {
		error = "this file name is not allowed";
		return false;
	}
	std::string name = out;
	const bool mp4 = ends_with( out, ".mp4" );
	if(  preview  &&  mp4  ) {
		name = out.substr( 0, out.size() - 4 );
	}

	FILE *video = NULL;
#ifndef _WIN32
	void (*const old_handler)(int) = signal( SIGPIPE, SIG_IGN );
#endif
	if(  mp4  &&  !preview  ) {
		video = open_video( script, out );
		if(  video == NULL  ) {
			error = "cannot start ffmpeg";
			return false;
		}
	}

	const visual_fx_t::settings_t old_settings = visual_fx_t::get_settings();
	const int old_raster = get_tile_raster_width();
	viewport_t *viewport = welt->get_viewport();
	const koord old_pos = viewport->get_world_position();
	const sint16 old_x = viewport->get_x_off(), old_y = viewport->get_y_off();
	const convoihandle_t old_follow = viewport->get_follow_convoi();
	const sint32 old_autosave = env_t::autosave;
	env_t::autosave = 0;
	viewport->set_follow_convoi( convoihandle_t() );
	visual_fx_t::hide_ui( true );
	// no additional frames according to the real time
	intr_disable();

	bool ok = record_shots( welt, script, video, name, preview, error );

	visual_fx_t::film_hour = -1.0f;
	visual_fx_t::hide_ui( false );
	visual_fx_t::set_settings( old_settings );
	env_t::autosave = old_autosave;
	for(  int i = 0;  i < (int)lengthof(zoom_levels)  &&  get_tile_raster_width() != old_raster;  i++  ) {
		set_zoom_factor_safe( i );
	}
	viewport->metrics_updated();
	viewport->change_world_position( old_pos, old_x, old_y );
	viewport->set_follow_convoi( old_follow );
	welt->set_dirty();
	welt->reset_timer();

	if(  video  &&  pclose( video ) != 0  &&  ok  ) {
		error = "ffmpeg reported an error, is it installed?";
		ok = false;
	}
	if(  video  &&  !ok  ) {
		// a part of a film cannot be used
		dr_remove( out.c_str() );
		dr_remove( (out.substr( 0, out.size() - 4 ) + ".srt").c_str() );
	}
#ifndef _WIN32
	signal( SIGPIPE, old_handler );
#endif
	return ok;
}
