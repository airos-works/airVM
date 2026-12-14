#include "Process.h"

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

extern char** environ;

std::string
Process::Start(const std::vector<std::string>& args, const std::string& log)
{
	if (Active() || args.empty())
		return "A job is already running.";
	std::vector<char*> argv;
	for (const auto& arg : args)
		argv.push_back(const_cast<char*>(arg.c_str()));
	argv.push_back(nullptr);

	int input[2];
	if (pipe(input) < 0)
		return strerror(errno);
	posix_spawn_file_actions_t actions;
	posix_spawnattr_t attr;
	int err = posix_spawn_file_actions_init(&actions);
	if (!err) {
		err = posix_spawnattr_init(&attr);
		if (!err) {
			// Give the download helper and its children a private group.
			if (!(err = posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP))
				&& !(err = posix_spawnattr_setpgroup(&attr, 0))
				&& !(err = posix_spawn_file_actions_adddup2(&actions, input[0], 0))
				&& !(err = posix_spawn_file_actions_addclose(&actions, input[0]))
				&& !(err = posix_spawn_file_actions_addclose(&actions, input[1]))
				&& !(err = posix_spawn_file_actions_addopen(&actions, 1, log.c_str(),
					O_CREAT | O_WRONLY | O_TRUNC, 0600))
				&& !(err = posix_spawn_file_actions_adddup2(&actions, 1, 2))) {
				err = posix_spawn(&fPid, argv[0], &actions, &attr, argv.data(), environ);
			}
			posix_spawnattr_destroy(&attr);
		}
		posix_spawn_file_actions_destroy(&actions);
	}
	close(input[0]);
	if (err) {
		close(input[1]);
		fPid = -1;
		return strerror(err);
	}
	fInput = input[1];
	fcntl(fInput, F_SETFD, FD_CLOEXEC);
	fcntl(fInput, F_SETFL, O_NONBLOCK);
	return {};
}

bool
Process::Poll(bool& success)
{
	if (!Active())
		return false;
	int status = 0;
	pid_t result = waitpid(fPid, &status, WNOHANG);
	if (result == 0 || (result < 0 && errno == EINTR))
		return false;
	success = result == fPid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
	close(fInput);
	fInput = -1;
	fPid = -1;
	return true;
}

bool
Process::Send(const char* command)
{
	return Active() && write(fInput, command, strlen(command)) == ssize_t(strlen(command));
}

void
Process::Cancel(bool force)
{
	if (Active())
		kill(-fPid, force ? SIGKILL : SIGTERM);
}
