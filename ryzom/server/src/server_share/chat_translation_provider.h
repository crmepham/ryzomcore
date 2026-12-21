// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2026  Winch Gate Property Limited
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU Affero General Public License as
// published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful, but
// WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU Affero General Public License for more details.
//
// You should have received a copy of the GNU Affero General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

#ifndef RY_CHAT_TRANSLATION_PROVIDER_H
#define RY_CHAT_TRANSLATION_PROVIDER_H

#include "nel/misc/mutex.h"
#include "nel/misc/types_nl.h"
#include "nel/web/http_client_curl.h"

#include <atomic>
#include <map>
#include <string>
#include <vector>

namespace TRANSLATION {

/// One translation request: one chat line (already masked, see CChatTranslator, UTF-8) and every
/// language it is wanted in. One provider call answers the whole line.
struct CRequest
{
	std::string Text;
	std::vector<std::string> Targets; // lower-case whitelist codes, e.g. "de", no duplicates

	CRequest() { }
	CRequest(const std::string &text, const std::vector<std::string> &targets)
	    : Text(text)
	    , Targets(targets)
	{
	}
	CRequest(const std::string &text, const std::string &target)
	    : Text(text)
	{
		Targets.push_back(target);
	}
};

/// The outcome of one provider call. Guards, cache and queueing stay in CChatTranslator; a provider
/// only turns one request into one model answer. Player text never ends up in Error.
struct CResult
{
	enum TStatus
	{
		Ok,
		Skipped,
		Failed
	};

	enum TReason
	{
		None,
		Disabled, // CNullProvider
		NotInitialised,
		Unsupported, // target language outside the whitelist
		Unparsed, // answer is not one JSON object with the source and the translations
		Empty, // empty request, or an empty translation in the JSON answer
		TooLong, // over capabilities().MaxTextLength
		Transport, // connect/send/receive failed
		HttpError, // non-2xx answer
		BadEnvelope, // answer is not the expected envelope shape
		Refused, // the model refused the line (stop_reason refusal), nothing to show
		Truncated, // the answer hit the token limit (stop_reason max_tokens), unusable
		AuthError, // no API key, or the endpoint answered 401/403
		RateLimited // HTTP 429/529, the endpoint is overloaded or limiting us
	};

	TStatus Status;
	TReason Reason;
	std::string SourceLanguage; // lower-case whitelist code from the JSON reply, empty when it named none or an unknown one
	std::map<std::string, std::string> Translations; // target code -> translation (UTF-8), only the valid ones
	std::string Error; // plain reason, no message text, never the API key
	uint64 ElapsedMs;
	uint32 InputTokens; // billed tokens, 0 when the endpoint reports none
	uint32 OutputTokens;
	bool Charged; // a request reached the endpoint and its usage counts for the spending cap
	bool Fatal; // the breaker opens at once (bad or missing key)
	uint32 RetryAfterSec; // from a retry-after header, 0 when absent

	CResult()
	    : Status(Failed)
	    , Reason(None)
	    , ElapsedMs(0)
	    , InputTokens(0)
	    , OutputTokens(0)
	    , Charged(false)
	    , Fatal(false)
	    , RetryAfterSec(0)
	{
	}
};

/// What a provider can be asked to translate. MaxTextLength is in UTF-8 bytes, not UTF-16 units.
struct CCapabilities
{
	uint32 MaxTextLength; // 0: provider takes nothing (CNullProvider)
	bool SupportsBatch; // translateBatch() sends several lines in one request

