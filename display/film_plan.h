/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef DISPLAY_FILM_PLAN_H
#define DISPLAY_FILM_PLAN_H


#include <string>
#include <vector>

#include "../simtypes.h"

class karte_t;
class player_t;


/// Explains the script language to an AI
#define FILM_SYNTAX \
	"The script has one line per shot, e.g.:\n" \
	"size 1280x720\n" \
	"fps 30\n" \
	"shot seconds=6 at=town:largest zoom=0.4-0.6 hour=15-17.5 text=\"Caption\"\n" \
	"shot seconds=8 at=convoy:best wait=town:largest zoom=2 scene=night fade=0.4 say=\"Spoken sentence.\"\n" \
	"at (needed) and to: town:, station:, convoy: with a name or number, or town:largest, station:busiest, " \
	"convoy:best, convoy:longest, convoy:train, convoy:ship, convoy:plane, convoy:road, or tile:x,y. " \
	"A convoy is followed; 'to' moves the camera from 'at' to it. Quote the whole value, if a name has blanks: at=\"town:New Town\". " \
	"zoom 0.125-4 (1 = original size, 0.4 = a whole town, 2 = a train; a-b changes it slowly), " \
	"move=x,y in tiles on the screen, speed = game speed, fade = seconds, hour = light of the day (a-b changes it). " \
	"look=tile:x,y keeps the camera at that place instead of following (with wait=: from when the convoy comes near). " \
	"chapter=\"Name\" names the chapter which starts with the shot (chapter=- for none; otherwise the caption). " \
	"wait = run the game unseen before the shot, either seconds, or 'stop' until the convoy of 'at' is at a station, " \
	"or until it is near a place like tile:x,y; only use places on its route. " \
	"text = caption, say = a line of the narration, also shown as caption (the shot gets long enough to speak it); use one of both. " \
	"stops=N ends the shot after N stations, announce=1 shows the names of the stations as captions, announce=voice makes them a part of the narration. " \
	"load=NAME loads another savegame before the shot, which stays for the next shots. " \
	"In text and say, {date} {year} {name} {town} {population} are replaced. " \
	"scene: mist, day, model, sunset, night, rain, fireworks, old; single effects with =0 or =1: " \
	"tint shadows sparkle glow clouds mist particles reflections shafts lights rain fireworks; " \
	"style = none, vivid, film, miniature, sepia. Lines of their own: 'captions 0' keeps the captions out of the picture (they are still in a .srt file), " \
	"'clips 1' also saves each shot as a film of its own, 'size 1080x1920' makes a portrait film, " \
	"'voice N' speaks the narration at once with the VOICEVOX speaker N, otherwise the player adds the voice later."


/**
 * Writes film scripts from a wish of the user, either alone or with an AI,
 * and records them.
 */
class film_plan_t
{
public:
	enum kind_t { MIXED = 0, MAP, EVENTS, GROWTH, JOURNEY, RANKING, SPOTTING, CHANGES, MAX_KINDS };

	struct request_t {
		std::string wish;   // free text
		int kind;
		int seconds;
		bool narration;
		bool use_ai;
		std::string saves;  // start of the names of the savegames for GROWTH
		bool preview;
		bool portrait; // 1080x1920 for short videos
		bool clips;    // each shot also as a film of its own
	};

	/// Everything interesting on the map as text
	static std::string get_facts( karte_t *welt, const std::string &saves );

	/// Without AI: finds names, places, times and moods in the wish. Each call gives another film.
	static std::string make_script( karte_t *welt, const request_t &request );

	/// The film is recorded by run_request() later, since recording may close all windows
	static void set_request( const request_t &request );
	static bool has_request();

	/// Films (without folder and extension) whose captions are not in the picture yet, the newest first
	static std::vector<std::string> get_films_without_captions();
	/// Opens the .srt file of a film in a text editor
	static bool edit_captions( const std::string &film );
	/// Puts the captions into one of these films, also with run_request()
	static void set_captions_request( const std::string &film );
	/// Changes after each request, since there may be new films
	static uint32 get_request_count();
	static void run_request( karte_t *welt );

	/// Compares the savegames starting with prefix, also with run_request()
	static void set_compare_request( const std::string &prefix );

	/// Savegames of this pak whose names start with start, the oldest first, at most max_count spread over the whole time
	static std::vector<std::string> get_saves( const std::string &start, uint max_count );
	/// All words which the wish understands, as a list for the player
	static std::string get_word_list();
	/// The name of the company without the names of the players in brackets
	static std::string get_company_name( const player_t *player );
};

#endif
