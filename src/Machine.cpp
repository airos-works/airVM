#include "Machine.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <sstream>

using std::string;

bool
RegularFile(const string& path)
{
	struct stat info;
	return lstat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode) && info.st_size > 0;
}

static string
WriteNew(const string& path, const string& data)
{
	int fd = open(path.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600);
	if (fd < 0)
		return strerror(errno);
	size_t offset = 0;
	while (offset < data.size()) {
		ssize_t n = write(fd, data.data() + offset, data.size() - offset);
		if (n < 0 && errno == EINTR)
			continue;
		if (n <= 0)
			break;
		offset += n;
	}
	bool ok = offset == data.size() && fsync(fd) == 0;
	if (close(fd) != 0 || !ok) {
		string error = strerror(errno);
		unlink(path.c_str());
		return error;
	}
	return {};
}

// Like airDroid, start with four 64 KiB clusters. One L1 cluster covers
// 4 TiB, comfortably above our 2 TiB disk limit. BFS has no sparse files.
static string
BlankDisk(int gib)
{
	constexpr int cluster = 65536;
	string data(4 * cluster, '\0');
	auto put = [&](int pos, uint64_t value, int bytes = 4) {
		while (bytes > 0) {
			data[pos + --bytes] = value & 255;
			value >>= 8;
		}
	};
	put(0, 0x514649fb);
	put(4, 3);
	put(20, 16);
	put(24, uint64_t(gib) << 30, 8);
	put(36, 2 * gib); // each L2 table maps 512 MiB
	put(40, 3 * cluster, 8);
	put(48, cluster, 8);
	put(56, 1);
	put(96, 4);
	put(100, 104);
	put(cluster, 2 * cluster, 8);
	for (int i = 0; i < 4; i++)
		put(2 * cluster + i * 2, 1, 2);
	return data;
}

string
Machine::Validate() const
{
	if (name.empty() || name.size() > 100 || name.front() == '.' || name.front() == ' '
		|| name.back() == ' ' || name.find_first_of("/\r\n") != string::npos)
		return "Use a name without slashes, a leading dot or extra spaces.";
	if (guest < 0 || size_t(guest) >= std::size(guests))
		return "Choose a guest system.";
	if (memory < 256 || memory > 131072)
		return "Enter between 256 and 131072 MiB of memory.";
	if (disk < 1 || disk > 2048)
		return "Enter between 1 and 2048 GiB of disk space.";
	if (guest == Windows && (memory < 4096 || disk < 64))
		return "Allocate at least 4096 MiB of memory and 64 GiB of disk space for Windows 11.";
	if (!iso.empty() && (iso[0] != '/' || iso.find_first_of("\r\n") != string::npos))
		return "Choose an ISO file.";
	return {};
}

string
Machine::Save(const string& root, bool create) const
{
	string error = Validate();
	if (!error.empty())
		return error;
	const string dir = root + "/" + name;
	const string diskPath = dir + "/disk.qcow2";
	if (create) {
		if (mkdir(dir.c_str(), 0700) != 0)
			return errno == EEXIST ? "That name is already in use." : strerror(errno);
		error = WriteNew(diskPath, BlankDisk(disk));
		if (!error.empty()) {
			rmdir(dir.c_str());
			return error;
		}
	} else {
		Machine saved;
		if (!saved.Load(root, name) || saved.disk != disk || !RegularFile(diskPath))
			return "Check the original machine folder and disk.";
	}

	std::ostringstream config;
	config << "airVM1 " << guest << ' ' << memory << ' ' << disk << ' '
		<< hardware << ' ' << std::quoted(iso) << '\n';
	const string path = dir + "/settings";
	const string temp = path + "." + std::to_string(getpid());
	error = WriteNew(temp, config.str());
	if (error.empty() && rename(temp.c_str(), path.c_str()) != 0) {
		error = strerror(errno);
		unlink(temp.c_str());
	}
	if (create && !error.empty()) {
		unlink(diskPath.c_str());
		rmdir(dir.c_str());
	}
	return error;
}

bool
Machine::Load(const string& root, const string& folder)
{
	name = folder;
	string dir = root + "/" + name;
	struct stat info;
	if (lstat(dir.c_str(), &info) != 0 || !S_ISDIR(info.st_mode)
		|| !RegularFile(dir + "/settings"))
		return false;
	std::ifstream file(dir + "/settings");
	string version;
	return (file >> version >> guest >> memory >> disk >> hardware >> std::quoted(iso))
		&& version == "airVM1" && Validate().empty();
}

