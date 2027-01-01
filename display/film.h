/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef DISPLAY_FILM_H
#define DISPLAY_FILM_H


#include <string>
#include <vector>

class karte_t;


/**
 * Records a film of the map from a short script, with one line for each shot:
 *
 *   size 1280x720
 *   fps 30
 *   shot seconds=6 at=town:largest zoom=0.5-0.8 hour=17-18.5 scene=sunset text="..."
 *   shot seconds=8 at=convoy:best zoom=1.2 scene=night fade=0.5
 *
 * The game time advances by the same amount for each picture, thus the film is
 * always smooth, no matter how long the computer needs to draw. The syntax is
 * explained in documentation/film.md.
 */
class film_t
{
private:
	static std::string notes;

public:
	static const char *const STOPPED;
	/// The narration as plain text, e.g. to add the voice later
	static const char *const LINES_SUFFIX;
	/// The same film with captions in the picture
	static const char *const CAPTIONS_SUFFIX;
	/// "0:00 Name" lines for the description of a video
	static const char *const CHAPTERS_SUFFIX;
	/// the longest film, as the sum of the seconds of the shots
	enum { MAX_SECONDS = 1800 };
	static const char *const BACKUP_SAVE;
	/// an earlier backup, which was still there when a new film started
	static const char *const OLD_BACKUP_SAVE;

	/// Reads the size of the film, returns false if the script is not valid
	static bool get_size( const std::string &script, int &width, int &height, std::string &error );

	/// Also tests, if everything in the script is on the map
	static bool check( karte_t *welt, const std::string &script, std::string &error );

	/**
	 * Runs the game and records all shots.
	 * @param out *.mp4 (needs the program ffmpeg), or the start of the names of numbered png files
	 * @param preview only save one png picture from the middle of each shot
	 * @param error set, if false is returned
	 */
	static bool record( karte_t *welt, const std::string &script, const std::string &out, bool preview, std::string &error );

	/// Makes NAME_jimaku.mp4 from NAME.mp4 and the captions in NAME.srt, which the user may have changed
	static bool add_captions( const std::string &name, std::string &error );

	/// Hints for the user since the last clear_notes()
	static const std::string &get_notes() { return notes; }
	static void add_note( const char *text );
	static void clear_notes() { notes.clear(); }

	/// Is this file in the folder for savegames, and uses it the loaded pak?
	static bool is_own_pak( const std::string &save );

	/// Runs film_helper.ps1, which asks an AI or VOICEVOX
	static bool run_helper( const std::vector<std::string> &arguments, const std::string &log_file );

	static bool read_file( const std::string &filename, std::string &text );
	static bool write_file( const std::string &filename, const std::string &text );
};

#endif
