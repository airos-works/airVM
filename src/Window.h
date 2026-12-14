#pragma once

#include "Machine.h"
#include "Process.h"

#include <Window.h>

class BButton;
class BCheckBox;
class BFilePanel;
class BListView;
class BMenuField;
class BMenuItem;
class BMessageRunner;
class BStringView;
class BTextControl;

class Library : public BWindow {
public:
	Library(const std::string& root, const std::string& settings);
	~Library() override;
	void MessageReceived(BMessage*) override;
	bool QuitRequested() override;

private:
	void Select(int32 index);
	void SetISO(const std::string& path);
	void Refresh();
	bool Save();
	void Boot(bool install);
	void Download(bool boot);
	void Poll();
	void Status(const std::string& text);
	void Error(const std::string& text);
	void StartJob(const std::vector<std::string>& args, const std::string& log);

	std::string fRoot, fSettings, fISO, fLog, fDownload;
	bool fNew = true, fCanceled = false, fBootAfterDownload = false;
	Process fJob;
	BMessageRunner* fTimer = nullptr;
	BFilePanel* fPanel = nullptr;
	BListView* fList;
	BStringView *fTitle, *fMedia, *fStatus;
	BTextControl *fName, *fMemory, *fDisk;
	BMenuField* fSystem;
	BCheckBox* fHardware;
	BButton *fAdd, *fChoose, *fEject, *fFetch, *fSave, *fBoot, *fStart;
	BMenuItem *fNewItem, *fSaveItem, *fBootItem, *fStartItem, *fShutdownItem,
		*fInstallItem, *fPowerItem, *fChooseItem, *fEjectItem, *fFetchItem;
};
