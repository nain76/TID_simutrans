/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include "child_process.h"

#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#include <windows.h>


static std::wstring to_wide( const std::string &s )
{
	const int len = MultiByteToWideChar( CP_UTF8, 0, s.c_str(), -1, NULL, 0 );
	std::vector<wchar_t> buf( len > 0 ? len : 1 );
	MultiByteToWideChar( CP_UTF8, 0, s.c_str(), -1, &buf[0], (int)buf.size() );
	return std::wstring( &buf[0] );
}


/// The usual rules of CommandLineToArgvW()
static std::string quote( const std::string &arg )
{
	std::string result = "\"";
	size_t backslashes = 0;
	for(  size_t i = 0;  i < arg.size();  i++  ) {
		if(  arg[i] == '\\'  ) {
			backslashes++;
			continue;
		}
		result.append( arg[i] == '"' ? backslashes * 2 + 1 : backslashes, '\\' );
		backslashes = 0;
		result += arg[i];
	}
	result.append( backslashes * 2, '\\' );
	return result + "\"";
}


child_process_t::child_process_t() : process( NULL ), input( NULL )
{
}


child_process_t::~child_process_t()
{
	kill();
}


bool child_process_t::start( const std::vector<std::string> &args, const std::string &directory, const std::string &log_file, bool with_input )
{
	SECURITY_ATTRIBUTES inherit = { sizeof(SECURITY_ATTRIBUTES), NULL, TRUE };
	HANDLE read_end = NULL, write_end = NULL;
	if(  with_input  ) {
		if(  !CreatePipe( &read_end, &write_end, &inherit, 1 << 20 )  ) {
			return false;
		}
		SetHandleInformation( write_end, HANDLE_FLAG_INHERIT, 0 );
	}
	else {
		read_end = CreateFileW( L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, NULL );
	}
	HANDLE log = CreateFileW( to_wide( log_file ).c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );

	std::string command;
	for(  size_t i = 0;  i < args.size();  i++  ) {
		command += (i ? " " : "") + quote( args[i] );
	}
	std::wstring wide_command = to_wide( command );
	const std::wstring wide_directory = to_wide( directory );

	STARTUPINFOW info;
	ZeroMemory( &info, sizeof(info) );
	info.cb = sizeof(info);
	info.dwFlags = STARTF_USESTDHANDLES;
	info.hStdInput = read_end;
	info.hStdOutput = log;
	info.hStdError = log;
	PROCESS_INFORMATION child;
	const BOOL ok = CreateProcessW( NULL, &wide_command[0], NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, directory.empty() ? NULL : wide_directory.c_str(), &info, &child );
	CloseHandle( read_end );
	if(  log != INVALID_HANDLE_VALUE  ) {
		CloseHandle( log );
	}
	if(  !ok  ) {
		if(  write_end  ) {
			CloseHandle( write_end );
		}
		return false;
	}
	CloseHandle( child.hThread );
	process = child.hProcess;
	input = write_end;
	return true;
}


bool child_process_t::write( const void *data, size_t size )
{
	const char *p = (const char *)data;
	while(  size > 0  ) {
		DWORD written = 0;
		if(  input == NULL  ||  !WriteFile( input, p, (DWORD)size, &written, NULL )  ) {
			return false;
		}
		p += written;
		size -= written;
	}
	return true;
}


void child_process_t::close_input()
{
	if(  input  ) {
		CloseHandle( input );
		input = NULL;
	}
}


bool child_process_t::has_ended( int &exit_code )
{
	if(  process == NULL  ) {
		exit_code = -1;
		return true;
	}
	if(  WaitForSingleObject( process, 50 ) == WAIT_TIMEOUT  ) {
		return false;
	}
	DWORD code = 1;
	GetExitCodeProcess( process, &code );
	exit_code = (int)code;
	CloseHandle( process );
	process = NULL;
	return true;
}


void child_process_t::kill()
{
	close_input();
	if(  process  ) {
		TerminateProcess( process, 1 );
		WaitForSingleObject( process, 5000 );
		CloseHandle( process );
		process = NULL;
	}
}


void child_process_t::detach()
{
	close_input();
	if(  process  ) {
		CloseHandle( process );
		process = NULL;
	}
}

#else

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>


child_process_t::child_process_t() : pid( -1 ), input( -1 ), status( 0 )
{
}


child_process_t::~child_process_t()
{
	kill();
}


bool child_process_t::start( const std::vector<std::string> &args, const std::string &directory, const std::string &log_file, bool with_input )
{
	int in[2] = { -1, -1 }, failed[2];
	if(  (with_input  &&  pipe( in ) != 0)  ||  pipe( failed ) != 0  ) {
		return false;
	}
	std::vector<char *> argv;
	for(  size_t i = 0;  i < args.size();  i++  ) {
		argv.push_back( const_cast<char *>( args[i].c_str() ) );
	}
	argv.push_back( NULL );
	// a program, which stopped, should be an error and not the end of the game
	signal( SIGPIPE, SIG_IGN );

	pid = fork();
	if(  pid == 0  ) {
		// this pipe is closed by a successful exec, and tells about a failed one
		fcntl( failed[1], F_SETFD, FD_CLOEXEC );
		close( failed[0] );
		const int log = open( log_file.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644 );
		const int source = with_input ? in[0] : open( "/dev/null", O_RDONLY );
		if(  source >= 0  ) {
			dup2( source, 0 );
		}
		if(  log >= 0  ) {
			dup2( log, 1 );
			dup2( log, 2 );
		}
		if(  with_input  ) {
			close( in[1] );
		}
		if(  directory.empty()  ||  chdir( directory.c_str() ) == 0  ) {
			signal( SIGPIPE, SIG_DFL );
			execvp( argv[0], &argv[0] );
		}
		const char c = 1;
		const ssize_t unused = ::write( failed[1], &c, 1 );
		(void)unused;
		_exit( 127 );
	}
	close( failed[1] );
	if(  with_input  ) {
		close( in[0] );
		input = in[1];
		fcntl( input, F_SETFD, FD_CLOEXEC );
	}
	char c;
	const bool ok = pid > 0  &&  read( failed[0], &c, 1 ) == 0;
	close( failed[0] );
	if(  !ok  ) {
		kill();
	}
	return ok;
}


bool child_process_t::write( const void *data, size_t size )
{
	const char *p = (const char *)data;
	while(  size > 0  ) {
		const ssize_t written = input < 0 ? -1 : ::write( input, p, size );
		if(  written < 0  ) {
			if(  input >= 0  &&  errno == EINTR  ) {
				continue;
			}
			return false;
		}
		p += written;
		size -= written;
	}
	return true;
}


void child_process_t::close_input()
{
	if(  input >= 0  ) {
		close( input );
		input = -1;
	}
}


bool child_process_t::has_ended( int &exit_code )
{
	if(  pid > 0  ) {
		if(  waitpid( pid, &status, WNOHANG ) == 0  ) {
			usleep( 50000 );
			return false;
		}
		pid = -1;
		exit_code = WIFEXITED( status ) ? WEXITSTATUS( status ) : -1;
	}
	else {
		exit_code = -1;
	}
	return true;
}


void child_process_t::kill()
{
	close_input();
	if(  pid > 0  ) {
		::kill( pid, SIGKILL );
		waitpid( pid, &status, 0 );
		pid = -1;
	}
}


void child_process_t::detach()
{
	close_input();
	pid = -1;
}

#endif
