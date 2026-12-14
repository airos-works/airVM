#pragma once

#include <string>
#include <vector>

struct Guest {
	const char* name;
	int memory;
	int disk;
	const char* image;
};

inline constexpr Guest guests[] = {
	{"air/OS", 4096, 32, "airOS-a1b3d0a.iso"},
	{"Haiku", 2048, 16, "Haiku-beta6.iso"},
	{"Ubuntu", 6144, 48, "Ubuntu-24.04.5.1.iso"},
	{"Fedora", 6144, 48, "Fedora-44.iso"},
	{"Windows", 8192, 80, nullptr},
	{"Other", 4096, 32, nullptr},
};

struct Machine {
	std::string name;
	int guest = 0;
	int memory = 4096;
	int disk = 32;
	bool hardware = true;
	std::string iso;

	std::string Validate() const;
	std::string Save(const std::string& root, bool create) const;
	bool Load(const std::string& root, const std::string& folder);
	std::vector<std::string> Command(const std::string& root, bool install) const;
};

bool RegularFile(const std::string& path);