	CCapabilities()
	    : MaxTextLength(0)
	    , SupportsBatch(false)
	{
	}
	explicit CCapabilities(uint32 maxTextLength, bool supportsBatch = false)
	    : MaxTextLength(maxTextLength)
	    , SupportsBatch(supportsBatch)
	{
	}
};

/// The outcome of one batched request: Request is the HTTP exchange as a whole (status, usage, retry
/// hints; when it is Failed or Skipped every line is too), Lines has one result per request, in order.
struct CBatchResult
{
	CResult Request;
	std::vector<CResult> Lines;
};

/**
 * A translation backend. translate() blocks and runs on the translator worker thread only; a
 * provider never touches the chat manager, the net layer or shared singletons.
 *
 * \author bierdosenhalter
 * \date 2026
 */
class IProvider
{
public:
	virtual ~IProvider() { }
	virtual const char *name() const = 0;
	virtual CCapabilities capabilities() const = 0;
	virtual bool init(std::string &error) = 0;
	virtual CResult translate(const CRequest &request) = 0; // blocks: worker only
	/// Several lines in one request. Only called when capabilities().SupportsBatch; the default
	/// translates the lines one by one (usage summed, the first failure fails the request).
	virtual void translateBatch(const std::vector<CRequest> &requests, CBatchResult &result);
	virtual void release() = 0;
};

/**
 * CNullProvider
 * The provider that does nothing: every request is Skipped/Disabled. The default while the feature is off.
 *
 * \author bierdosenhalter
 * \date 2026
 */
class CNullProvider : public IProvider
{
public:
	const char *name() const NL_OVERRIDE;
	CCapabilities capabilities() const NL_OVERRIDE;
	bool init(std::string &error) NL_OVERRIDE;
	CResult translate(const CRequest &request) NL_OVERRIDE;
	void release() NL_OVERRIDE;
};

/**
 * CHttpTransport
 * One JSON POST. Shared by every HTTP provider kind so URL, headers, timeout and the
 * connect/receive cycle exist once; a kind only builds the body and reads its envelope.
 *
 * \author bierdosenhalter
 * \date 2026
 */
class CHttpTransport
{
public:
	virtual ~CHttpTransport();
	/// Sends body to url with the given "Name: value" headers; response is the raw answer (headers included
	/// when the transport keeps them). Returns false with a plain error on any transport failure.
	virtual bool postJson(const std::string &url, const std::string &body, const std::vector<std::string> &headers, uint32 timeoutMs, std::string &response, std::string &error) = 0;
};

/**
 * CCurlTransport
 * CHttpTransport on NLWEB::CCurlHttpClient. Keeps a small pool of connected clients: a call takes one
 * (or makes one), clears its headers, posts and puts it back, so every worker keeps its own client and
 * its keep-alive connection, and libcurl is initialised once, not per request. Any number of threads
 * may call at the same time. The global NLWEB::CurlHttpClient is never touched.
 *
 * \author bierdosenhalter
 * \date 2026
 */
class CCurlTransport : public CHttpTransport
{
public:
	CCurlTransport();
	~CCurlTransport() NL_OVERRIDE;
	bool postJson(const std::string &url, const std::string &body, const std::vector<std::string> &headers, uint32 timeoutMs, std::string &response, std::string &error) NL_OVERRIDE;

private:
	NLMISC::CMutex _PoolMutex;
	std::vector<NLWEB::CCurlHttpClient *> _Idle;
};

/**
 * CApiKeyFile
 * The API key lives in a file, never in a service variable (those are readable and settable from
 * the admin tools). The file is stat'ed on every use and re-read when its mtime changes, so a key
 * rotation needs no restart. The key is never logged or put in an error text. Thread-safe.
 *
 * \author bierdosenhalter
 * \date 2026
 */
class CApiKeyFile
{
public:
	CApiKeyFile();
	/// Current key (whitespace trimmed) of the file at path; false when the file is missing, empty or not one clean line
	bool get(const std::string &path, std::string &key);

private:
	NLMISC::CMutex _Mutex;
	std::string _Path;
	uint32 _Mtime;
	std::string _Key;
};

/**
 * CKeepList
 * The never-translate proper nouns of the prompt: a built-in core vocabulary plus the optional
 * ChatTranslationKeepFile (one word per line), re-read when its mtime changes. A failed or vanished
 * file keeps the last good list. Thread-safe.
 *
 * \author bierdosenhalter
 * \date 2026
 */
class CKeepList
{
public:
	CKeepList();
	/// Loads the built-in words and the file (empty path: built-in only); false when the file cannot be read
	bool init(const std::string &path, std::string &error);
	void release();
	/// ", "-joined list for a prompt; checks the file's mtime first
	std::string get();

private:
	NLMISC::CMutex _Mutex;
	std::string _List;
	std::string _Path;
	uint32 _Mtime;
};

/**
 * OpenAI-compatible chat-completions provider: POST {BaseUrl}/v1/chat/completions against a local
 * llama-server, vLLM, Ollama or LM Studio. Player chat stays on the machine with this kind.
 *
 * \author bierdosenhalter
 * \date 2026
 */
class COpenAICompatProvider : public IProvider
{
public:
	COpenAICompatProvider(); // owns a CCurlTransport
	explicit COpenAICompatProvider(CHttpTransport *transport); // does not own it (tests)
	~COpenAICompatProvider() NL_OVERRIDE;

