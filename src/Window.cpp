#include "Window.h"

#include <Alert.h>
#include <Application.h>
#include <Button.h>
#include <CheckBox.h>
#include <Directory.h>
#include <Entry.h>
#include <FilePanel.h>
#include <LayoutBuilder.h>
#include <ListView.h>
#include <MenuBar.h>
#include <MenuField.h>
#include <MenuItem.h>
#include <MessageRunner.h>
#include <Path.h>
#include <PopUpMenu.h>
#include <Roster.h>
#include <Screen.h>
#include <ScrollView.h>
#include <SeparatorView.h>
#include <StringItem.h>
#include <StringView.h>
#include <TextControl.h>
#include <TextView.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>

using std::string;

enum {
	kNew = 'newM', kSelect = 'selM', kGuest = 'osVM', kSave = 'save',
	kChoose = 'pick', kEject = 'ejct', kFetch = 'load', kBoot = 'boot',
	kStart = 'strt', kShutdown = 'shut', kOff = 'offM', kPoll = 'poll',
	kInstall = 'inst', kInvoke = 'invk', kOpen = 'open'
};

static BStringView*
Label(const char* text, bool bold = false)
{
	auto label = new BStringView(nullptr, text);
	if (bold)
		label->SetFont(be_bold_font);
	label->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
	label->SetExplicitMinSize(BSize(ceilf(label->StringWidth(text)) + 1, B_SIZE_UNSET));
	return label;
}

static BMenuItem*
Action(BMenu* menu, const char* text, uint32 what, char key = 0)
{
	auto item = new BMenuItem(text, new BMessage(what), key);
	menu->AddItem(item);
	return item;
}

static BButton*
Button(const char* text, uint32 what)
{
	return new BButton(text, new BMessage(what));
}

