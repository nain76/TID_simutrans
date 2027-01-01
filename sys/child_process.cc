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


/**
 * The full path of a program without a folder: from the folder of the game, of Windows or of PATH,
 * but never from the current folder, where anybody could have put a program of this name.
 */
static std::wstring find_program( const std::string &name )
{
	if(  name.find_first_of( "\\/:" ) != std::string::npos  ) {
		return to_wide( name );
	}
	std::wstring path;
	wchar_t buf[MAX_PATH];
	DWORD len = GetModuleFileNameW( NULL, buf, MAX_PATH );
	if(  len > 0  &&  len < MAX_PATH  ) {
		std::wstring own( buf, len );
		const size_t slash = own.find_last_of( L"\\/" );
		if(  slash != std::wstring::npos  ) {
			path = own.substr( 0, slash ) + L";";
		}
	}
	len = GetSystemDirectoryW( buf, MAX_PATH );
	if(  len > 0  &&  len < MAX_PATH  ) {
		path += std::wstring( buf, len ) + L";";
	}
	len = GetWindowsDirectoryW( buf, MAX_PATH );
	if(  len > 0  &&  len < MAX_PATH  ) {
		path += std::wstring( buf, len ) + L";";
	}
	len = GetEnvironmentVariableW( L"PATH", NULL, 0 );
	if(  len > 0  ) {
		std::vector<wchar_t> env( len + 1 );
		GetEnvironmentVariableW( L"PATH", &env[0], len + 1 );
		std::wstring rest( &env[0] );
		for(  size_t pos = 0;  pos <= rest.size();  ) {
			size_t end = rest.find( L';', pos );
			if(  end == std::wstring::npos  ) {
				end = rest.size();
			}
			const std::wstring dir = rest.substr( pos, end - pos );
			if(  !dir.empty()  &&  dir != L"."  ) {
				path += dir + L";";
			}
			pos = end + 1;
		}
	}
	std::vector<wchar_t> found( 32768 );
	len = SearchPathW( path.c_str(), to_wide( name ).c_str(), L".exe", (DWORD)found.size(), &found[0], NULL );
	if(  len == 0  ||  len >= found.size()  ) {
		return std::wstring();
	}
	return std::wstring( &found[0], len );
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

	const std::wstring program = args.empty() ? std::wstring() : find_program( args[0] );

	// only these handles are given to the program, not the sockets of the game (which would stay in use as long as e.g. an editor runs)
	HANDLE handles[2];
	DWORD count = 0;
	if(  read_end != NULL  &&  read_end != INVALID_HANDLE_VALUE  ) {
		handles[count++] = read_end;
	}
	if(  log != INVALID_HANDLE_VALUE  ) {
		handles[count++] = log;
	}
	SIZE_T attr_size = 0;
	InitializeProcThreadAttributeList( NULL, 1, 0, &attr_size );
	std::vector<char> attr_buf( attr_size > 0 ? attr_size : 1 );
	LPPROC_THREAD_ATTRIBUTE_LIST attrs = (LPPROC_THREAD_ATTRIBUTE_LIST)&attr_buf[0];
	const bool has_list = count > 0  &&  attr_size > 0  &&  InitializeProcThreadAttributeList( attrs, 1, 0, &attr_size );
	const bool use_list = has_list  &&  UpdateProcThreadAttribute( attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles, count * sizeof(HANDLE), NULL, NULL );

	STARTUPINFOEXW info;
	ZeroMemory( &info, sizeof(info) );
	info.StartupInfo.cb = use_list ? sizeof(info) : sizeof(STARTUPINFOW);
	info.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
	info.StartupInfo.hStdInput = read_end;
	info.StartupInfo.hStdOutput = log;
	info.StartupInfo.hStdError = log;
	if(  use_list  ) {
		info.lpAttributeList = attrs;
	}
	PROCESS_INFORMATION child;
	const BOOL ok = !program.empty()  &&  CreateProcessW( program.c_str(), &wide_command[0], NULL, NULL, use_list ? TRUE : FALSE,
		CREATE_NO_WINDOW | (use_list ? EXTENDED_STARTUPINFO_PRESENT : 0), NULL, directory.empty() ? NULL : wide_directory.c_str(),
		&info.StartupInfo, &child );
	if(  has_list  ) {
		DeleteProcThreadAttributeList( attrs );
	}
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
		// do not give the sockets of the game to the program (an editor could keep them in use after the game ended)
		long max_fd = sysconf( _SC_OPEN_MAX );
		if(  max_fd < 0  ||  max_fd > 65536  ) {
			max_fd = 65536;
		}
		for(  int fd = 3;  fd < max_fd;  fd++  ) {
			if(  fd != failed[1]  ) {
				close( fd );
			}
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


void child_process_t::print_line( const char *text )
{
#ifdef _WIN32
	static bool utf8 = false;
	if(  !utf8  ) {
		SetConsoleOutputCP( CP_UTF8 );
		utf8 = true;
	}
#endif
	printf( "%s\n", text );
	fflush( stdout );
}
