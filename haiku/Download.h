#ifndef VWGET_DOWNLOAD_H
#define VWGET_DOWNLOAD_H

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <string>

#include <curl/curl.h>

class Download {
public:
	Download(std::string url, std::string destination);

	static bool SuggestedName(const std::string& url, std::string& name);
	void Run();
	void SetPaused(bool paused) { fPauseRequested = paused; }
	void Cancel() { fCancelRequested = true; }
	bool IsDone() const { return fDone.load(); }
	bool WasCanceled() const { return fCanceled; }
	const std::string& Error() const { return fError; }
	uint64_t Bytes() const { return fBytes.load(); }
	uint64_t Total() const { return fTotal.load(); }

private:
	static size_t Write(char* data, size_t size, size_t count, void* context);
	static int Progress(void* context, curl_off_t total, curl_off_t,
		curl_off_t, curl_off_t);
	void Transfer();

	std::string fUrl;
	std::string fDestination;
	std::string fError;
	std::atomic<bool> fPauseRequested{false};
	std::atomic<bool> fCancelRequested{false};
	std::atomic<bool> fDone{false};
	std::atomic<uint64_t> fBytes{0};
	std::atomic<uint64_t> fTotal{0};
	bool fCanceled = false;
	bool fReceivePaused = false;
	FILE* fOutput = nullptr;
};

#endif
