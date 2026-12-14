#include "Download.h"

#include <cerrno>
#include <cstring>
#include <memory>
#include <utility>

#include <strings.h>
#include <unistd.h>

namespace {

constexpr char kProtocols[] = "http,https,ftp,ftps";

} // namespace

Download::Download(std::string url, std::string destination)
	:
	fUrl(std::move(url)),
	fDestination(std::move(destination))
{
}


bool
Download::SuggestedName(const std::string& url, std::string& name)
{
	std::unique_ptr<CURLU, decltype(&curl_url_cleanup)> parsed(
		curl_url(), curl_url_cleanup);
	if (!parsed || curl_url_set(parsed.get(), CURLUPART_URL, url.c_str(), 0) != CURLUE_OK)
		return false;

	char* schemeText = nullptr;
	if (curl_url_get(parsed.get(), CURLUPART_SCHEME, &schemeText, 0) != CURLUE_OK)
		return false;
	std::string scheme(schemeText);
	curl_free(schemeText);
	if (scheme != "http" && scheme != "https" && scheme != "ftp" && scheme != "ftps")
		return false;

	name = "download";
	char* pathText = nullptr;
	if (curl_url_get(parsed.get(), CURLUPART_PATH, &pathText, 0) != CURLUE_OK)
		return true;
	std::string path(pathText);
	curl_free(pathText);
	const std::string leaf = path.substr(path.find_last_of('/') + 1);
	int length = 0;
	char* decoded = curl_easy_unescape(nullptr, leaf.c_str(), 0, &length);
	if (decoded != nullptr) {
		std::string candidate(decoded, length);
		curl_free(decoded);
		if (!candidate.empty() && candidate != "." && candidate != ".."
			&& candidate.find('/') == std::string::npos
			&& candidate.find('\0') == std::string::npos && candidate.size() < 256) {
			name = std::move(candidate);
		}
	}
	return true;
}


void
Download::Run()
{
	Transfer();
	fDone = true;
}


void
Download::Transfer()
{
	std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> easy(
		curl_easy_init(), curl_easy_cleanup);
	std::unique_ptr<CURLM, decltype(&curl_multi_cleanup)> multi(
		curl_multi_init(), curl_multi_cleanup);
	if (!easy || !multi) {
		fError = "Could not initialize libcurl.";
		return;
	}

	// Stage on the destination volume so a completed file can be renamed atomically.
	std::string temporary = fDestination.substr(0, fDestination.find_last_of('/') + 1);
	temporary += ".VWGet-XXXXXX";
	int fd = mkstemp(temporary.data());
	if (fd < 0) {
		fError = strerror(errno);
		return;
	}

	fOutput = fdopen(fd, "wb");
	if (fOutput == nullptr) {
		fError = strerror(errno);
		close(fd);
		unlink(temporary.c_str());
		return;
	}

	char error[CURL_ERROR_SIZE] = {};
	curl_easy_setopt(easy.get(), CURLOPT_URL, fUrl.c_str());
	curl_easy_setopt(easy.get(), CURLOPT_PROTOCOLS_STR, kProtocols);
	curl_easy_setopt(easy.get(), CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
	curl_easy_setopt(easy.get(), CURLOPT_FOLLOWLOCATION, 1L);
	curl_easy_setopt(easy.get(), CURLOPT_MAXREDIRS, 10L);
	curl_easy_setopt(easy.get(), CURLOPT_FAILONERROR, 1L);
	curl_easy_setopt(easy.get(), CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(easy.get(), CURLOPT_CONNECTTIMEOUT, 20L);
	curl_easy_setopt(easy.get(), CURLOPT_FTP_RESPONSE_TIMEOUT, 30L);
	curl_easy_setopt(easy.get(), CURLOPT_ERRORBUFFER, error);
	curl_easy_setopt(easy.get(), CURLOPT_WRITEFUNCTION, &Download::Write);
	curl_easy_setopt(easy.get(), CURLOPT_WRITEDATA, this);
	curl_easy_setopt(easy.get(), CURLOPT_XFERINFOFUNCTION, &Download::Progress);
	curl_easy_setopt(easy.get(), CURLOPT_XFERINFODATA, this);
	curl_easy_setopt(easy.get(), CURLOPT_NOPROGRESS, 0L);

	int running = 1;
	CURLcode result = CURLE_ABORTED_BY_CALLBACK;
	CURLMcode multiResult = curl_multi_add_handle(multi.get(), easy.get());
	if (multiResult == CURLM_OK) {
		while (running && !fCancelRequested) {
			if (fReceivePaused && !fPauseRequested) {
				fReceivePaused = false;
				result = curl_easy_pause(easy.get(), CURLPAUSE_CONT);
				if (result != CURLE_OK)
					break;
			}

			multiResult = curl_multi_perform(multi.get(), &running);
			if (multiResult != CURLM_OK || !running)
				break;
			multiResult = curl_multi_poll(multi.get(), nullptr, 0, 100, nullptr);
			if (multiResult != CURLM_OK)
				break;
		}

		int messagesLeft;
		while (CURLMsg* message = curl_multi_info_read(multi.get(), &messagesLeft)) {
			if (message->msg == CURLMSG_DONE)
				result = message->data.result;
		}
		curl_multi_remove_handle(multi.get(), easy.get());
	}

	long response = 0;
	char* scheme = nullptr;
	curl_easy_getinfo(easy.get(), CURLINFO_RESPONSE_CODE, &response);
	curl_easy_getinfo(easy.get(), CURLINFO_SCHEME, &scheme);
	bool http = scheme != nullptr && (strcasecmp(scheme, "http") == 0
		|| strcasecmp(scheme, "https") == 0);
	int closed = fclose(fOutput);
	fOutput = nullptr;
	fCanceled = fCancelRequested.load();

	if (!fCanceled && fError.empty()) {
		if (closed != 0)
			fError = strerror(errno);
		else if (multiResult != CURLM_OK)
			fError = curl_multi_strerror(multiResult);
		else if (result != CURLE_OK)
			fError = error[0] != '\0' ? error : curl_easy_strerror(result);
		else if (http && (response < 200 || response >= 300 || response == 206))
			fError = "Unexpected HTTP response: " + std::to_string(response);
		else if (rename(temporary.c_str(), fDestination.c_str()) != 0)
			fError = strerror(errno);
		else
			return;
	}

	unlink(temporary.c_str());
}


size_t
Download::Write(char* data, size_t size, size_t count, void* context)
{
	auto& download = *static_cast<Download*>(context);
	if (download.fCancelRequested)
		return 0;
	if (download.fPauseRequested) {
		download.fReceivePaused = true;
		return CURL_WRITEFUNC_PAUSE;
	}
	const size_t bytes = size * count;
	const size_t written = fwrite(data, 1, bytes, download.fOutput);
	download.fBytes += written;
	if (written != bytes)
		download.fError = strerror(errno);
	return written;
}


int
Download::Progress(void* context, curl_off_t total, curl_off_t, curl_off_t, curl_off_t)
{
	auto& download = *static_cast<Download*>(context);
	download.fTotal = total > 0 ? static_cast<uint64_t>(total) : 0;
	return download.fCancelRequested ? 1 : 0;
}
