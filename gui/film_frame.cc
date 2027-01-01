/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include "film_frame.h"

#include "simwin.h"
#include "messagebox.h"
#include "components/gui_divider.h"
#include "components/gui_label.h"
#include "../simworld.h"
#include "../dataobj/environment.h"
#include "../dataobj/translator.h"
#include "../display/film_plan.h"


// kept until the end of the game, since recording a growth film closes all windows
static char wish_text[1024] = "";
static char saves_text[128] = "";
static sint32 film_seconds = 30;
static int film_kind = 0;
static bool film_narration = false, film_use_ai = false, film_portrait = false, film_clips = false;

static const char *kinds[film_plan_t::MAX_KINDS] = { "film_kind_mixed", "film_kind_map", "film_kind_events", "film_kind_growth", "film_kind_journey", "film_kind_ranking", "film_kind_spotting", "film_kind_changes" };

film_frame_t::film_frame_t() :
	gui_frame_t( translator::translate("Record a film") )
{
	set_table_layout( 2, 0 );

	new_component_span<gui_label_t>( "What should the film show? (may be empty)", 2 );
	wish.set_text( wish_text, sizeof(wish_text) );
	add_component( &wish, 2 );

	words.init( button_t::roundbox | button_t::flexible, "Words for the wish" );
	words.set_tooltip( "Shows all words which the film understands. Names of towns, stations, companies and convoys also work." );
	words.add_listener( this );
	add_component( &words, 2 );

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

	compare.init( button_t::roundbox | button_t::flexible, "Compare the savegames" );
	compare.set_tooltip( "Compares the savegames which start with this name, and lists what changed (new stations, lines, growing towns) as ideas for a film." );
	compare.add_listener( this );
	add_component( &compare, 2 );

	narration.init( button_t::square_state, "Write lines for a narration" );
	narration.set_tooltip( "The shots get long enough to speak them, and the lines are also saved as text. Add the voice later." );
	narration.pressed = film_narration;
	narration.add_listener( this );
	add_component( &narration, 2 );

	portrait.init( button_t::square_state, "Portrait for short videos" );
	portrait.set_tooltip( "1080x1920, for YouTube Shorts and similar." );
	portrait.pressed = film_portrait;
	portrait.add_listener( this );
	add_component( &portrait, 2 );

	clips.init( button_t::square_state, "Also each shot as a clip" );
	clips.set_tooltip( "Saves each shot as a film of its own (film0001_clip01.mp4 ...), to use them in a video editor." );
	clips.pressed = film_clips;
	clips.add_listener( this );
	add_component( &clips, 2 );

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

	new_component_span<gui_divider_t>( 2 );
	new_component_span<gui_label_t>( "Add captions to a film", 2 );
	add_component( &films, 2 );
	edit_captions.init( button_t::roundbox | button_t::flexible, "Change the captions" );
	edit_captions.set_tooltip( "Opens the texts in a text editor. Change only the texts, save them, then add the captions." );
	edit_captions.add_listener( this );
	add_component( &edit_captions );
	add_captions.init( button_t::roundbox | button_t::flexible, "Add the captions" );
	add_captions.set_tooltip( "Makes a second film with the captions in the picture. The film without them stays." );
	add_captions.add_listener( this );
	add_component( &add_captions );
	update_films();

	reset_min_windowsize();
	set_windowsize( get_min_windowsize() );
	set_resizemode( horizontal_resize );
	set_focus( &wish );
}


void film_frame_t::update_films()
{
	request_count = film_plan_t::get_request_count();
	// the elements use the texts in film_names
	films.clear_elements();
	film_names = film_plan_t::get_films_without_captions();
	for(  uint i = 0;  i < film_names.size();  i++  ) {
		films.new_component<gui_scrolled_list_t::const_text_scrollitem_t>( film_names[i].c_str(), SYSCOL_TEXT );
	}
	if(  film_names.empty()  ) {
		films.new_component<gui_scrolled_list_t::const_text_scrollitem_t>( translator::translate( "No film without captions" ), SYSCOL_TEXT );
	}
	films.set_selection( 0 );
	add_captions.enable( !film_names.empty() );
	edit_captions.enable( !film_names.empty() );
}


void film_frame_t::draw( scr_coord pos, scr_size size )
{
	if(  request_count != film_plan_t::get_request_count()  ) {
		update_films();
	}
	gui_frame_t::draw( pos, size );
}


bool film_frame_t::action_triggered( gui_action_creator_t *comp, value_t v )
{
	if(  comp == &kind  ) {
		film_kind = clamp( (int)v.i, 0, film_plan_t::MAX_KINDS - 1 );
	}
	else if(  comp == &seconds  ) {
		film_seconds = v.i;
	}
	else if(  comp == &narration  ) {
		film_narration = narration.pressed = !narration.pressed;
	}
	else if(  comp == &edit_captions  ) {
		const int i = films.get_selection();
		if(  i >= 0  &&  i < (int)film_names.size()  &&  !film_plan_t::edit_captions( film_names[i] )  ) {
			create_win( new news_img( "No text editor was found." ), w_info, magic_none );
		}
	}
	else if(  comp == &add_captions  ) {
		const int i = films.get_selection();
		if(  i >= 0  &&  i < (int)film_names.size()  ) {
			film_plan_t::set_captions_request( film_names[i] );
		}
	}
	else if(  comp == &words  ) {
		create_win( new news_img( film_plan_t::get_word_list().c_str() ), w_info, magic_none );
	}
	else if(  comp == &compare  ) {
		if(  saves_text[0] == 0  ) {
			create_win( new news_img( "Write the start of the names of the savegames first." ), w_info, magic_none );
			return true;
		}
		film_plan_t::set_compare_request( saves_text );
	}
	else if(  comp == &use_ai  ) {
		film_use_ai = use_ai.pressed = !use_ai.pressed;
	}
	else if(  comp == &portrait  ) {
		film_portrait = portrait.pressed = !portrait.pressed;
	}
	else if(  comp == &clips  ) {
		film_clips = clips.pressed = !clips.pressed;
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
		request.saves = saves_text;
		request.preview = comp == &preview;
		request.portrait = film_portrait;
		request.clips = film_clips;
		film_plan_t::set_request( request );
	}
	return true;
}