Library::Library(const string& root, const string& settings)
	: BWindow(BRect(80, 80, 780, 485), "airVM", B_TITLED_WINDOW,
		B_AUTO_UPDATE_SIZE_LIMITS | B_ASYNCHRONOUS_CONTROLS | B_QUIT_ON_WINDOW_CLOSE),
	fRoot(root), fSettings(settings)
{
	auto bar = new BMenuBar("commands");
	auto menu = new BMenu("Machine");
	bar->AddItem(menu);
	fNewItem = Action(menu, "New", kNew, 'N');
	fSaveItem = Action(menu, "Create", kSave, 'S');
	Action(menu, "Show Machines in Tracker", kOpen);
	menu->AddSeparatorItem();
	fStartItem = Action(menu, "Start", kStart, 'R');
	fBootItem = Action(menu, "Boot from CD", kBoot, 'B');
	fInstallItem = Action(menu, "Download and Boot", kInstall);
	fShutdownItem = Action(menu, "Shut Down", kShutdown);
	fPowerItem = Action(menu, "Power Off…", kOff);
	menu->AddSeparatorItem();
	Action(menu, "Quit", B_QUIT_REQUESTED, 'Q');
	menu = new BMenu("CD");
	bar->AddItem(menu);
	fChooseItem = Action(menu, "Choose ISO…", kChoose, 'O');
	fFetchItem = Action(menu, "Download ISO", kFetch, 'D');
	fEjectItem = Action(menu, "Eject", kEject, 'E');

	fList = new BListView("machines");
	fList->SetSelectionMessage(new BMessage(kSelect));
	fList->SetInvocationMessage(new BMessage(kInvoke));
	auto scroll = new BScrollView("library", fList, 0, false, true);
	scroll->SetExplicitMinSize(BSize(ceilf(be_plain_font->StringWidth("Summit • Windows 10    ")),
		10 * be_plain_font->Size()));
	fAdd = Button("New", kNew);
	fTitle = Label("New machine", true);
	fName = new BTextControl("Name:", "", nullptr);
	fName->TextView()->SetMaxBytes(100);
	auto systems = new BPopUpMenu("systems");
	for (const Guest& guest : guests)
		Action(systems, guest.name, kGuest);
	fSystem = new BMenuField("System:", systems);
	fMemory = new BTextControl("Memory (MiB):", "", nullptr);
	fDisk = new BTextControl("Disk (GiB):", "", nullptr);
	fHardware = new BCheckBox("Hardware acceleration (NVMM)", nullptr);
	fMedia = Label("No CD inserted");
	fMedia->SetTruncation(B_TRUNCATE_MIDDLE);
	fChoose = Button("Choose ISO…", kChoose);
	fFetch = Button("Download ISO", kFetch);
	fEject = Button("Eject", kEject);
	fSave = Button("Create", kSave);
	fBoot = Button("Boot from CD", kBoot);
	fStart = Button("Start", kStart);
	fStatus = Label("Stopped");
	fStatus->SetTruncation(B_TRUNCATE_END);

	BLayoutBuilder::Group<>(this, B_VERTICAL, 0)
		.Add(bar)
		.AddGroup(B_VERTICAL, B_USE_DEFAULT_SPACING)
			.SetInsets(B_USE_WINDOW_SPACING)
			.AddGroup(B_HORIZONTAL, B_USE_WINDOW_SPACING)
				.AddGroup(B_VERTICAL, B_USE_DEFAULT_SPACING, 0.35f)
					.Add(Label("Machines", true))
					.Add(scroll, 1)
					.AddGroup(B_HORIZONTAL)
						.Add(fAdd)
						.AddGlue()
					.End()
				.End()
				.Add(new BSeparatorView(B_VERTICAL))
				.AddGroup(B_VERTICAL, B_USE_DEFAULT_SPACING, 0.65f)
					.Add(fTitle)
					.AddGrid(B_USE_DEFAULT_SPACING, B_USE_SMALL_SPACING)
						.Add(fName->CreateLabelLayoutItem(), 0, 0)
						.Add(fName->CreateTextViewLayoutItem(), 1, 0)
						.Add(fSystem->CreateLabelLayoutItem(), 0, 1)
						.Add(fSystem->CreateMenuBarLayoutItem(), 1, 1)
						.Add(fMemory->CreateLabelLayoutItem(), 0, 2)
						.Add(fMemory->CreateTextViewLayoutItem(), 1, 2)
						.Add(fDisk->CreateLabelLayoutItem(), 0, 3)
						.Add(fDisk->CreateTextViewLayoutItem(), 1, 3)
						.SetColumnWeight(1, 1)
					.End()
					.Add(fHardware)
					.AddGlue()
					.Add(new BSeparatorView(B_HORIZONTAL))
					.Add(Label("CD drive", true))
					.Add(fMedia)
					.AddGroup(B_HORIZONTAL, B_USE_SMALL_SPACING)
						.Add(fChoose)
						.Add(fFetch)
						.AddGlue()
						.Add(fEject)
					.End()
				.End()
			.End()
			.Add(new BSeparatorView(B_HORIZONTAL))
			.AddGroup(B_HORIZONTAL, B_USE_DEFAULT_SPACING)
				.Add(fStatus, 1)
				.Add(fSave)
				.Add(fBoot)
				.Add(fStart)
			.End()
		.End();

	std::vector<string> names;
	BDirectory dir(root.c_str());
	entry_ref ref;
	while (dir.GetNextRef(&ref) == B_OK) {
		Machine m;
		if (m.Load(root, ref.name))
			names.push_back(ref.name);
	}
	std::sort(names.begin(), names.end());
	for (const auto& name : names)
		fList->AddItem(new BStringItem(name.c_str()));
	if (!names.empty())
		fList->Select(0);
	Select(fList->CurrentSelection());

	BRect frame;
	std::ifstream file(fSettings);
	if (file >> frame.left >> frame.top >> frame.right >> frame.bottom && frame.IsValid()) {
		BRect screen = BScreen(this).Frame();
		ResizeTo(std::min(frame.Width(), screen.Width() - 32),
			std::min(frame.Height(), screen.Height() - 64));
		MoveTo(frame.LeftTop());
		MoveOnScreen();
	} else {
		ResizeTo(53 * be_plain_font->Size(), 31 * be_plain_font->Size());
		CenterOnScreen();
	}
}

Library::~Library()
{
	delete fTimer;
	delete fPanel;
}

void
Library::Status(const string& text)
{
	fStatus->SetText(text.c_str());
	fStatus->SetToolTip(text.c_str());
}

