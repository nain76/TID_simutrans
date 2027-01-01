/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include "film_compare.h"

#include <algorithm>
#include <map>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <vector>

#include "film.h"
#include "film_plan.h"
#include "../pathes.h"
#include "../simcity.h"
#include "../simconvoi.h"
#include "../simhalt.h"
#include "../simline.h"
#include "../simversion.h"
#include "../simworld.h"
#include "../dataobj/environment.h"
#include "../dataobj/schedule.h"
#include "../dataobj/translator.h"
#include "../player/simplay.h"
#include "../sys/child_process.h"
#include "../sys/simsys.h"
#include "../vehicle/simvehicle.h"


const char *const film_compare_t::SUFFIX = "compare.txt";


// ---------------------------------------------------------------- summary

/// no tabs or line ends in the fields
static std::string field( const char *text )
{
	std::string result = text ? text : "";
	for(  size_t i = 0;  i < result.size();  i++  ) {
		if(  result[i] == '\t'  ||  result[i] == '\n'  ||  result[i] == '\r'  ) {
			result[i] = ' ';
		}
	}
	return result;
}


static std::string number( sint64 n )
{
	char buf[32];
	sprintf( buf, "%lld", (long long)n );
	return buf;
}


std::string film_compare_t::summarize( karte_t *welt )
{
	std::string text = "date\t" + number( welt->get_current_month() / 12 ) + "\t" + number( welt->get_current_month() % 12 + 1 ) + "\n";

	// convoys and the best of them
	std::map<int, int> convoys;
	std::vector<convoihandle_t> best;
	for(  uint32 i = 0;  i < welt->convoys().get_count();  i++  ) {
		const convoihandle_t cnv = welt->convoys()[i];
		if(  cnv.is_bound()  &&  cnv->get_owner()  ) {
			convoys[cnv->get_owner()->get_player_nr()]++;
			best.push_back( cnv );
		}
	}
	std::sort( best.begin(), best.end(), []( const convoihandle_t &a, const convoihandle_t &b ) { return a->get_jahresgewinn() > b->get_jahresgewinn(); } );

	std::map<int, int> halts;
	FOR( vector_tpl<halthandle_t>, const &halt, haltestelle_t::get_alle_haltestellen() ) {
		if(  halt.is_bound()  &&  halt->get_owner()  ) {
			halts[halt->get_owner()->get_player_nr()]++;
		}
	}

	for(  int i = 0;  i < MAX_PLAYER_COUNT;  i++  ) {
		player_t *player = welt->get_player( i );
		if(  player == NULL  ) {
			continue;
		}
		text += "company\t" + number( i ) + "\t" + field( film_plan_t::get_company_name( player ).c_str() ) + "\t" + number( (sint64)player->get_account_balance_as_double() )
			+ "\t" + number( convoys[i] ) + "\t" + number( player->simlinemgmt.get_line_count() ) + "\t" + number( halts[i] ) + "\n";
		FOR( vector_tpl<linehandle_t>, const &line, player->simlinemgmt.get_line_list() ) {
			if(  !line.is_bound()  ) {
				continue;
			}
			const schedule_t *schedule = line->get_schedule();
			koord pos = koord::invalid;
			const uint stops = schedule ? schedule->get_count() : 0;
			if(  stops > 0  ) {
				pos = schedule->at( 0 ).pos.get_2d();
			}
			text += "line\t" + number( i ) + "\t" + field( line->get_name() ) + "\t" + number( pos.x ) + "\t" + number( pos.y ) + "\t" + number( stops ) + "\n";
		}
	}

	FOR( weighted_vector_tpl<stadt_t *>, const town, welt->get_cities() ) {
		text += "town\t" + field( town->get_name() ) + "\t" + number( town->get_pos().x ) + "\t" + number( town->get_pos().y ) + "\t" + number( town->get_einwohner() ) + "\n";
	}

	FOR( vector_tpl<halthandle_t>, const &halt, haltestelle_t::get_alle_haltestellen() ) {
		if(  halt.is_bound()  &&  halt->get_owner()  ) {
			const koord pos = halt->get_basis_pos();
			text += "halt\t" + field( halt->get_name() ) + "\t" + number( halt->get_owner()->get_player_nr() ) + "\t" + number( pos.x ) + "\t" + number( pos.y )
				+ "\t" + number( halt->get_finance_history( 1, HALT_HAPPY ) ) + "\n";
		}
	}

	for(  uint i = 0;  i < best.size()  &&  i < 5;  i++  ) {
		text += "best\t" + number( best[i]->get_owner()->get_player_nr() ) + "\t" + field( best[i]->get_internal_name() ) + "\t" + number( best[i]->get_jahresgewinn() / 100 ) + "\n";
	}
	return text;
}


