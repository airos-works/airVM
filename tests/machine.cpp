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
	assert(has("nvmm") && has("host") && has("2048") && has("order=c,once=d"));
	assert(has("guest=Haiku,, Summit"));
	for (int guest : {AirOS, Haiku, Ubuntu, Fedora, Other}) {
		loaded.guest = guest;
		args = loaded.Command(root, true);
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
	assert(m.PrepareFirmware(root, root).empty());
	m.name = "Windows, Summit";
	m.guest = Windows;
	m.iso = "/Media/Windows11.iso";
	m.disk = 80;
	assert(!m.Validate().empty());
	m.memory = 6144;
	m.disk = 63;
	assert(!m.Validate().empty());
	m.disk = 80;
	assert(m.Save(root, true).empty());
	assert(!m.PrepareFirmware(root, root).empty());
	ofstream(root + "/vars.fd") << "template";
	assert(m.PrepareFirmware(root, root).empty());
	string vars = root + "/" + m.name + "/vars.fd";
	string value;
	getline(ifstream(vars), value);
	assert(value == "template");
	ofstream(vars) << "saved";
	assert(m.PrepareFirmware(root, root).empty());
	getline(ifstream(vars), value);
	assert(value == "saved");
	args = m.Command(root, true);
	assert(has("q35") && has("tpm-crb,tpmdev=tpm0"));
	assert(!has("ich9-ahci,id=sata"));
	assert(has("emulator,id=tpm0,path=" + root + "/Windows,, Summit"));
	assert(has("if=pflash,unit=1,format=raw,file=" + root + "/Windows,, Summit/vars.fd"));
	assert(has("order=c,once=d") && has("base=localtime"));
	assert(!has("-bios"));
	m.hardware = true;
	assert(m.PrepareFirmware(root, "/missing").empty());
	args = m.Command(root, true);
	assert(has("nvmm") && has("-bios") && has("/boot/system/data/airVM/firmware/ovmf.bin"));
	assert(has("tpm-crb,tpmdev=tpm0") && has("order=c,once=d"));
	assert(none_of(args.begin(), args.end(), [](const string& a) {
		return a.find("if=pflash") != string::npos;
	}));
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