void
Library::Error(const string& text)
{
	(new BAlert("airVM", text.c_str(), "OK", nullptr, nullptr, B_WIDTH_AS_USUAL,
		B_WARNING_ALERT))->Go(nullptr);
}

void
Library::Select(int32 index)
{
	Machine m;
	fNew = index < 0;
	if (!fNew && !m.Load(fRoot, static_cast<BStringItem*>(fList->ItemAt(index))->Text())) {
		fList->DeselectAll();
		Error("Could not read the machine settings.");
		return;
	}
	if (fNew)
		m.hardware = access("/dev/misc/nvmm", F_OK) == 0;
	fName->SetText(m.name.c_str());
	fSystem->Menu()->ItemAt(m.guest)->SetMarked(true);
	fMemory->SetText(std::to_string(m.memory).c_str());
	fDisk->SetText(std::to_string(m.disk).c_str());
	fHardware->SetValue(m.hardware);
	fTitle->SetText(fNew ? "New machine" : "Settings");
	Status(fNew ? "Enter a name to create a machine." : "Stopped");
	SetISO(m.iso);
	if (fNew)
		fName->MakeFocus();
}

void
Library::SetISO(const string& path)
{
	fISO = path;
	fMedia->SetText(path.empty() ? "No CD inserted" : path.substr(path.rfind('/') + 1).c_str());
	fMedia->SetToolTip(path.empty() ? nullptr : path.c_str());
	Refresh();
}

static void
Update(BButton* button, BMenuItem* item, const char* label, bool enabled)
{
	button->SetLabel(label);
	item->SetLabel(label);
	button->SetEnabled(enabled);
	item->SetEnabled(enabled);
}

void
Library::Refresh()
{
	bool idle = !fJob.Active();
	bool running = !idle && fDownload.empty();
	bool downloading = !idle && !running;
	int guest = fSystem->Menu()->IndexOf(fSystem->Menu()->FindMarked());
	fName->SetEnabled(idle && fNew);
	fSystem->SetEnabled(idle && fNew);
	fMemory->SetEnabled(idle);
	fDisk->SetEnabled(idle && fNew);
	fHardware->SetEnabled(idle);
	Update(fAdd, fNewItem, "New", idle);
	Update(fSave, fSaveItem, fNew ? "Create" : "Save", idle);
	Update(fChoose, fChooseItem, "Choose ISO…", idle);
	Update(fEject, fEjectItem, "Eject", idle && !fISO.empty());
	Update(fFetch, fFetchItem, downloading ? "Cancel" :
		guest == Windows ? "Get Windows…" : "Download ISO", downloading || (idle && guest != Other));
	fInstallItem->SetEnabled(idle && fNew && guest >= 0 && guests[guest].image);
	fBootItem->SetEnabled(idle && !fISO.empty());
	fStartItem->SetEnabled(idle && !fNew);
	const char* off = running && fCanceled ? "Force Quit…" : "Power Off…";
	fPowerItem->SetLabel(off);
	fBoot->SetLabel(running ? off : "Boot from CD");
	fBoot->SetEnabled(running || fBootItem->IsEnabled());
	fStart->SetLabel(running ? "Shut Down" : "Start");
	fStart->SetEnabled(running || fStartItem->IsEnabled());
	fShutdownItem->SetEnabled(running);
	fPowerItem->SetEnabled(running);
	SetDefaultButton(idle ? (fNew ? fSave : fStart) : nullptr);
}

static int
Number(const char* text)
{
	if (strlen(text) > 6 || strspn(text, "0123456789") != strlen(text))
		return 0;
	return atoi(text);
}

bool
Library::Save()
{
	Machine m;
	m.name = fName->Text();
	m.guest = fSystem->Menu()->IndexOf(fSystem->Menu()->FindMarked());
	m.memory = Number(fMemory->Text());
	m.disk = Number(fDisk->Text());
	m.hardware = fHardware->Value();
	m.iso = fISO;
	string error = m.Save(fRoot, fNew);
	if (!error.empty()) {
		Error(error);
		return false;
	}
	if (fNew) {
		fNew = false;
		fList->AddItem(new BStringItem(m.name.c_str()));
		fList->Select(fList->CountItems() - 1);
		fList->ScrollToSelection();
		fTitle->SetText("Settings");
	}
	Status("Saved");
	Refresh();
	return true;
}

