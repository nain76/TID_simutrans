/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef DISPLAY_FILM_COMPARE_H
#define DISPLAY_FILM_COMPARE_H


#include <map>
#include <string>
#include <vector>

class karte_t;


/**
 * Compares savegames taken at different times (like the daily snapshots of a server):
 * a short summary of each, and the changes as places worth a film.
 * The summaries are kept in save/_film_summary, so each savegame is loaded only once.
 */
class film_compare_t
{
public:
	enum load_t {
		NO_LOAD,     ///< only use the stored summaries
		KEEP_GAME,   ///< load the savegames without summary, then the own game again
		LEAVE_LAST   ///< load them, and stay in the last one (command line)
	};

	/// One line of a comparison
	struct change_t {
		float score;
		std::string kind; ///< halt, closed, line, company, convoys, town, new_town, use, best
		std::string at, load, from, text;
	};

	/// The game now as lines of tab separated fields
	static std::string summarize( karte_t *welt );

	/**
	 * Compares the savegames whose names start with prefix, at most 24 spread over the whole time.
	 * Writes the result to screenshot/<prefix>compare.txt.
	 * @return the comparison, empty with error set
	 */
	static std::string compare( karte_t *welt, const std::string &prefix, load_t load, std::string &error );

	/// The changes of a comparison, the most interesting first
	static std::vector<change_t> read_changes( const std::string &comparison );
	/// The savegames of a comparison, the oldest first, with their dates as text
	static std::vector<std::pair<std::string, std::string> > read_saves( const std::string &comparison );

	/// The best changes of a comparison as translated lines for a message
	static std::string get_best( const std::string &comparison, unsigned count );

	static const char *const SUFFIX;
};

#endif