// ---------------------------------------------------------------- reading the summaries

struct snapshot_t
{
	struct company_t { std::string name; sint64 cash; int convoys, lines, halts; };
	struct place_t { int owner; koord pos; sint64 value; };
	std::string save;
	int year, month;
	std::map<int, company_t> companies;
	std::map<std::string, place_t> towns, halts, lines; // lines: owner and name
	std::vector<std::string> best;
};


static std::vector<std::string> split( const std::string &line )
{
	std::vector<std::string> fields;
	size_t start = 0;
	while(  true  ) {
		const size_t tab = line.find( '\t', start );
		fields.push_back( line.substr( start, tab == std::string::npos ? std::string::npos : tab - start ) );
		if(  tab == std::string::npos  ) {
			return fields;
		}
		start = tab + 1;
	}
}


static snapshot_t read_summary( const std::string &save, const std::string &text )
{
	snapshot_t snap;
	snap.save = save;
	snap.year = snap.month = 0;
	size_t start = 0;
	while(  start < text.size()  ) {
		size_t end = text.find( '\n', start );
		if(  end == std::string::npos  ) {
			end = text.size();
		}
		const std::vector<std::string> f = split( text.substr( start, end - start ) );
		start = end + 1;
		const size_t n = f.size();
		if(  f[0] == "date"  &&  n >= 3  ) {
			snap.year = atoi( f[1].c_str() );
			snap.month = atoi( f[2].c_str() );
		}
		else if(  f[0] == "company"  &&  n >= 7  ) {
			snapshot_t::company_t &c = snap.companies[atoi( f[1].c_str() )];
			c.name = f[2];
			c.cash = atoll( f[3].c_str() );
			c.convoys = atoi( f[4].c_str() );
			c.lines = atoi( f[5].c_str() );
			c.halts = atoi( f[6].c_str() );
		}
		else if(  f[0] == "line"  &&  n >= 6  ) {
			snapshot_t::place_t p = { atoi( f[1].c_str() ), koord( atoi( f[3].c_str() ), atoi( f[4].c_str() ) ), atoll( f[5].c_str() ) };
			snap.lines[f[1] + "\t" + f[2]] = p;
		}
		else if(  f[0] == "town"  &&  n >= 5  ) {
			snapshot_t::place_t p = { -1, koord( atoi( f[2].c_str() ), atoi( f[3].c_str() ) ), atoll( f[4].c_str() ) };
			snap.towns[f[1]] = p;
		}
		else if(  f[0] == "halt"  &&  n >= 6  ) {
			snapshot_t::place_t p = { atoi( f[2].c_str() ), koord( atoi( f[3].c_str() ), atoi( f[4].c_str() ) ), atoll( f[5].c_str() ) };
			snap.halts[f[1]] = p;
		}
		else if(  f[0] == "best"  &&  n >= 3  ) {
			snap.best.push_back( f[2] );
		}
	}
	return snap;
}


// ---------------------------------------------------------------- comparing

typedef film_compare_t::change_t change_t;

static bool operator<( const change_t &a, const change_t &b )
{
	return a.score > b.score;
}


static std::string format( const char *key, const std::string &a = "", const std::string &b = "", const std::string &c = "", const std::string &d = "" )
{
	char buf[1024];
	snprintf( buf, sizeof(buf), translator::translate( key ), a.c_str(), b.c_str(), c.c_str(), d.c_str() );
	std::string result = buf;
	std::replace( result.begin(), result.end(), '"', '\'' );
	return result;
}


static std::string get_date( const snapshot_t &s )
{
	return format( "film_cmp_date %s %s", number( s.year ), number( s.month ) );
}