void
Library::StartJob(const std::vector<string>& args, const string& log)
{
	fTimer = new BMessageRunner(BMessenger(this), BMessage(kPoll), 400000);
	if (fTimer->InitCheck() != B_OK) {
		delete fTimer;
		fTimer = nullptr;
		fDownload.clear();
		Error("Could not monitor the task. Try again.");
		return;
	}
	fLog = log;
	string error = fJob.Start(args, log);
	if (!error.empty()) {
		delete fTimer;
		fTimer = nullptr;
		fDownload.clear();
		Error("Could not start " + args.front() + ".\n" + error);
		return;
	}
	fCanceled = false;
	if (fDownload.empty())
		Status(fHardware->Value() ? "Running with NVMM" : "Running in software");
	else
		Status(RegularFile(fDownload) ? "Verifying cached ISO…" : "Downloading and verifying…");
	Refresh();
}

void
Library::Boot(bool install)
{
	if (install && fISO.empty())
		return;
	if (!fISO.empty() && !RegularFile(fISO)) {
		Error("Choose another ISO or eject the missing CD.\n" + fISO);
		return;
	}
	if (fHardware->Value() && access("/dev/misc/nvmm", F_OK) != 0) {
		Error("NVMM is unavailable. Enable virtualization on the host or turn off hardware acceleration.");
		return;
	}
	if (!Save())
		return;
	Machine m;
	if (!m.Load(fRoot, fName->Text())) {
		Error("Could not reload machine settings.");
		return;
	}
	system_info info;
	if (m.hardware && get_system_info(&info) == B_OK) {
		uint64 available = (info.max_pages - info.used_pages + info.cached_pages)
			* B_PAGE_SIZE / 1048576;
		if (uint64(m.memory) > available) {
			Error("There is not enough free memory to start this machine. "
				"Lower its memory setting or close other applications.");
			return;
		}
	}
	string error = m.PrepareFirmware(fRoot, "/boot/system/data/airVM/firmware");
	if (!error.empty()) {
		Error(error);
		return;
	}
	StartJob(m.Command(fRoot, install), fRoot + "/" + m.name + "/qemu.log");
}

void
Library::Download(bool boot)
{
	int index = fSystem->Menu()->IndexOf(fSystem->Menu()->FindMarked());
	if (index == Windows) {
		const char* url = "https://www.microsoft.com/software-download/windows11";
		if (be_roster->Launch("application/x-vnd.Be-url.https", 1,
				const_cast<char**>(&url)) < B_OK)
			Error(string("Open this address in a browser and choose a Windows ISO.\n") + url);
		return;
	}
	if (index < 0 || !guests[index].image)
		return;
	if (boot && (!fNew || !Save()))
		return;
	fBootAfterDownload = boot;
	string path = fRoot + "/" + guests[index].image;
	fDownload = path;
	StartJob({"/bin/bash", "/boot/system/data/airVM/fetch-iso", path, "--reuse"},
		fRoot + "/download.log");
}

void
Library::Poll()
{
	bool success;
	if (!fJob.Poll(success)) {
		if (!fDownload.empty() && !fCanceled) {
			std::ifstream log(fLog);
			string temp;
			std::getline(log, temp);
			struct stat info;
			if (temp.find(fDownload + ".") == 0) {
				if (stat((temp + "/image").c_str(), &info) == 0)
					Status("Extracting CD image…");
				else if (stat((temp + "/verifying").c_str(), &info) == 0)
					Status("Verifying download…");
				else if (stat((temp + "/download").c_str(), &info) == 0)
					Status("Downloaded " + std::to_string(info.st_size / 1048576) + " MiB");
			}
		}
		return;
	}
	delete fTimer;
	fTimer = nullptr;
	string path;
	path.swap(fDownload);
	if (fCanceled)
		Status(path.empty() ? "Stopped" : "Download canceled");
	else if (!success || (!path.empty() && !RegularFile(path))) {
		Status(path.empty() ? "Guest exited with an error" : "Download failed");
		std::ifstream log(fLog);
		string last, line;
		while (std::getline(log, line))
			if (!line.empty())
				last = line.substr(0, 240);
		Error(last + "\n\nSee " + fLog);
	} else if (!path.empty()) {
		SetISO(path);
		Status("CD ready");
		if (fBootAfterDownload)
			Boot(true);
	} else
		Status("Stopped");
	Refresh();
}

