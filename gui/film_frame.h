/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef GUI_FILM_FRAME_H
#define GUI_FILM_FRAME_H


#include <string>
#include <vector>

#include "gui_frame.h"
#include "components/action_listener.h"
#include "components/gui_button.h"
#include "components/gui_combobox.h"
#include "components/gui_numberinput.h"
#include "components/gui_textinput.h"


/**
 * Records a film of the map from a wish in own words
 */
class film_frame_t : public gui_frame_t, private action_listener_t
{
private:
	gui_textinput_t wish, saves;
	gui_combobox_t kind, films;
	gui_numberinput_t seconds;
	button_t words, compare, narration, use_ai, portrait, clips, preview, record, edit_captions, add_captions;
	std::vector<std::string> film_names;
	uint32 request_count;

	void update_films();

public:
	film_frame_t();

	void draw( scr_coord pos, scr_size size ) OVERRIDE;

	bool action_triggered( gui_action_creator_t *comp, value_t v ) OVERRIDE;
};

#endif
