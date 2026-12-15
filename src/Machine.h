#pragma once

#include <string>
#include <vector>

enum System { AirOS, Haiku, Ubuntu, Fedora, Other };

struct Guest {
	const char* name;
	int memory;
	int disk;
	const char* image;
};

inline constexpr Guest guests[] = {
	{"air/OS", 4096, 32, "airOS-a1b3d0a.iso"},
	{"Haiku", 2048, 16, "Haiku-beta6.iso"},
	{"Ubuntu", 4096, 48, "Ubuntu-24.04.5.1.iso"},
	{"Fedora", 4096, 48, "Fedora-44.iso"},
	{"Other", 4096, 32, nullptr},
};

struct Machine {
	std::string name;
	int guest = 0;
	int memory = 4096;
	int disk = 32;
	bool hardware = true;
	std::string iso;
	bool uefi = false;

	std::string Validate() const;
	std::string Save(const std::string& root, bool create) const;
	bool Load(const std::string& root, const std::string& folder);
	std::vector<std::string> Command(const std::string& root, bool install,
		unsigned hostCPUs = 0) const;
};

bool RegularFile(const std::string& path);
