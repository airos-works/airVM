#include "Machine.h"
#include "Process.h"

#include <algorithm>
#include <cassert>
#include <fstream>
#include <iostream>
#include <unistd.h>

using namespace std;

int main(int argc, char** argv)
{
	assert(argc == 2);
	string root = argv[1];
	Machine m;
	m.name = "../escape";
	assert(!m.Save(root, true).empty());
	m.name = "Haiku, Summit";
	m.memory = 0;
	assert(!m.Save(root, true).empty());
	m.memory = 2048;
	m.disk = 2049;
	assert(!m.Save(root, true).empty());
	m.disk = 16;
	m.iso = "/boot/home/ISO, \"quoted\".iso";
	assert(m.Save(root, true).empty());
	assert(!m.Save(root, true).empty());
	Machine loaded;
	assert(loaded.Load(root, m.name));
	assert(loaded.memory == m.memory && loaded.disk == 16 && loaded.iso == m.iso);
	auto args = loaded.Command(root, true);
	auto has = [&](string value) {
		return find(args.begin(), args.end(), value) != args.end();
	};
	auto cpus = [&]() {
		auto option = find(args.begin(), args.end(), "-smp");
		assert(option != args.end() && option + 1 != args.end());
		return *(option + 1);
	};
	assert(cpus() == "2");
	assert(has("nvmm") && has("host") && has("2048") && has("order=c,once=d"));
	assert(has("guest=Haiku,, Summit"));
	for (int guest : {AirOS, Haiku, Ubuntu, Fedora, Other}) {
		loaded.guest = guest;
		args = loaded.Command(root, true, 8);
		assert(cpus() == (guest == Ubuntu ? "4" : "2"));
		assert(has("pc"));
		assert(has("ich9-ahci,id=sata") == (guest != Other));
		assert(has("ide-hd,bus=sata.0,drive=hd") == (guest != Other));
		assert(has("ide-cd,bus=sata.2,drive=cd") == (guest != Other));
		assert(!has("-tpmdev"));
	}
	assert(has("if=ide,index=2,media=cdrom,format=raw,readonly=on,file=/boot/home/ISO,, \"quoted\".iso"));
	m.iso.clear();
	m.hardware = false;
	assert(m.Save(root, false).empty());
	assert(loaded.Load(root, m.name));
	args = loaded.Command(root, false);
	assert(has("tcg") && has("max") && has("order=c") && count(args.begin(), args.end(), "-drive") == 1);
	m.disk = 100;
	assert(!m.Save(root, false).empty());
	m.name = "Large disk";
	m.disk = 2048;
	assert(m.Save(root, true).empty());
	m.guest = Other;
	assert(m.Save(root, false).empty());
	assert(loaded.Load(root, m.name) && loaded.guest == Other);
	ofstream(root + "/" + m.name + "/settings") << "airVM1 4 4096 80 1 \"\"";
	assert(!loaded.Load(root, m.name));
	// A newly created Ubuntu machine must keep its firmware across eject,
	// disk writes and acceleration changes. The UI saves a fresh object.
	Machine ubuntu;
	ubuntu.name = "Ubuntu";
	ubuntu.guest = Ubuntu;
	ubuntu.disk = 48;
	ubuntu.iso = "/boot/home/Ubuntu.iso";
	assert(ubuntu.Save(root, true).empty());
	assert(loaded.Load(root, ubuntu.name));
	args = loaded.Command(root, false, 7);
	assert(cpus() == "2");
	args = loaded.Command(root, false, 32);
	assert(cpus() == "4");
	args = loaded.Command(root, true, 8);
	assert(cpus() == "4");
	assert(has("q35") && has("nvmm") && has("order=c,once=d"));
	assert(has("-bios") && has("/boot/system/data/airVM/firmware/ovmf.bin"));
	assert(!has("ich9-ahci,id=sata") && has("ide-hd,bus=ide.0,drive=hd"));
	assert(has("ide-cd,bus=ide.2,drive=cd"));
	const string settings = root + "/Ubuntu/settings";
	const string diskPath = root + "/Ubuntu/disk.qcow2";
	const string legacy = "airVM1 2 4096 48 1 \"/boot/home/Ubuntu.iso\"\n";
	// A pre-upgrade machine that never got past the CD is safe to migrate.
	ofstream(settings) << legacy;
	assert(ubuntu.Save(root, false).empty());
	assert(loaded.Load(root, ubuntu.name) && loaded.uefi);
	// Change one unused byte without changing the length of the disk.
	fstream(diskPath, ios::in | ios::out | ios::binary).seekp(-1, ios::end).put('x');
	ubuntu.iso.clear();
	ubuntu.hardware = false;
	assert(ubuntu.Save(root, false).empty());
	assert(loaded.Load(root, ubuntu.name));
	args = loaded.Command(root, false, 32);
	assert(cpus() == "2");
	assert(has("q35") && has("tcg") && has("order=c") && has("-bios"));
	assert(count(args.begin(), args.end(), "-drive") == 1);
	// Preserve an older BIOS disk even when its size matches a new disk.
	ofstream(settings) << legacy;
	assert(ubuntu.Save(root, false).empty());
	assert(loaded.Load(root, ubuntu.name));
	args = loaded.Command(root, false);
	assert(has("pc") && !has("-bios") && has("ich9-ahci,id=sata"));
	fstream(diskPath, ios::in | ios::out | ios::binary).seekp(-1, ios::end).put(0);
	Process job;
	assert(job.Start({"/bin/cat"}, root + "/log").empty());
	assert(job.Send("quit\n"));
	job.Cancel();
	bool success = true;
	for (int i = 0; i < 100 && !job.Poll(success); ++i)
		usleep(20000);
	assert(!job.Active() && !success);
	// A suspended child cannot process SIGTERM. Exercise the explicit retry.
	assert(job.Start({"/bin/sh", "-c", "kill -STOP $$"}, root + "/log").empty());
	usleep(100000);
	job.Cancel(true);
	for (int i = 0; i < 100 && !job.Poll(success); ++i)
		usleep(20000);
	assert(!job.Active() && !success);
	assert(job.Start({"/bin/echo", "two words"}, root + "/log").empty());
	for (int i = 0; i < 100 && !job.Poll(success); ++i)
		usleep(20000);
	string line;
	getline(ifstream(root + "/log"), line);
	assert(success && line == "two words");
	cout << "Settings, disk limits, launch arguments and process checks passed.\n";
}
