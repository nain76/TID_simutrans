/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include "film_frame.h"

#include "simwin.h"
#include "messagebox.h"
#include "components/gui_label.h"
#include "../simworld.h"
#include "../dataobj/environment.h"
#include "../dataobj/translator.h"
#include "../display/film_plan.h"


// kept until the end of the game, since recording a growth film closes all windows
static char wish_text[1024] = "";
static char saves_text[128] = "";
static sint32 film_seconds = 30;
static int film_kind = 0, film_speaker = 0;
static bool film_narration = false, film_use_ai = false;

static const char *kinds[film_plan_t::MAX_KINDS] = { "film_kind_mixed", "film_kind_map", "film_kind_events", "film_kind_growth", "film_kind_journey" };

// the names of the usual voices of VOICEVOX
static const struct { int id; const char *name; } speakers[] = {
	{ 3, "VOICEVOX: Zundamon" }, { 2, "VOICEVOX: Shikoku Metan" }, { 8, "VOICEVOX: Kasukabe Tsumugi" }, { 13, "VOICEVOX: Aoyama Ryusei" }
};


film_frame_t::film_frame_t() :
	gui_frame_t( translator::translate("Record a film") )
{
	set_table_layout( 2, 0 );

	new_component_span<gui_label_t>( "What should the film show? (may be empty)", 2 );
	wish.set_text( wish_text, sizeof(wish_text) );
	add_component( &wish, 2 );

	new_component<gui_label_t>( "Kind of film" );
	for(  int i = 0;  i < film_plan_t::MAX_KINDS;  i++  ) {
		kind.new_component<gui_scrolled_list_t::const_text_scrollitem_t>( translator::translate( kinds[i] ), SYSCOL_TEXT );
	}
	kind.set_selection( film_kind );
	kind.add_listener( this );
	add_component( &kind );

	new_component<gui_label_t>( "Length in seconds" );
	seconds.init( film_seconds, 5, 600, 5, false );
	seconds.add_listener( this );
	add_component( &seconds );

	new_component<gui_label_t>( "Savegames for growth start with" );
	saves.set_text( saves_text, sizeof(saves_text) );
	add_component( &saves );

	narration.init( button_t::square_state, "Narration" );
	narration.set_tooltip( "Spoken by VOICEVOX, if this program is running, otherwise only captions." );
	narration.pressed = film_narration;
	narration.add_listener( this );
	add_component( &narration );
	for(  uint i = 0;  i < lengthof(speakers);  i++  ) {
		speaker.new_component<gui_scrolled_list_t::const_text_scrollitem_t>( translator::translate( speakers[i].name ), SYSCOL_TEXT );
	}
	speaker.set_selection( film_speaker );
	speaker.add_listener( this );
	add_component( &speaker );

	use_ai.init( button_t::square_state, "Let an AI write the script" );
	use_ai.set_tooltip( "Sends your text and the names and numbers of towns, stations, convoys and news to Claude." );
	use_ai.pressed = film_use_ai;
	use_ai.add_listener( this );
	add_component( &use_ai, 2 );

	preview.init( button_t::roundbox | button_t::flexible, "Only pictures" );
	preview.set_tooltip( "Saves one picture of each shot to test the film." );
	preview.add_listener( this );
	add_component( &preview );

	record.init( button_t::roundbox | button_t::flexible, "Record" );
	record.add_listener( this );
	add_component( &record );

	new_component_span<gui_label_t>( "ESC stops the recording.", 2 );

	reset_min_windowsize();
	set_windowsize( get_min_windowsize() );
	set_resizemode( horizontal_resize );
	set_focus( &wish );
}


bool film_frame_t::action_triggered( gui_action_creator_t *comp, value_t v )
{
	if(  comp == &kind  ) {
		film_kind = clamp( (int)v.i, 0, film_plan_t::MAX_KINDS - 1 );
	}
	else if(  comp == &speaker  ) {
		film_speaker = clamp( (int)v.i, 0, (int)lengthof(speakers) - 1 );
	}
	else if(  comp == &seconds  ) {
		film_seconds = v.i;
	}
	else if(  comp == &narration  ) {
		film_narration = narration.pressed = !narration.pressed;
	}
	else if(  comp == &use_ai  ) {
		film_use_ai = use_ai.pressed = !use_ai.pressed;
	}
	else if(  comp == &preview  ||  comp == &record  ) {
		if(  env_t::networkmode  ) {
			create_win( new news_img( "not possible in network games" ), w_info, magic_none );
			return true;
		}
		film_plan_t::request_t request;
		request.wish = wish_text;
		request.kind = film_kind;
		request.seconds = seconds.get_value();
		request.narration = film_narration;
		request.use_ai = film_use_ai;
		request.voice = speakers[film_speaker].id;
		request.saves = saves_text;
		request.preview = comp == &preview;
		film_plan_t::set_request( request );
	}
	return true;
}
