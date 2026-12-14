#include "AboutWindow.h"
#include "Download.h"

#include <Alert.h>
#include <Application.h>
#include <AppFileInfo.h>
#include <Button.h>
#include <Entry.h>
#include <File.h>
#include <FilePanel.h>
#include <FindDirectory.h>
#include <LayoutBuilder.h>
#include <MessageRunner.h>
#include <Path.h>
#include <Roster.h>
#include <Screen.h>
#include <String.h>
#include <StatusBar.h>
#include <StringView.h>
#include <TextControl.h>
#include <Window.h>

#include <algorithm>
#include <cstring>
#include <memory>

namespace {

constexpr char kSignature[] = "application/x-vnd.slema-vwget";
constexpr float kMinimumWindowWidth = 600;
constexpr float kWindowWidth = 650;
constexpr float kWindowHeight = 145;
constexpr char kWindowPositionFile[] = "VWGet_window";
constexpr char kWindowPositionKey[] = "position";
constexpr uint32 kChoose = 'vwCH';
constexpr uint32 kPause = 'vwPA';
constexpr uint32 kCancel = 'vwCA';
constexpr uint32 kClear = 'vwCL';
constexpr uint32 kUpdate = 'vwUP';
constexpr uint32 kOpenUrl = 'vwUR';


bool IsOnScreen(BRect frame) {
	BScreen screen;
	while (screen.IsValid()) {
		if (screen.Frame().Contains(frame))
			return true;
		if (screen.SetToNext() != B_OK)
			break;
	}
	return false;
}
//---------------------------------------------------------------------------------------------------------------------------------//


status_t WindowPositionPath(BPath& path) {
	status_t status = find_directory(B_USER_SETTINGS_DIRECTORY, &path);
	if (status != B_OK)
		return status;
	return path.Append(kWindowPositionFile);
}
//---------------------------------------------------------------------------------------------------------------------------------//


class DownloadWindow : public BWindow {
public:
	DownloadWindow();
	~DownloadWindow() override;
	void MessageReceived(BMessage* message) override;
	bool QuitRequested() override;

private:
	void RestorePosition();
	void SavePosition();
	void ChooseDestination();
	void StartDownload(const BMessage& message);
	void UpdateTransfer();
	void UpdateControls();
	void CancelTransfer();
	static int32 RunTransfer(void* data);

	BTextControl* fUrl;
	BButton* fDownloadButton;
	BButton* fClearButton;
	BButton* fPauseButton;
	BButton* fCancelButton;
	BStatusBar* fProgress;
	BStringView* fStatus;
	BFilePanel fSavePanel;
	std::unique_ptr<BMessageRunner> fUpdates;
	std::unique_ptr<Download> fTransfer;
	std::string fPendingUrl;
	thread_id fWorker = -1;
	bigtime_t fSampleTime = 0;
	uint64_t fSampleBytes = 0;
	double fRate = 0;
	bool fPaused = false;
	bool fCanceling = false;
	bool fClosing = false;
};


DownloadWindow::DownloadWindow()
	:
	BWindow(BRect(100, 100, 100 + kWindowWidth, 100 + kWindowHeight),
		"VWGet", B_TITLED_WINDOW,
		B_AUTO_UPDATE_SIZE_LIMITS | B_QUIT_ON_WINDOW_CLOSE),
	fUrl(new BTextControl("url", "URL:", "", new BMessage(kChoose))),
	fDownloadButton(new BButton("download", "Download" B_UTF8_ELLIPSIS,
		new BMessage(kChoose))),
	fClearButton(new BButton("clear", "Clear", new BMessage(kClear))),
	fPauseButton(new BButton("pause", "Pause", new BMessage(kPause))),
	fCancelButton(new BButton("cancel", "Cancel", new BMessage(kCancel))),
	fProgress(new BStatusBar("progress", nullptr, nullptr)),
	fStatus(new BStringView("status", "Enter a download URL.")),
	fSavePanel(B_SAVE_PANEL)
{
	fSavePanel.SetTarget(BMessenger(this));
	BPath home;
	if (find_directory(B_USER_DIRECTORY, &home) == B_OK)
		fSavePanel.SetPanelDirectory(home.Path());
	fStatus->SetTruncation(B_TRUNCATE_END);
	// A BStringView normally caps its width at its text width.
	fStatus->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
	fStatus->SetExplicitAlignment(
		BAlignment(B_ALIGN_USE_FULL_WIDTH, B_ALIGN_VERTICAL_CENTER));
	fUrl->SetExplicitAlignment(
		BAlignment(B_ALIGN_USE_FULL_WIDTH, B_ALIGN_VERTICAL_CENTER));

	BLayoutBuilder::Group<>(this, B_VERTICAL, B_USE_DEFAULT_SPACING)
		.SetInsets(B_USE_WINDOW_INSETS)
		.SetExplicitMinSize(BSize(kMinimumWindowWidth, B_SIZE_UNSET))
		.SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET))
		.AddGroup(B_HORIZONTAL)
			.Add(fUrl, 1.0f)
			.Add(fClearButton, 0.0f)
			.Add(fDownloadButton, 0.0f)
		.End()
		.Add(fProgress)
		.Add(fStatus)
		.AddGroup(B_HORIZONTAL)
			.Add(new BButton("about", "About", new BMessage(B_ABOUT_REQUESTED)))
			.AddGlue()
			.Add(fPauseButton)
			.Add(fCancelButton)
		.End();
	UpdateSizeLimits();
	ResizeTo(kWindowWidth, kWindowHeight);
	RestorePosition();
	fDownloadButton->MakeDefault(true);
	fUrl->MakeFocus(true);
	UpdateControls();
}


