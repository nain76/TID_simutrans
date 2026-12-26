/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef DISPLAY_FILM_H
#define DISPLAY_FILM_H


#include <string>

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
public:
	/// Reads the size of the film, returns false if the script is not valid
	static bool get_size( const std::string &script, int &width, int &height, std::string &error );

	/**
	 * Runs the game and records all shots.
	 * @param out *.mp4 (needs the program ffmpeg), or the start of the names of numbered png files
	 * @param preview only save one png picture from the middle of each shot
	 * @param error set, if false is returned
	 */
	static bool record( karte_t *welt, const std::string &script, const std::string &out, bool preview, std::string &error );
};

#endif
