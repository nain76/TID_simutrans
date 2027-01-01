/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef SYS_CHILD_PROCESS_H
#define SYS_CHILD_PROCESS_H


#include <stddef.h>
#include <string>
#include <vector>


/**
 * Runs another program without a shell (i.e. no special characters in the
 * arguments) and without opening a console window.
 */
class child_process_t
{
private:
#ifdef _WIN32
	void *process;
	void *input;
#else
	int pid;
	int input;
	int status;
#endif

public:
	/// Prints a line of UTF-8 text (the console of Windows shows it in its own code page otherwise)
	static void print_line( const char *text );

	child_process_t();
	~child_process_t();

	/**
	 * @param args program and arguments, UTF-8
	 * @param directory where to run the program, empty for the current one
	 * @param log_file all messages of the program are written to this file (relative to the current directory)
	 * @param with_input true, if write() will be used
	 * @returns false if the program was not found
	 */
	bool start( const std::vector<std::string> &args, const std::string &directory, const std::string &log_file, bool with_input );

	/// @returns false if the program does not read any more
	bool write( const void *data, size_t size );

	/// No more input
	void close_input();

	/// Waits up to 50 ms, @returns true when the program has ended
	bool has_ended( int &exit_code );

	void kill();

	/// The program goes on, even if this object is deleted
	void detach();
};

#endif
