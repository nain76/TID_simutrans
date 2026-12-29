// 【動画】 sys/child_process.cc on Linux: arguments reach the program unchanged (no shell), the sockets and files of
// the game are not given to it, a missing program is an error, kill() ends a program, which does not read.
//   g++ -std=c++14 -I. interlocking/tests/child_process_test.cc sys/child_process.cc -o child_process_test
#include "sys/child_process.h"
#include <cassert>
#include <cstdio>
#include <fcntl.h>
#include <fstream>
#include <sstream>
#include <sys/socket.h>
#include <unistd.h>

static std::string read_all(const std::string &file)
{
	std::ifstream in(file);
	std::stringstream s;
	s << in.rdbuf();
	return s.str();
}

static int wait(child_process_t &c)
{
	int code = -1;
	for (int i = 0; i < 500 && !c.has_ended(code); i++) usleep(10000);
	return code;
}

int main()
{
	char dir[] = "/tmp/child_process_testXXXXXX";
	assert(mkdtemp(dir));
	const std::string log = std::string(dir) + "/log.txt";

	// a socket and a file of the "game", without close-on-exec
	const int sock = dup2(socket(AF_INET, SOCK_STREAM, 0), 100);
	const int file = dup2(open("/dev/null", O_RDONLY), 101);
	assert(sock == 100 && file == 101);

	{
		child_process_t c;
		std::vector<std::string> args = { "sh", "-c", "ls /proc/$$/fd", "x" };
		assert(c.start(args, "", log, false));
		assert(wait(c) == 0);
		std::stringstream fds(read_all(log));
		std::string fd;
		bool seen = false;
		while (fds >> fd) {
			seen = true;
			if (fd == "100" || fd == "101") { printf("FAIL: inherited fd %s\n", fd.c_str()); return 1; }
		}
		assert(seen);
		puts("PASS: the sockets of the game are not given to the program");
	}
	{
		child_process_t c;
		const std::string odd = "a b \"c\" \\d\\ 'e' $HOME ;|&* 日本語";
		std::vector<std::string> args = { "printf", "%s", odd };
		assert(c.start(args, dir, log, false));
		assert(wait(c) == 0);
		assert(read_all(log) == odd);
		puts("PASS: arguments reach the program unchanged");
	}
	{
		child_process_t c;
		std::vector<std::string> args = { "no-such-program-for-the-test" };
		assert(!c.start(args, "", log, false));
		puts("PASS: a missing program is an error");
	}
	{
		child_process_t c;
		std::vector<std::string> args = { "sleep", "30" };
		assert(c.start(args, "", log, true));
		c.kill();
		int code = 0;
		assert(c.has_ended(code));
		puts("PASS: kill ends the program");
	}
	close(sock);
	close(file);
	remove(log.c_str());
	rmdir(dir);
	return 0;
}