DownloadWindow::~DownloadWindow()
{
	if (fTransfer) {
		fTransfer->Cancel();
		status_t result;
		wait_for_thread(fWorker, &result);
	}
}


void DownloadWindow::RestorePosition() {
	BPath path;
	if (WindowPositionPath(path) == B_OK) {
		BFile file(path.Path(), B_READ_ONLY);
		BMessage settings;
		BPoint position;
		if (file.InitCheck() == B_OK && settings.Unflatten(&file) == B_OK
			&& settings.FindPoint(kWindowPositionKey, &position) == B_OK) {
			BRect restoredFrame = DecoratorFrame().OffsetByCopy(
				position - Frame().LeftTop());
			if (IsOnScreen(restoredFrame)) {
				MoveTo(position);
				return;
			}
		}
	}
	CenterOnScreen();
}
//---------------------------------------------------------------------------------------------------------------------------------//


void DownloadWindow::SavePosition() {
	BPath path;
	if (WindowPositionPath(path) != B_OK)
		return;

	if (!IsOnScreen(DecoratorFrame())) {
		BEntry savedPosition(path.Path());
		savedPosition.Remove();
		return;
	}

	BMessage settings;
	if (settings.AddPoint(kWindowPositionKey, Frame().LeftTop()) != B_OK)
		return;

	BString temporary(path.Path());
	temporary << ".tmp";
	BFile file(temporary.String(), B_WRITE_ONLY | B_CREATE_FILE | B_ERASE_FILE);
	if (file.InitCheck() != B_OK)
		return;
	const status_t written = settings.Flatten(&file);
	file.Unset();

	BEntry stagedPosition(temporary.String());
	if (written != B_OK || stagedPosition.Rename(path.Path(), true) != B_OK)
		stagedPosition.Remove();
}
//---------------------------------------------------------------------------------------------------------------------------------//


void
DownloadWindow::MessageReceived(BMessage* message)
{
	switch (message->what) {
		case kOpenUrl:
			if (!fTransfer && fPendingUrl.empty()) {
				const char* url;
				if (message->FindString("url", &url) == B_OK) {
					fUrl->SetText(url);
					ChooseDestination();
				}
			}
			break;
		case kChoose:
			ChooseDestination();
			break;
		case kClear:
			if (!fTransfer && fPendingUrl.empty()) {
				fUrl->SetText("");
				fProgress->Reset();
				fStatus->SetText("Enter a download URL.");
				fUrl->MakeFocus(true);
			}
			break;
		case B_SAVE_REQUESTED:
			StartDownload(*message);
			break;
		case B_CANCEL:
		{
			void* source;
			if (message->FindPointer("source", &source) == B_OK && source == &fSavePanel) {
				fPendingUrl.clear();
				UpdateControls();
			}
			break;
		}
		case kPause:
			if (fTransfer && !fCanceling) {
				fPaused = !fPaused;
				fTransfer->SetPaused(fPaused);
				fSampleTime = system_time();
				fSampleBytes = fTransfer->Bytes();
				fRate = 0;
				UpdateControls();
				UpdateTransfer();
			}
			break;
		case kCancel:
			CancelTransfer();
			break;
		case kUpdate:
			UpdateTransfer();
			break;
		case B_ABOUT_REQUESTED:
			be_app->PostMessage(B_ABOUT_REQUESTED);
			break;
		default:
			BWindow::MessageReceived(message);
	}
}


