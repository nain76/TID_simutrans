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
class planquadrat_t;

/**
 * Optional eye candy for the main map view: light colour depending on the time
 * of the day, drop shadows, sparkling water, glowing lights, shadows of clouds,
 * morning mist, seasonal particles, reflections, light shafts, rain, lights
 * of vehicles and streets, fireworks and picture styles.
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
	static bool night_glow;       ///< soft light around bright windows and lamps at night
	static bool cloud_shadows;    ///< shadows of clouds, which move over the map at day
	static bool morning_mist;     ///< mist near water at dawn
	static bool particles;        ///< petals in spring, fireflies in summer, leaves in autumn, snow in winter
	static bool reflections;      ///< buildings, trees and ships are mirrored in the water
	static bool light_shafts;     ///< beams of light in the morning and evening
	static bool lights;           ///< head lights of vehicles and street lamps
	static sint32 fireworks;      ///< see fireworks_mode_t
	static sint32 rain;           ///< see rain_mode_t
	static sint32 picture_style;  ///< see picture_style_t
	static sint32 shadow_strength; ///< darkness of the shadows in percent
	static sint32 fixed_hour;      ///< 0..23: always show the light of this hour, -1: follow the game clock
	/// @}

	enum rain_mode_t { RAIN_OFF, RAIN_SOMETIMES, RAIN_ALWAYS, MAX_RAIN_MODES };
	enum fireworks_mode_t { FIREWORKS_OFF, FIREWORKS_SUMMER, FIREWORKS_ALWAYS, MAX_FIREWORKS_MODES };
	enum picture_style_t { STYLE_NONE, STYLE_VIVID, STYLE_FILM, STYLE_MINIATURE, STYLE_SEPIA, MAX_PICTURE_STYLES };

	enum { MIN_SHADOW_STRENGTH = 10, MAX_SHADOW_STRENGTH = 80 };

	/// reads/writes the settings from/to the user directory
	static void load_settings();
	static void save_settings();

	/// all settings at once, for the scenes of the photo mode
	struct settings_t {
		bool time_tint, shadows, water_sparkle, night_glow, cloud_shadows, morning_mist, particles, reflections, light_shafts, lights;
		sint32 rain, fireworks, picture_style, shadow_strength, fixed_hour;
	};
	static settings_t get_settings();
	static void set_settings(const settings_t &s);
	/// changes with each call of set_settings()
	static uint32 get_settings_revision() { return settings_revision; }

	/// @name photo mode: only the map is visible
	/// @{
	static bool is_ui_hidden() { return ui_hidden; }
	static void hide_ui(bool yesno);
	/// time of the light while a film is recorded, otherwise -1; more precise than fixed_hour
	static float film_hour;
	static bool is_photo_requested() { return photo_requested; }
	/// saves a picture without any windows after the next frame
	static void request_photo();
	/// @}

	/**
	 * Sets up everything for the next frame. Must be called before any drawing
	 * thread is started.
	 * @returns true if the light was set here, i.e. display_day_night_shift() must not be called
	 */
	static bool begin_frame(karte_t *welt);

	/// must be called after the main view was drawn by all threads; adds the glow of lights and the picture style
	static void end_frame();

	static bool shadows_active() { return shadows_on; }
	static bool water_active() { return water_on; }
	static bool reflections_active() { return reflections_on; }
	static bool lights_active() { return lights_on; }
	static bool overlay_active() { return overlay_on; }

	/// true, if the area outside of the map must be cleared in each frame, since effects are drawn over it
	static bool needs_background() { return overlay_on  ||  glow_on  ||  style_on  ||  fireworks_on; }

	/// draws glints on the water tile at @p k
	static void display_water(scr_coord_val xpos, scr_coord_val ypos, koord k, bool dirty  CLIP_NUM_DEF);

	/// Draws wet roads and everything mirrored in water and roads. To be called before display_shadows(), same parameters.
	static void display_reflections(karte_t *welt, scr_coord_val lt_x, scr_coord_val w, sint16 y_min, sint16 y_max  CLIP_NUM_DEF);

	/**
	 * Draws the shadows onto the ground. To be called after all ground and before all objects.
	 * @param lt_x,w horizontal range to process
	 * @param y_min,y_max range of tile rows, as in main_view_t::display_region()
	 */
	static void display_shadows(karte_t *welt, scr_coord_val lt_x, scr_coord_val w, sint16 y_min, sint16 y_max  CLIP_NUM_DEF);

	/// Brightens the ground around street lamps and in front of vehicles. To be called after display_shadows(), same parameters.
	static void display_lights(karte_t *welt, scr_coord_val lt_x, scr_coord_val w, sint16 y_min, sint16 y_max  CLIP_NUM_DEF);

	/// Draws the lamps themselves. To be called after the objects of the tile were drawn.
	static void display_lamps(const planquadrat_t *plan, scr_coord_val xpos, scr_coord_val ypos  CLIP_NUM_DEF);

	/// Draws shadows of clouds, mist, light shafts, rain and particles over everything. Parameters as for display_shadows().
	static void display_overlay(karte_t *welt, scr_coord_val lt_x, scr_coord_val w, sint16 y_min, sint16 y_max  CLIP_NUM_DEF);

	/// darkens @p count pixels, which start at @p offset in the framebuffer, where they are in the shadow
	static void shade_pixels(PIXVAL *dest, size_t offset, int count);

private:
	static bool shadows_on;
	static bool water_on;
	static bool overlay_on;
	static bool glow_on;
	static bool reflections_on;
	static bool style_on;
	static bool lights_on;
	static bool fireworks_on;
	static bool ui_hidden;
	static bool photo_requested;
	static uint32 settings_revision;
};

#endif