void
Library::MessageReceived(BMessage* message)
{
	if (fJob.Active()) {
		switch (message->what) {
			case kPoll:
				Poll();
				return;
			case kSelect:
				for (int32 i = 0; i < fList->CountItems(); i++) {
					auto item = static_cast<BStringItem*>(fList->ItemAt(i));
					if (!fNew && strcmp(fName->Text(), item->Text()) == 0 && !item->IsSelected())
						fList->Select(i);
				}
				if (fNew)
					fList->DeselectAll();
				return;
			case kStart:
			case kShutdown:
				if (fDownload.empty())
					Status(fJob.Send("system_powerdown\n") ? "Shutdown requested" : "Shutdown failed");
				return;
			case kOff:
			case kBoot:
				if (fDownload.empty()) {
					auto alert = new BAlert("Power off", fCanceled
						? "Force the guest process to quit? This can damage the virtual disk."
						: "Power off immediately? Unsaved guest data may be lost.",
						fCanceled ? "Force Quit" : "Power Off",
						"Cancel", nullptr, B_WIDTH_AS_USUAL, B_WARNING_ALERT);
					alert->SetShortcut(1, B_ESCAPE);
					if (alert->Go() == 0) {
						fJob.Cancel(fCanceled);
						fCanceled = true;
						Status("Stopping…");
						Refresh();
					}
				}
				return;
			case kFetch:
				if (!fDownload.empty()) {
					fCanceled = true;
					fJob.Cancel();
				}
				return;
			case kInstall: case kNew: case kChoose: case kSave: case kEject: case kGuest:
			case B_REFS_RECEIVED: case kInvoke:
				return;
		}
	}
	switch (message->what) {
		case kNew:
			fList->DeselectAll();
			Select(-1);
			break;
		case kSelect:
			Select(fList->CurrentSelection());
			break;
		case kGuest:
		{
			int index = fSystem->Menu()->IndexOf(fSystem->Menu()->FindMarked());
			fMemory->SetText(std::to_string(guests[index].memory).c_str());
			fDisk->SetText(std::to_string(guests[index].disk).c_str());
			// Windows PE stopped during HAL initialization on nested NVMM.
			fHardware->SetValue(index != Windows && access("/dev/misc/nvmm", F_OK) == 0);
			Status(index == Windows ? "Windows preview uses software by default."
				: "Enter a name to create a machine.");
			Refresh();
			break;
		}
		case kOpen:
		{
			entry_ref ref;
			if (get_ref_for_path(fRoot.c_str(), &ref) == B_OK)
				be_roster->Launch(&ref);
			break;
		}
		case kSave:
			Save();
			break;
		case kChoose:
			if (!fPanel) {
				BMessenger target(this);
				fPanel = new BFilePanel(B_OPEN_PANEL, &target, nullptr, B_FILE_NODE,
					false, nullptr, nullptr, true);
				fPanel->SetButtonLabel(B_DEFAULT_BUTTON, "Insert");
			}
			fPanel->Show();
			break;
		case B_REFS_RECEIVED:
		{
			entry_ref ref;
			if (message->FindRef("refs", &ref) == B_OK) {
				BEntry entry(&ref, true);
				BPath path;
				if (entry.IsFile() && entry.GetPath(&path) == B_OK)
					SetISO(path.Path());
			}
			break;
		}
		case kEject:
			SetISO("");
			break;
		case kInstall: case kFetch:
			Download(message->what == kInstall);
			break;
		case kBoot:
			Boot(true);
			break;
		case kStart: case kInvoke:
			if (!fNew)
				Boot(false);
			break;
		case kPoll:
			break;
		default:
			BWindow::MessageReceived(message);
	}
}

bool
Library::QuitRequested()
{
	if (fJob.Active()) {
		Error(fDownload.empty() ? "Shut down the machine before quitting airVM."
			: "Wait for the download to finish or cancel it first.");
		return false;
	}
	BRect frame = Frame();
	std::ofstream(fSettings) << frame.left << ' ' << frame.top << ' '
		<< frame.right << ' ' << frame.bottom << '\n';
	return true;
}