static std::string get_tile( koord pos )
{
	char buf[32];
	sprintf( buf, "tile:%d,%d", pos.x, pos.y );
	return buf;
}


static std::string get_company( const snapshot_t &s, int nr )
{
	std::map<int, snapshot_t::company_t>::const_iterator i = s.companies.find( nr );
	return i == s.companies.end() ? std::string() : i->second.name;
}


/// the busiest station of a company, or its first one
static koord get_main_halt( const snapshot_t &s, int owner )
{
	koord pos = koord::invalid;
	sint64 most = -1;
	for(  std::map<std::string, snapshot_t::place_t>::const_iterator i = s.halts.begin();  i != s.halts.end();  ++i  ) {
		if(  i->second.owner == owner  &&  i->second.value > most  ) {
			most = i->second.value;
			pos = i->second.pos;
		}
	}
	return pos;
}


/// first snapshot from which on the key is there
template<class F> static int first_with( const std::vector<snapshot_t> &snaps, F has )
{
	for(  int i = 0;  i < (int)snaps.size();  i++  ) {
		if(  has( snaps[i] )  ) {
			return i;
		}
	}
	return -1;
}


static std::vector<change_t> get_changes( const std::vector<snapshot_t> &snaps )
{
	std::vector<change_t> changes;
	const snapshot_t &first = snaps.front(), &last = snaps.back();
	change_t c;

	// new and closed stations
	for(  std::map<std::string, snapshot_t::place_t>::const_iterator i = last.halts.begin();  i != last.halts.end();  ++i  ) {
		if(  first.halts.count( i->first )  ) {
			continue;
		}
		const int at = first_with( snaps, [&]( const snapshot_t &s ) { return s.halts.count( i->first ) > 0; } );
		c.score = 4.0f + fminf( 3.0f, log10f( 1.0f + (float)i->second.value ) );
		c.at = get_tile( i->second.pos );
		c.load = snaps[at].save;
		c.from = snaps[at - 1].save;
		c.kind = "halt";
		c.text = format( "film_cmp_new_halt %s %s %s", get_date( snaps[at] ), get_company( last, i->second.owner ), i->first );
		changes.push_back( c );
	}
	for(  std::map<std::string, snapshot_t::place_t>::const_iterator i = first.halts.begin();  i != first.halts.end();  ++i  ) {
		if(  !last.halts.count( i->first )  ) {
			c.score = 2.0f;
			c.at = get_tile( i->second.pos );
			c.load = last.save;
			c.from = first.save;
			c.kind = "closed";
			c.text = format( "film_cmp_closed_halt %s %s", get_company( first, i->second.owner ), i->first );
			changes.push_back( c );
		}
	}

	// new lines
	for(  std::map<std::string, snapshot_t::place_t>::const_iterator i = last.lines.begin();  i != last.lines.end();  ++i  ) {
		if(  first.lines.count( i->first )  ||  i->second.pos == koord::invalid  ) {
			continue;
		}
		const int at = first_with( snaps, [&]( const snapshot_t &s ) { return s.lines.count( i->first ) > 0; } );
		c.score = 5.0f + fminf( 2.0f, (float)i->second.value / 10.0f );
		c.at = get_tile( i->second.pos );
		c.load = snaps[at].save;
		c.from = snaps[at - 1].save;
		c.kind = "line";
		c.text = format( "film_cmp_new_line %s %s %s", get_date( snaps[at] ), get_company( last, i->second.owner ), i->first.substr( i->first.find( '\t' ) + 1 ) );
		changes.push_back( c );
	}

	// new companies, and the ones which grew
	for(  std::map<int, snapshot_t::company_t>::const_iterator i = last.companies.begin();  i != last.companies.end();  ++i  ) {
		const koord main = get_main_halt( last, i->first );
		if(  main == koord::invalid  ) {
			continue;
		}
		std::map<int, snapshot_t::company_t>::const_iterator old = first.companies.find( i->first );
		if(  old == first.companies.end()  ||  old->second.name != i->second.name  ) {
			const int at = first_with( snaps, [&]( const snapshot_t &s ) { std::map<int, snapshot_t::company_t>::const_iterator j = s.companies.find( i->first ); return j != s.companies.end()  &&  j->second.name == i->second.name; } );
			c.score = 6.0f;
			c.at = get_tile( main );
			c.load = last.save;
			c.from = snaps[at > 0 ? at - 1 : 0].save;
			c.kind = "company";
			c.text = format( "film_cmp_new_company %s %s", get_date( snaps[at] ), i->second.name );
			changes.push_back( c );
		}
		else if(  i->second.convoys > old->second.convoys  ) {
			const int more = i->second.convoys - old->second.convoys;
			c.score = 2.0f + fminf( 3.0f, (float)more / 5.0f );
			c.at = get_tile( main );
			c.load = last.save;
			c.from = first.save;
			c.kind = "convoys";
			c.text = format( "film_cmp_convoys %s %s %s", i->second.name, number( old->second.convoys ), number( i->second.convoys ) );
			changes.push_back( c );
		}
	}

	// towns
	std::vector<change_t> towns;
	for(  std::map<std::string, snapshot_t::place_t>::const_iterator i = last.towns.begin();  i != last.towns.end();  ++i  ) {
		std::map<std::string, snapshot_t::place_t>::const_iterator old = first.towns.find( i->first );
		c.at = get_tile( i->second.pos );
		c.load = last.save;
		c.from = first.save;
		if(  old == first.towns.end()  ) {
			const int at = first_with( snaps, [&]( const snapshot_t &s ) { return s.towns.count( i->first ) > 0; } );
			c.score = 4.0f;
			c.kind = "new_town";
			c.text = format( "film_cmp_new_town %s %s", get_date( snaps[at] ), i->first );
			changes.push_back( c );
		}
		else if(  i->second.value > old->second.value  &&  old->second.value > 0  ) {
			const float growth = (float)(i->second.value - old->second.value) / (float)old->second.value;
			c.score = 2.0f + fminf( 4.0f, growth * 20.0f ) + fminf( 1.0f, (float)(i->second.value - old->second.value) / 2000.0f );
			c.kind = "town";
			c.text = format( "film_cmp_town %s %s %s %s", i->first, number( old->second.value ), number( i->second.value ), number( (sint64)(growth * 100.0f + 0.5f) ) );
			towns.push_back( c );
		}
	}
	std::sort( towns.begin(), towns.end() );
	changes.insert( changes.end(), towns.begin(), towns.begin() + std::min<size_t>( towns.size(), 5 ) );

	// stations with more passengers
	std::vector<change_t> busier;
	for(  std::map<std::string, snapshot_t::place_t>::const_iterator i = last.halts.begin();  i != last.halts.end();  ++i  ) {
		std::map<std::string, snapshot_t::place_t>::const_iterator old = first.halts.find( i->first );
		if(  old != first.halts.end()  &&  i->second.value > old->second.value * 3 / 2  &&  i->second.value - old->second.value >= 100  ) {
			c.score = 2.0f + fminf( 3.0f, log10f( (float)(i->second.value - old->second.value) ) - 2.0f );
			c.at = get_tile( i->second.pos );
			c.load = last.save;
			c.from = first.save;
			c.kind = "use";
			c.text = format( "film_cmp_halt_use %s %s %s", i->first, number( old->second.value ), number( i->second.value ) );
			busier.push_back( c );
		}
	}
	std::sort( busier.begin(), busier.end() );
	changes.insert( changes.end(), busier.begin(), busier.begin() + std::min<size_t>( busier.size(), 3 ) );

	// another best convoy
	if(  !first.best.empty()  &&  !last.best.empty()  &&  first.best[0] != last.best[0]  ) {
		c.score = 3.0f;
		c.at = "convoy:" + last.best[0];
		std::replace( c.at.begin(), c.at.end(), '"', '\'' );
		c.load = last.save;
		c.from = first.save;
		c.kind = "best";
		c.text = format( "film_cmp_best %s %s", first.best[0], last.best[0] );
		changes.push_back( c );
	}

	std::stable_sort( changes.begin(), changes.end() );
	if(  changes.size() > 30  ) {
		changes.resize( 30 );
	}
	return changes;
}