bool DownloadWindow::QuitRequested() {
	if (!fTransfer) {
		SavePosition();
		return true;
	}

	if (!fClosing) {
		auto* alert = new BAlert("Quit VWGet?", "Cancel the current download and quit?",
			"Keep Downloading", "Cancel and Quit", nullptr, B_WIDTH_AS_USUAL,
			B_WARNING_ALERT);
		alert->SetShortcut(0, B_ESCAPE);
		if (alert->Go() == 1) {
			fClosing = true;
			CancelTransfer();
		}
	}
	return false;
}
//---------------------------------------------------------------------------------------------------------------------------------//


void
DownloadWindow::ChooseDestination()
{
	if (fTransfer || !fPendingUrl.empty())
		return;

	BString url(fUrl->Text());
	url.Trim();
	std::string name;
	if (!Download::SuggestedName(url.String(), name)) {
		fStatus->SetText("Enter a valid HTTP, HTTPS, FTP or FTPS URL.");
		fUrl->MakeFocus(true);
		return;
	}

	fPendingUrl = url.String();
	UpdateControls();
	fSavePanel.SetSaveText(name.c_str());
	fSavePanel.Show();
}


void
DownloadWindow::StartDownload(const BMessage& message)
{
	if (fTransfer || fPendingUrl.empty())
		return;

	std::string url;
	url.swap(fPendingUrl);
	entry_ref directory;
	const char* name;
	BPath destination;
	if (message.FindRef("directory", &directory) != B_OK
		|| message.FindString("name", &name) != B_OK
		|| name[0] == '\0' || strcmp(name, ".") == 0 || strcmp(name, "..") == 0
		|| strchr(name, '/') != nullptr
		|| destination.SetTo(&directory) != B_OK || destination.Append(name) != B_OK) {
		fStatus->SetText("Could not open the selected destination.");
		UpdateControls();
		return;
	}

	fTransfer.reset(new Download(url, destination.Path()));
	BMessage tick(kUpdate);
	fUpdates.reset(new BMessageRunner(BMessenger(this), &tick, 250000));
	if (fUpdates->InitCheck() != B_OK) {
		fUpdates.reset();
		fTransfer.reset();
		fStatus->SetText("Could not schedule progress updates.");
		UpdateControls();
		return;
	}

	fWorker = spawn_thread(RunTransfer, "VWGet download", B_NORMAL_PRIORITY,
		fTransfer.get());
	if (fWorker < B_OK) {
		fUpdates.reset();
		fTransfer.reset();
		fStatus->SetText("Could not start the download worker.");
		UpdateControls();
		return;
	}
	resume_thread(fWorker);

	fPaused = false;
	fCanceling = false;
	fSampleTime = system_time();
	fSampleBytes = 0;
	fRate = 0;
	fProgress->Reset();
	fStatus->SetText("Connecting" B_UTF8_ELLIPSIS);
	UpdateControls();
}


