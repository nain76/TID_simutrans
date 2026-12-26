/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef GUI_PHOTO_MODE_H
#define GUI_PHOTO_MODE_H


#include "gui_frame.h"
#include "components/action_listener.h"
#include "components/gui_button.h"
#include "../display/visual_fx.h"


/**
 * Scenes for screenshots: sets all visual effects with one click, hides all
 * windows and toolbars, and saves a picture of the map.
 */
class photo_mode_t : public gui_frame_t, private action_listener_t
{
public:
	enum { MAX_SCENES = 8 };

private:
	button_t scenes[MAX_SCENES];
	button_t restore, hide, take;

public:
	photo_mode_t();

	/// @returns false if there is no scene with this (English, short) name
	static bool get_scene( const char *id, visual_fx_t::settings_t &settings );

	void draw( scr_coord pos, scr_size size ) OVERRIDE;
	bool action_triggered( gui_action_creator_t *comp, value_t v ) OVERRIDE;
};

#endif