// ---------------------------------------------------------------- loading

static std::string get_summary_name( const std::string &save )
{
	return std::string( env_t::user_dir ) + SAVE_PATH_X + "_film_summary/" + save + ".txt";
}


/// the summary, if it is newer than the savegame
static bool read_cached( const std::string &save, std::string &text )
{
	struct stat of_save, of_summary;
	const std::string path = std::string( env_t::user_dir ) + SAVE_PATH_X + save + ".sve";
	if(  dr_stat( path.c_str(), &of_save ) != 0  ||  dr_stat( get_summary_name( save ).c_str(), &of_summary ) != 0  ||  of_summary.st_mtime < of_save.st_mtime  ) {
		return false;
	}
	return film_t::read_file( get_summary_name( save ), text )  &&  text.compare( 0, 5, "date\t" ) == 0;
}


std::string film_compare_t::compare( karte_t *welt, const std::string &prefix, load_t load, std::string &error )
{
	const std::vector<std::string> saves = film_plan_t::get_saves( prefix, 24 );
	if(  saves.size() < 2  ) {
		error = "Fewer than two savegames of this pak start with this name.";
		return "";
	}

	std::vector<std::string> summaries( saves.size() );
	bool need_load = false;
	for(  uint i = 0;  i < saves.size();  i++  ) {
		need_load |= !read_cached( saves[i], summaries[i] );
	}
	const bool keep_game = load == KEEP_GAME;
	if(  need_load  ) {
		if(  load == NO_LOAD  ) {
			error = "Compare the savegames first (button in the window \"Record a film\").";
			return "";
		}
		if(  env_t::networkmode  ) {
			error = "Savegames cannot be loaded in network games.";
			return "";
		}
		const std::string backup = std::string( env_t::user_dir ) + SAVE_PATH_X + "_compare_backup.sve";
		if(  keep_game  &&  !welt->save( backup.c_str(), false, SAVEGAME_VER_NR, true )  ) {
			error = "cannot save the current game";
			return "";
		}
		dr_mkdir( (std::string( env_t::user_dir ) + SAVE_PATH_X + "_film_summary").c_str() );
		for(  uint i = 0;  i < saves.size()  &&  error.empty();  i++  ) {
			if(  !summaries[i].empty()  ) {
				continue;
			}
			if(  !welt->load( (std::string( env_t::user_dir ) + SAVE_PATH_X + saves[i] + ".sve").c_str() )  ) {
				error = "The savegame could not be loaded: " + saves[i];
				break;
			}
			summaries[i] = summarize( welt );
			film_t::write_file( get_summary_name( saves[i] ), summaries[i] );
			child_process_t::print_line( ("film: summary of " + saves[i]).c_str() );
		}
		if(  keep_game  ) {
			if(  welt->load( backup.c_str() )  ) {
				dr_remove( backup.c_str() );
			}
			else {
				error = "cannot return to the own game, load _compare_backup.sve";
			}
		}
		if(  !error.empty()  ) {
			return "";
		}
	}

	std::vector<snapshot_t> snaps;
	for(  uint i = 0;  i < saves.size();  i++  ) {
		snaps.push_back( read_summary( saves[i], summaries[i] ) );
	}
	const std::vector<change_t> changes = get_changes( snaps );

	std::string text = "# " + prefix + ": " + get_date( snaps.front() ) + " (" + snaps.front().save + ") - " + get_date( snaps.back() ) + " (" + snaps.back().save + ")\n";
	text += "# changes, the most interesting first: at = place, load = savegame after the change, from = savegame before it\n";
	for(  uint i = 0;  i < changes.size();  i++  ) {
		char score[16];
		sprintf( score, "%.1f", changes[i].score );
		text += std::string( "change score=" ) + score + " kind=" + changes[i].kind + " at=\"" + changes[i].at + "\" load=\"" + changes[i].load + "\" from=\"" + changes[i].from + "\" text=\"" + changes[i].text + "\"\n";
	}
	if(  changes.empty()  ) {
		text += "# no changes found\n";
	}
	text += "# savegame, date, companies, convoys, lines, stations, towns, population\n";
	for(  uint i = 0;  i < snaps.size();  i++  ) {
		sint64 convoys = 0, lines = 0, population = 0;
		for(  std::map<int, snapshot_t::company_t>::const_iterator c = snaps[i].companies.begin();  c != snaps[i].companies.end();  ++c  ) {
			convoys += c->second.convoys;
			lines += c->second.lines;
		}
		for(  std::map<std::string, snapshot_t::place_t>::const_iterator t = snaps[i].towns.begin();  t != snaps[i].towns.end();  ++t  ) {
			population += t->second.value;
		}
		text += "save " + snaps[i].save + " " + number( snaps[i].year ) + "-" + number( snaps[i].month ) + " " + number( snaps[i].companies.size() ) + " " + number( convoys )
			+ " " + number( lines ) + " " + number( snaps[i].halts.size() ) + " " + number( snaps[i].towns.size() ) + " " + number( population ) + "\n";
	}
	film_t::write_file( std::string( env_t::user_dir ) + SCREENSHOT_PATH_X + prefix + SUFFIX, text );
	return text;
}


