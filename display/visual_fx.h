/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef DISPLAY_VISUAL_FX_H
#define DISPLAY_VISUAL_FX_H


#include "simgraph.h"
#include "scr_coord.h"

class karte_t;
class koord;

/**
 * Optional eye candy for the main map view: light colour depending on the time
 * of the day, drop shadows and sparkling water.
 *
 * Everything here is purely local and cosmetic. No game state is modified and no
 * synchronised random numbers are used, so savegames and network games are not
 * affected. The settings live in their own file in the user directory, since any
 * change to settings.xml would require a new savegame version.
 */
class visual_fx_t
{
public:
	/// @name user settings
	/// @{
	static bool time_tint;        ///< colour the light depending on the hour
	static bool shadows;          ///< drop shadows of buildings, trees and vehicles
	static bool water_sparkle;    ///< glints on water
	static sint32 shadow_strength; ///< darkness of the shadows in percent
	static sint32 fixed_hour;      ///< 0..23: always show the light of this hour, -1: follow the game clock
	/// @}

	enum { MIN_SHADOW_STRENGTH = 10, MAX_SHADOW_STRENGTH = 80 };

	/// reads/writes the settings from/to the user directory
	static void load_settings();
	static void save_settings();

	/**
	 * Sets up everything for the next frame. Must be called before any drawing
	 * thread is started.
	 * @returns true if the light was set here, i.e. display_day_night_shift() must not be called
	 */
	static bool begin_frame(karte_t *welt);

	/// must be called after the main view was drawn
	static void end_frame();

	static bool shadows_active() { return shadows_on; }
	static bool water_active() { return water_on; }

	/// draws glints on the water tile at @p k
	static void display_water(scr_coord_val xpos, scr_coord_val ypos, koord k, bool dirty  CLIP_NUM_DEF);

	/**
	 * Draws the shadows onto the ground. To be called after all ground and before all objects.
	 * @param lt_x,w horizontal range to process
	 * @param y_min,y_max range of tile rows, as in main_view_t::display_region()
	 */
	static void display_shadows(karte_t *welt, scr_coord_val lt_x, scr_coord_val w, sint16 y_min, sint16 y_max  CLIP_NUM_DEF);

	/// darkens @p count pixels, which start at @p offset in the framebuffer, where they are in the shadow
	static void shade_pixels(PIXVAL *dest, size_t offset, int count);

private:
	static bool shadows_on;
	static bool water_on;
};

#endif
