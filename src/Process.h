#pragma once

#include <sys/types.h>
#include <string>
#include <vector>

// One foreground job. The window polls for exit without blocking its looper.
class Process {
public:
	std::string Start(const std::vector<std::string>& args, const std::string& log);
	bool Active() const { return fPid > 0; }
	bool Poll(bool& success);
	bool Send(const char* command);
	void Cancel(bool force = false);

private:
	pid_t fPid = -1;
	int fInput = -1;
};