std::string film_compare_t::get_best( const std::string &comparison, unsigned count )
{
	std::string result;
	size_t pos = 0;
	while(  count > 0  &&  (pos = comparison.find( "\nchange ", pos )) != std::string::npos  ) {
		pos++;
		const size_t start = comparison.find( " text=\"", pos ), end = comparison.find( '\n', pos );
		if(  start != std::string::npos  &&  start < end  ) {
			result += "- " + comparison.substr( start + 7, end - start - 8 ) + "\n";
			count--;
		}
	}
	return result;
}


/// value of key="value" or key=value in a line
static std::string get_value( const std::string &line, const char *key )
{
	const std::string k = std::string( " " ) + key + "=";
	const size_t pos = line.find( k );
	if(  pos == std::string::npos  ) {
		return "";
	}
	size_t start = pos + k.size();
	if(  start < line.size()  &&  line[start] == '"'  ) {
		start++;
		const size_t end = line.find( '"', start );
		return line.substr( start, end == std::string::npos ? std::string::npos : end - start );
	}
	const size_t end = line.find( ' ', start );
	return line.substr( start, end == std::string::npos ? std::string::npos : end - start );
}


static std::vector<std::string> get_lines( const std::string &text, const char *start )
{
	std::vector<std::string> lines;
	const size_t n = strlen( start );
	size_t pos = 0;
	while(  pos < text.size()  ) {
		size_t end = text.find( '\n', pos );
		if(  end == std::string::npos  ) {
			end = text.size();
		}
		if(  text.compare( pos, n, start ) == 0  ) {
			lines.push_back( text.substr( pos, end - pos ) );
		}
		pos = end + 1;
	}
	return lines;
}