	const char *name() const NL_OVERRIDE;
	CCapabilities capabilities() const NL_OVERRIDE;
	bool init(std::string &error) NL_OVERRIDE;
	CResult translate(const CRequest &request) NL_OVERRIDE;
	void release() NL_OVERRIDE;

private:
	std::string buildSystemPrompt(const CRequest &request) const;
	std::string buildRequestBody(const CRequest &request) const;
	bool extractContent(const std::string &response, std::string &content, CResult &result) const;

	CHttpTransport *_Transport;
	bool _OwnsTransport;
	bool _Initialised;
	std::string _BaseUrl;
	std::string _Model;
	mutable CKeepList _Keep; // re-reads its file from const prompt builders
	CApiKeyFile _ApiKey;
};

/**
 * Anthropic Messages API provider: POST {BaseUrl}/v1/messages with a json_schema output so the
 * answer is exactly {"source":"<code>","translations":{"<target>":"<text>",...}}. One request per
 * chat line. No retries (latency matters): any failure leaves the original line as it is. The key
 * comes from ChatTranslationApiKeyFile.
 *
 * \author bierdosenhalter
 * \date 2026
 */
class CAnthropicProvider : public IProvider
{
public:
	CAnthropicProvider(); // owns a CCurlTransport
	explicit CAnthropicProvider(CHttpTransport *transport); // does not own it (tests)
	~CAnthropicProvider() NL_OVERRIDE;

	const char *name() const NL_OVERRIDE;
	CCapabilities capabilities() const NL_OVERRIDE;
	bool init(std::string &error) NL_OVERRIDE;
	CResult translate(const CRequest &request) NL_OVERRIDE;
	void translateBatch(const std::vector<CRequest> &requests, CBatchResult &result) NL_OVERRIDE;
	void release() NL_OVERRIDE;

private:
	std::string buildSystemPrompt(bool batch) const;
	std::string buildRequestBody(const CRequest &request) const;
	std::string buildBatchRequestBody(const std::vector<CRequest> &requests) const;
	/// Key, request, HTTP status, usage, stop_reason and the "text" block. true: text is the model's JSON.
	bool exchange(const std::string &body, CResult &request, std::string &text);

	CHttpTransport *_Transport;
	bool _OwnsTransport;
	bool _Initialised;
	std::string _BaseUrl;
	std::string _Model;
	CApiKeyFile _ApiKey;
	mutable CKeepList _Keep; // re-reads its file from const prompt builders
	std::atomic<bool> _AuthErrorLogged; // one clear error per outage, not one per chat line
	std::atomic<bool> _NoKeyLogged;
};

/// kind: "none" | "openai" | "anthropic". Unknown kind returns 0 and the caller keeps its current provider.
IProvider *createProvider(const std::string &kind);

/// True when code (trimmed, case-insensitive) is one of the supported chat languages: de en fr es ru ja.
bool isSupportedLanguageCode(const std::string &code);

/// Parses the JSON model answer ({"source":"de","translations":{"fr":"...","en":"..."}}) into result:
/// Ok with SourceLanguage and one Translations entry per requested target that came back as a clean
/// single-line string, or Skipped with Unparsed/Empty when none did. Anything that is not exactly one
/// object is Unparsed; the text is never repaired, quoted or guessed at. An empty or unknown source
/// stays empty, so the translator can apply the sender-language fallback. Targets not requested are ignored.
void parseTranslationContent(const std::string &content, const std::vector<std::string> &targets, CResult &result);

/// Parses the answer of a batched request ({"lines":[{"id":1,"source":"de","translations":{...}}]}), ids
/// are 1..n in request order. lines gets one result per request; a line that is missing, repeated or
/// invalid stays Skipped/Unparsed so its original remains.
void parseBatchContent(const std::string &content, const std::vector<CRequest> &requests, std::vector<CResult> &lines);

/// The never-translate words (built-in list plus ChatTranslationKeepFile), lower case. Thread-safe,
/// re-reads the file when it changes. For the translator's trivial-line filter.
std::vector<std::string> currentKeepWords();

/// The JSON schema of a batched request: lines[] of {id, source, translations} where translations may
/// carry any of the union of the given target lists.
std::string buildBatchSchemaJson(const std::vector<std::string> &targetUnion);

/// The JSON schema the Anthropic request pins the answer to: source (enum of the language codes) and
/// translations with exactly the given targets required, no additional properties.
std::string buildTranslationSchemaJson(const std::vector<std::string> &targets);

} // namespace TRANSLATION

#endif // RY_CHAT_TRANSLATION_PROVIDER_H

/* End of chat_translation_provider.h */