// UEFI variables belong to the machine, alongside its disk and TPM state.
// Never replace saved variables on a subsequent boot.
string
Machine::PrepareFirmware(const string& root, const string& firmware) const
{
	if (guest != Windows || hardware)
		return {};
	string vars = root + "/" + name + "/vars.fd";
	if (RegularFile(vars))
		return {};
	std::ifstream file(firmware + "/vars.fd", std::ios::binary);
	if (!file)
		return "The Windows firmware template is missing. Reinstall airVM.";
	std::ostringstream bytes;
	bytes << file.rdbuf();
	if (!bytes || file.bad())
		return "Could not read the Windows firmware template.";
	return WriteNew(vars, bytes.str());
}

// QEMU parses commas within -drive and -name even with direct argv.
static string
Escape(const string& value)
{
	string result;
	for (char c : value) {
		if (c == ',')
			result += ',';
		result += c;
	}
	return result;
}

std::vector<string>
Machine::Command(const string& root, bool install) const
{
	const string dir = Escape(root + "/" + name);
	// SeaBIOS text mode can stay black on Q35 under NVMM. Add AHCI
	// to the PC board for DMA transfers from large installer CDs.
	// Windows uses Q35's built-in SATA ports with UEFI. Other keeps IDE.
	const bool addSata = guest != Windows && guest != Other;
	std::vector<string> args = {
		"/boot/system/lib/airVM/qemu-system-x86_64",
		"-L", "/boot/system/data/airVM/firmware",
		"-name", "guest=" + Escape(name), "-machine", guest == Windows ? "q35" : "pc",
		"-accel", hardware ? "nvmm" : "tcg",
		"-cpu", hardware ? "host" : "max", "-smp", "2",
		"-m", std::to_string(memory), "-display", "sdl,gl=off,show-cursor=on",
		"-vga", "std", "-global", "VGA.xres=1024", "-global", "VGA.yres=768",
		"-device", "qemu-xhci", "-device", "usb-tablet",
		"-netdev", "user,id=net", "-device", "e1000,netdev=net,romfile=",
		"-serial", "none", "-parallel", "none", "-monitor", "stdio",
		"-rtc", guest == Windows ? "base=localtime" : "base=utc",
		"-boot", install ? "order=c,once=d" : "order=c"
	};
	if (addSata)
		args.insert(args.end(), {"-device", "ich9-ahci,id=sata"});
	const string diskPort = addSata ? "if=none,id=hd" : "if=ide,index=0";
	args.insert(args.end(), {"-drive", diskPort + ",format=qcow2,file=" + dir + "/disk.qcow2"});
	if (addSata)
		args.insert(args.end(), {"-device", "ide-hd,bus=sata.0,drive=hd"});
	if (guest == Windows) {
		// NVMM stalls while EDK II rewrites flash. A combined ROM boots
		// with volatile variables. TCG retains its per-machine flash.
		if (hardware) {
			args.insert(args.end(), {"-bios", "/boot/system/data/airVM/firmware/ovmf.bin"});
		} else {
			args.insert(args.end(), {
				"-drive", "if=pflash,unit=0,format=raw,readonly=on,file=/boot/system/data/airVM/firmware/uefi.fd",
				"-drive", "if=pflash,unit=1,format=raw,file=" + dir + "/vars.fd"
			});
		}
		// Windows PE accesses CRB_CTRL_CMD_LADDR at 0xfed4005c
		// with an operation NVMM cannot emulate. Use the TIS interface.
		args.insert(args.end(), {
			"-tpmdev", "emulator,id=tpm0,path=" + dir,
			"-device", "tpm-tis,tpmdev=tpm0"
		});
	}
	if (!iso.empty()) {
		const string cdPort = addSata ? "if=none,id=cd" : "if=ide,index=2";
		args.insert(args.end(), {"-drive",
			cdPort + ",media=cdrom,format=raw,readonly=on,file=" + Escape(iso)});
		if (addSata)
			args.insert(args.end(), {"-device", "ide-cd,bus=sata.2,drive=cd"});
	}
	return args;
}