std::vector<change_t> film_compare_t::read_changes( const std::string &comparison )
{
	std::vector<change_t> changes;
	const std::vector<std::string> lines = get_lines( comparison, "change " );
	for(  uint i = 0;  i < lines.size();  i++  ) {
		change_t c;
		c.score = (float)atof( get_value( lines[i], "score" ).c_str() );
		c.kind = get_value( lines[i], "kind" );
		c.at = get_value( lines[i], "at" );
		c.load = get_value( lines[i], "load" );
		c.from = get_value( lines[i], "from" );
		c.text = get_value( lines[i], "text" );
		if(  !c.at.empty()  &&  !c.load.empty()  ) {
			changes.push_back( c );
		}
	}
	return changes;
}


std::vector<std::pair<std::string, std::string> > film_compare_t::read_saves( const std::string &comparison )
{
	std::vector<std::pair<std::string, std::string> > saves;
	const std::vector<std::string> lines = get_lines( comparison, "save " );
	for(  uint i = 0;  i < lines.size();  i++  ) {
		// save NAME YEAR-MONTH ...
		const size_t a = lines[i].find( ' ', 5 ), b = lines[i].find( ' ', a + 1 );
		if(  a == std::string::npos  ) {
			continue;
		}
		const std::string date = lines[i].substr( a + 1, b == std::string::npos ? std::string::npos : b - a - 1 );
		const size_t dash = date.find( '-' );
		saves.push_back( std::make_pair( lines[i].substr( 5, a - 5 ), dash == std::string::npos ? date : format( "film_cmp_date %s %s", date.substr( 0, dash ), date.substr( dash + 1 ) ) ) );
	}
	return saves;
}