void
DownloadWindow::UpdateTransfer()
{
	if (!fTransfer)
		return;

	if (fTransfer->IsDone()) {
		status_t result;
		wait_for_thread(fWorker, &result);
		if (fTransfer->WasCanceled()) {
			fProgress->Reset();
			fStatus->SetText("Download canceled.");
		} else if (!fTransfer->Error().empty()) {
			BString error("Download failed. ");
			error << fTransfer->Error().c_str();
			fStatus->SetText(error.String());
		} else {
			fProgress->SetTo(100);
			fStatus->SetText("Download complete.");
		}
		fTransfer.reset();
		fUpdates.reset();
		fWorker = -1;
		UpdateControls();
		if (fClosing)
			PostMessage(B_QUIT_REQUESTED);
		return;
	}

	const uint64_t bytes = fTransfer->Bytes();
	const uint64_t total = fTransfer->Total();
	if (total != 0)
		fProgress->SetTo(std::min(100.0, 100.0 * bytes / total));

	if (fCanceling || fPaused) {
		fStatus->SetText(fCanceling ? "Canceling" B_UTF8_ELLIPSIS : "Paused.");
		return;
	}

	bigtime_t now = system_time();
	if (now - fSampleTime >= 1000000) {
		fRate = (bytes - fSampleBytes) * 1000000.0 / (now - fSampleTime);
		fSampleTime = now;
		fSampleBytes = bytes;
	}

	if (bytes == 0) {
		fStatus->SetText("Connecting" B_UTF8_ELLIPSIS);
		return;
	}

	BString status;
	if (total != 0) {
		status.SetToFormat("%.2f / %.2f MiB  ·  %.1f KiB/s",
			bytes / 1048576.0, total / 1048576.0, fRate / 1024.0);
		if (total > bytes && fRate >= 1) {
			BString remaining;
			remaining.SetToFormat("  ·  %.0f s left", (total - bytes) / fRate);
			status << remaining;
		}
	} else {
		status.SetToFormat("%.2f MiB  ·  %.1f KiB/s",
			bytes / 1048576.0, fRate / 1024.0);
	}
	fStatus->SetText(status.String());
}


void
DownloadWindow::UpdateControls()
{
	const bool busy = fTransfer != nullptr;
	const bool canStart = !busy && fPendingUrl.empty();
	fUrl->SetEnabled(canStart);
	fDownloadButton->SetEnabled(canStart);
	fClearButton->SetEnabled(canStart);
	fPauseButton->SetLabel(fPaused && busy ? "Resume" : "Pause");
	fPauseButton->SetEnabled(busy && !fCanceling);
	fCancelButton->SetEnabled(busy && !fCanceling);
}


void
DownloadWindow::CancelTransfer()
{
	if (fTransfer && !fCanceling) {
		fCanceling = true;
		fTransfer->Cancel();
		UpdateControls();
		UpdateTransfer();
	}
}


int32
DownloadWindow::RunTransfer(void* data)
{
	static_cast<Download*>(data)->Run();
	return B_OK;
}


class VWGetApplication : public BApplication {
public:
	VWGetApplication()
		:
		BApplication(kSignature) {
		auto* window = new DownloadWindow();
		app_info appInfo;
		if (GetAppInfo(&appInfo) == B_OK) {
			BFile executable(&appInfo.ref, B_READ_ONLY);
			BAppFileInfo metadata(&executable);
			metadata.SetInfoLocation(B_USE_RESOURCES);
			version_info version{};
			if (metadata.GetVersionInfo(&version, B_APP_VERSION_KIND) == B_OK
				&& version.short_info[0] != '\0') {
				window->SetTitle(version.short_info);
				fVersion.SetTo(version.short_info).RemoveFirst("VWGet ");
			}
		}
		fWindow = BMessenger(window);
		window->Show();
	}
//---------------------------------------------------------------------------------------------------------------------------------//


	void AboutRequested() override {
		(new AboutWindow(fVersion.String()))->Show();
	}
//---------------------------------------------------------------------------------------------------------------------------------//


	void ArgvReceived(int32 argc, char** argv) override
	{
		if (argc == 2) {
			BMessage message(kOpenUrl);
			message.AddString("url", argv[1]);
			fWindow.SendMessage(&message);
		}
	}

private:
	BString fVersion;
	BMessenger fWindow;
};

} // namespace


int
main()
{
	const CURLcode result = curl_global_init(CURL_GLOBAL_DEFAULT);
	if (result != CURLE_OK) {
		fprintf(stderr, "VWGet: %s\n", curl_easy_strerror(result));
		return 1;
	}

	{
		VWGetApplication app;
		app.Run();
	}
	curl_global_cleanup();
	return 0;
}
