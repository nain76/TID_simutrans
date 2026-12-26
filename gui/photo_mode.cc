/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include "photo_mode.h"

#include <string.h>

#include "simwin.h"
#include "components/gui_label.h"
#include "../simworld.h"
#include "../dataobj/translator.h"
#include "../display/visual_fx.h"


struct scene_t {
	const char *id;   // for scripts
	const char *name;
	visual_fx_t::settings_t settings;
};

// tint, shadows, sparkle, glow, clouds, mist, particles, reflections, shafts, lights, rain, fireworks, style, shadow strength, hour
static const scene_t scene_list[photo_mode_t::MAX_SCENES] =
{
	{ "mist", "Morning mist",    { true, true,  true,  false, false, true,  false, true,  true,  false, visual_fx_t::RAIN_OFF,    visual_fx_t::FIREWORKS_OFF,    visual_fx_t::STYLE_NONE,      40, 7 } },
	{ "day", "Clear day",       { true, true,  true,  false, true,  false, true,  true,  false, false, visual_fx_t::RAIN_OFF,    visual_fx_t::FIREWORKS_OFF,    visual_fx_t::STYLE_VIVID,     40, 11 } },
	{ "model", "Model landscape", { true, true,  true,  false, false, false, false, true,  false, false, visual_fx_t::RAIN_OFF,    visual_fx_t::FIREWORKS_OFF,    visual_fx_t::STYLE_MINIATURE, 45, 14 } },
	{ "sunset", "Sunset",          { true, true,  true,  false, false, false, false, true,  true,  false, visual_fx_t::RAIN_OFF,    visual_fx_t::FIREWORKS_OFF,    visual_fx_t::STYLE_NONE,      45, 18 } },
	{ "night", "Night view",      { true, true,  true,  true,  false, false, true,  true,  false, true,  visual_fx_t::RAIN_OFF,    visual_fx_t::FIREWORKS_OFF,    visual_fx_t::STYLE_NONE,      40, 22 } },
	{ "rain", "Rainy night",     { true, true,  true,  true,  false, false, false, true,  false, true,  visual_fx_t::RAIN_ALWAYS, visual_fx_t::FIREWORKS_OFF,    visual_fx_t::STYLE_NONE,      40, 22 } },
	{ "fireworks", "Fireworks",       { true, true,  true,  true,  false, false, false, true,  false, true,  visual_fx_t::RAIN_OFF,    visual_fx_t::FIREWORKS_ALWAYS, visual_fx_t::STYLE_NONE,      40, 21 } },
	{ "old", "Old photograph",  { true, true,  false, false, false, false, false, false, false, false, visual_fx_t::RAIN_OFF,    visual_fx_t::FIREWORKS_OFF,    visual_fx_t::STYLE_SEPIA,     40, 15 } }
};

// what the user had before choosing the first scene
static visual_fx_t::settings_t own_settings;
static bool has_own_settings = false;


bool photo_mode_t::get_scene( const char *id, visual_fx_t::settings_t &settings )
{
	for(  int i = 0;  i < MAX_SCENES;  i++  ) {
		if(  strcmp( scene_list[i].id, id ) == 0  ) {
			settings = scene_list[i].settings;
			return true;
		}
	}
	return false;
}


photo_mode_t::photo_mode_t() :
	gui_frame_t( translator::translate("Photo mode") )
{
	set_table_layout( 2, 0 );
	set_force_equal_columns( true );

	for(  int i = 0;  i < MAX_SCENES;  i++  ) {
		scenes[i].init( button_t::roundbox | button_t::flexible, scene_list[i].name );
		scenes[i].add_listener( this );
		add_component( scenes + i );
	}

	restore.init( button_t::roundbox | button_t::flexible, "Back to own settings" );
	restore.add_listener( this );
	add_component( &restore, 2 );

	hide.init( button_t::roundbox | button_t::flexible, "Hide all windows" );
	hide.set_tooltip( "Click or press ESC to return, space takes a picture." );
	hide.add_listener( this );
	add_component( &hide );

	take.init( button_t::roundbox | button_t::flexible, "Take a picture" );
	take.set_tooltip( "Saves only the map without windows and toolbars." );
	take.add_listener( this );
	add_component( &take );

	new_component_span<gui_label_t>( "Click or press ESC to return, space takes a picture.", 2 );

	reset_min_windowsize();
	set_windowsize( get_min_windowsize() );
}


void photo_mode_t::draw( scr_coord pos, scr_size size )
{
	restore.enable( has_own_settings );
	gui_frame_t::draw( pos, size );
}


bool photo_mode_t::action_triggered( gui_action_creator_t *comp, value_t )
{
	if(  comp == &hide  ) {
		visual_fx_t::hide_ui( true );
	}
	else if(  comp == &take  ) {
		visual_fx_t::request_photo();
	}
	else if(  comp == &restore  ) {
		if(  has_own_settings  ) {
			visual_fx_t::set_settings( own_settings );
			has_own_settings = false;
		}
	}
	else {
		for(  int i = 0;  i < MAX_SCENES;  i++  ) {
			if(  comp == scenes + i  ) {
				if(  !has_own_settings  ) {
					own_settings = visual_fx_t::get_settings();
					has_own_settings = true;
				}
				// not saved to the file, i.e. the next start uses the own settings again
				visual_fx_t::set_settings( scene_list[i].settings );
			}
		}
	}
	welt->set_dirty();
	return true;
}
