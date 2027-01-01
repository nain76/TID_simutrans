/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef DISPLAY_FILM_COMPARE_H
#define DISPLAY_FILM_COMPARE_H


#include <string>

class karte_t;


/**
 * Compares savegames taken at different times (like the daily snapshots of a server):
 * a short summary of each, and the changes as places worth a film.
 * The summaries are kept in save/_film_summary, so each savegame is loaded only once.
 */
class film_compare_t
{
public:
	/// The game now as lines of tab separated fields
	static std::string summarize( karte_t *welt );

	/**
	 * Compares the savegames whose names start with prefix, at most 24 spread over the whole time.
	 * Writes the result to screenshot/<prefix>compare.txt.
	 * @param keep_game false: the game afterwards is the last loaded one (for the command line)
	 * @return the comparison, empty with error set
	 */
	static std::string compare( karte_t *welt, const std::string &prefix, bool keep_game, std::string &error );

	/// The best changes of a comparison as translated lines for a message
	static std::string get_best( const std::string &comparison, unsigned count );

	static const char *const SUFFIX;
};

#endif
