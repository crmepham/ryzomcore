// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2026  Winch Gate Property Limited
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU Affero General Public License as
// published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version.
//
// You should have received a copy of the GNU Affero General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

// pch
#include "stdpch.h"

#include "chat_translator.h"
#include "chat_client.h"
#include "chat_translation_filter.h"
#include "server_share/chat_translation_cvars.h"

#include "nel/misc/path.h"
#include "nel/misc/thread.h"
#include "nel/misc/ucstring.h"
#include "nel/misc/variable.h"

#include "game_share/chat_group.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <memory>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <list>
#include <map>
#include <regex>
#include <sstream>
#include <utility>

using namespace std;
using namespace NLMISC;

//-----------------------------------------------
//	Runtime configuration (translator side; provider knobs live in chat_translation_provider.cpp)
//-----------------------------------------------

// clang-format off
CVariable<bool>		EnableChatTranslation("ios", "EnableChatTranslation", "Enable chat translation (default off: no behaviour change)", false, 0, true);
CVariable<uint32>	ChatTranslationQueueSize("ios", "ChatTranslationQueueSize", "Bounded translator queue size in jobs (one job is one chat line)", 64, 0, true);
CVariable<uint32>	ChatTranslationMaxQueueAgeMs("ios", "ChatTranslationMaxQueueAgeMs", "A job older than this (ms) is dropped as Stale at dequeue", 20000, 0, true);
CVariable<uint32>	ChatTranslationCacheSize("ios", "ChatTranslationCacheSize", "LRU cache entries keyed on (masked text, target languages), 0 disables", 1024, 0, true);
CVariable<uint32>	ChatTranslationMinLength("ios", "ChatTranslationMinLength", "Shorter lines are not translated (bytes of the trimmed UTF-8 line)", 2, 0, true);
CVariable<uint32>	ChatTranslationMaxJobsPerSender("ios", "ChatTranslationMaxJobsPerSender", "Max queued or running lines per sender, 0 is no limit", 4, 0, true);
CVariable<uint32>	ChatTranslationMaxErrors("ios", "ChatTranslationMaxErrors", "Consecutive provider failures that open the breaker, 0 disables the breaker", 5, 0, true);
CVariable<uint32>	ChatTranslationCooldownSec("ios", "ChatTranslationCooldownSec", "Breaker cooldown in seconds before the next probe", 30, 0, true);
CVariable<uint32>	ChatTranslationMaxTargetLangs("ios", "ChatTranslationMaxTargetLangs", "Max distinct target languages translated for one line (most receivers win), 0 is no limit", 4, 0, true);
CVariable<std::string>	ChatTranslationModes("ios", "ChatTranslationModes", "Comma list of chat modes that are translated: universe, guild, team, region, say, shout, tell, faction (the Kami, Karavan and nation channels), civilization, territory, dyn_chat (every other dyn chat channel; others are never translated)", "universe,guild,team,region,say,shout,tell,faction", 0, true);
CVariable<uint32>	ChatTranslationWorkers("ios", "ChatTranslationWorkers", "Worker threads sending translation requests (read at start, 1 to 16)", 4, 0, true);
CVariable<uint32>	ChatTranslationMaxLinesPerPlayerPerMinute("ios", "ChatTranslationMaxLinesPerPlayerPerMinute", "Lines of one sender translated per sliding 60 s, 0 is unlimited; more stay untranslated", 20, 0, true);
CVariable<float>	ChatTranslationMonthlyBudgetUsd("ios", "ChatTranslationMonthlyBudgetUsd", "Spending cap per UTC calendar month in USD; reached: no more requests until the month changes, 0 means no translation", 20.0f, 0, true);
CVariable<float>	ChatTranslationInputUsdPerMTok("ios", "ChatTranslationInputUsdPerMTok", "Price of one million input tokens in USD, for the spending cap", 0.10f, 0, true);
CVariable<float>	ChatTranslationOutputUsdPerMTok("ios", "ChatTranslationOutputUsdPerMTok", "Price of one million output tokens in USD, for the spending cap", 0.50f, 0, true);
CVariable<uint32>	ChatTranslationBatchMax("ios", "ChatTranslationBatchMax", "Max lines a worker sends in one request when the provider can batch (1 = no batching)", 8, 0, true);
CVariable<uint32>	ChatTranslationBatchWindowMs("ios", "ChatTranslationBatchWindowMs", "After taking a line a worker waits this long (ms) for more lines to send together, 0 = no batching", 150, 0, true);
CVariable<std::string>	ChatTranslationUsageFile("ios", "ChatTranslationUsageFile", "File that keeps the month's spend (month, input tokens, output tokens, usd, requests), relative to the service working directory", "chat_translation_usage.txt", 0, true);
// clang-format on

// provider cvars are declared in server_share/chat_translation_cvars.h (included above)

namespace /* anonymous */ {

uint64 nowMs()
{
	return (uint64)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::string trimText(const std::string &text)
{
	std::string::size_type begin = 0;
	while (begin < text.size() && (text[begin] == ' ' || text[begin] == '\t' || text[begin] == '\r' || text[begin] == '\n'))
		++begin;
	std::string::size_type end = text.size();
	while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r' || text[end - 1] == '\n'))
		--end;
	return text.substr(begin, end - begin);
}

std::string lowerAsciiText(const std::string &text)
{
	std::string result = text;
	for (std::string::iterator it = result.begin(); it != result.end(); ++it)
		*it = (char)std::tolower((unsigned char)*it);
	return result;
}

bool isSupportedTargetLang(const std::string &targetLang)
{
	return isSupportedChatTranslationLanguage(targetLang);
}

std::string normaliseTargetLang(const std::string &targetLang)
{
	return normaliseChatTranslationLanguageCode(targetLang);
}

bool hasLetter(const std::string &text)
{
	for (std::string::const_iterator it = text.begin(); it != text.end(); ++it)
	{
		const unsigned char c = (unsigned char)*it;
		if (c >= 128 || std::isalpha(c))
			return true;
	}
	return false;
}

bool isForgeryShape(const std::string &text)
{
	bool colonInFirstTwo = false;
	for (std::string::size_type i = 0; i < text.size() && i < 2; ++i)
	{
		if (text[i] == ':')
			colonInFirstTwo = true;
	}
	return colonInFirstTwo && (text.find('{') != std::string::npos || text.find('}') != std::string::npos);
}

bool isOnlyPlaceholders(const std::string &masked, const std::vector<std::string> &tags)
{
	std::string rest = masked;
	for (std::vector<std::string>::size_type i = 0; i < tags.size(); ++i)
	{
		const std::string placeholder = "__TAG_" + std::to_string((unsigned long long)i) + "__";
		const std::string::size_type pos = rest.find(placeholder);
		if (pos != std::string::npos)
			rest.erase(pos, placeholder.size());
	}
	return trimText(rest).empty();
}

CTranslationResult::TReason mapProviderReason(TRANSLATION::CResult::TReason reason)
{
	switch (reason)
	{
	case TRANSLATION::CResult::Unparsed: return CTranslationResult::Unparsed;
	case TRANSLATION::CResult::Empty: return CTranslationResult::Empty;
	case TRANSLATION::CResult::TooLong: return CTranslationResult::TooLong;
	case TRANSLATION::CResult::Unsupported: return CTranslationResult::Unsupported;
	case TRANSLATION::CResult::Disabled: return CTranslationResult::Disabled;
	case TRANSLATION::CResult::Refused: return CTranslationResult::Refused;
	case TRANSLATION::CResult::Truncated: return CTranslationResult::Refused;
	default: return CTranslationResult::Unparsed;
	}
}

//-----------------------------------------------
//	Translator state (statics in this file, like the other IOS managers)
//-----------------------------------------------

struct CQueueEntry
{
	CTranslationJob Job;
	uint64 EnqueueMs;
};

std::shared_ptr<TRANSLATION::IProvider> _Provider; // copies keep a swapped-out provider alive until its last call ends
TRANSLATION::IProvider *_TestProvider = 0;
bool _TestProviderSet = false;
bool _ProviderFromTest = false; // a test provider stays owned by the test
bool _Initialised = false;
std::atomic<bool> _StopWorker { false }; // written by release() on the main thread, read by the worker loops
std::vector<IThread *> _WorkerThreads;
CChatTranslator::TResultCallback _ResultCallback = 0;

// _Mutex guards the queue, the results, the in-flight and rate-limit maps and the stats; the condition
// variable wakes an idle worker when a job arrives or a stop is requested.
std::mutex _Mutex;
std::condition_variable _QueueCv; // idle workers
std::condition_variable _BatchCv; // a worker that is collecting a batch: new lines go to it first
uint32 _Collecting = 0; // workers waiting in _BatchCv (under _Mutex)
CMutex _ProviderMutex; // guards only the _Provider shared_ptr assignment/copy, never held across translate()

// The current provider as a shared copy: callers use it without holding _ProviderMutex, so a swap
// on the main thread never waits for a running provider call (up to the provider timeout).
std::shared_ptr<TRANSLATION::IProvider> currentProvider()
{
	CAutoMutex<CMutex> lock(_ProviderMutex);
	return _Provider;
}
std::deque<CQueueEntry> _Queue;
std::deque<CTranslationResult> _Results;
std::map<std::string, uint32> _InFlightBySender;
CSlidingWindowLimiter _PlayerLimiter;
CChatTranslatorStats _Stats;
CChatTranslationUsage _Usage;

// LRU cache and breaker are shared by the workers and guarded by _StateMutex (never held across a
// provider call, and never taken together with _Mutex).
struct CCacheEntry
{
	TRANSLATION::CResult::TStatus ProviderStatus;
	CTranslationResult::TReason Reason; // for a cached Skipped
	std::string SourceLanguage;
	std::map<std::string, std::string> MaskedTexts; // target -> masked translation for a cached Ok
};

typedef std::pair<std::string, std::string> CCacheKey; // (target languages joined, masked text)
std::mutex _StateMutex;
std::list<CCacheKey> _CacheOrder; // front: most recently used
std::map<CCacheKey, std::pair<CCacheEntry, std::list<CCacheKey>::iterator>> _Cache;

uint32 _ConsecutiveFailures = 0;
uint64 _BreakerOpenUntilMs = 0;

// provider configuration snapshot for the runtime swap (main thread, see update())
std::string _ProviderKindSnapshot;
std::string _ProviderBaseUrlSnapshot;
std::string _ProviderModelSnapshot;
std::string _ProviderKeepFileSnapshot;
bool _ProviderResetPending = false; // set at swap, consumed by a worker (cache + breaker are shared state)

void countReasonLocked(CTranslationResult::TReason reason)
{
	switch (reason)
	{
	case CTranslationResult::Disabled: ++_Stats.Disabled; break;
	case CTranslationResult::Guarded: ++_Stats.Guarded; break;
	case CTranslationResult::Trivial: ++_Stats.Trivial; break;
	case CTranslationResult::Throttled: ++_Stats.Throttled; break;
	case CTranslationResult::Stale: ++_Stats.Stale; break;
	case CTranslationResult::BreakerOpen: ++_Stats.BreakerOpen; break;
	case CTranslationResult::Unsupported: ++_Stats.Unsupported; break;
	case CTranslationResult::Unparsed: ++_Stats.Unparsed; break;
	case CTranslationResult::Empty: ++_Stats.Empty; break;
	case CTranslationResult::TooLong: ++_Stats.TooLong; break;
	case CTranslationResult::SameLanguage: ++_Stats.SameLanguage; break;
	case CTranslationResult::ProviderFailed: ++_Stats.Failed; break;
	case CTranslationResult::BudgetBlocked: ++_Stats.BudgetBlocked; break;
	case CTranslationResult::Refused: ++_Stats.Refused; break;
	case CTranslationResult::None: break;
	}
}

void incStat(uint32 &counter)
{
	std::lock_guard<std::mutex> lock(_Mutex);
	++counter;
}

// caller holds _StateMutex
void cacheStoreLocked(const CCacheKey &key, const CCacheEntry &entry)
{
	const uint32 cacheSize = ChatTranslationCacheSize.get();
	if (cacheSize == 0)
		return;
	std::map<CCacheKey, std::pair<CCacheEntry, std::list<CCacheKey>::iterator>>::iterator it = _Cache.find(key);
	if (it != _Cache.end())
	{
		it->second.first = entry;
		_CacheOrder.splice(_CacheOrder.begin(), _CacheOrder, it->second.second);
		return;
	}
	_CacheOrder.push_front(key);
	_Cache[key] = std::make_pair(entry, _CacheOrder.begin());
	while (_Cache.size() > cacheSize)
	{
		const CCacheKey &victim = _CacheOrder.back();
		_Cache.erase(victim);
		_CacheOrder.pop_back();
	}
}

void cacheStore(const CCacheKey &key, const CCacheEntry &entry)
{
	std::lock_guard<std::mutex> lock(_StateMutex);
	cacheStoreLocked(key, entry);
}

CTranslationResult makeResult(const CTranslationJob &job)
{
	CTranslationResult result;
	result.SenderKey = job.SenderKey;
	result.SenderName = job.SenderName;
	result.CompressedIndex = job.CompressedIndex;
	result.ChatMode = job.ChatMode;
	result.DynChatChanID = job.DynChatChanID;
	result.TextHash = job.TextHash;
	result.JobId = job.JobId;
	return result;
}

void finishSkipped(CTranslationResult &result, CTranslationResult::TReason reason, const char *error, uint64 startMs)
{
	result.Status = CTranslationResult::Skipped;
	result.Reason = reason;
	result.Error = error;
	result.ElapsedMs = nowMs() - startMs;
}

// The breaker after a provider answer; takes _StateMutex itself. Returns true when it opened.
bool noteProviderFailure(const TRANSLATION::CResult &providerResult, bool probing)
{
	std::lock_guard<std::mutex> lock(_StateMutex);
	const uint64 cooldownMs = providerResult.RetryAfterSec != 0 ? (uint64)providerResult.RetryAfterSec * 1000 : (uint64)ChatTranslationCooldownSec.get() * 1000;
	// a refused key and an explicit retry-after open the breaker at once; a probe failure reopens it
	const bool openNow = probing || providerResult.Fatal || providerResult.RetryAfterSec != 0;
	if (openNow)
	{
		_BreakerOpenUntilMs = nowMs() + cooldownMs;
		_ConsecutiveFailures = 0;
		return true;
	}
	if (ChatTranslationMaxErrors.get() != 0)
	{
		++_ConsecutiveFailures;
		if (_ConsecutiveFailures >= ChatTranslationMaxErrors.get())
		{
			_BreakerOpenUntilMs = nowMs() + cooldownMs;
			_ConsecutiveFailures = 0;
			return true;
		}
	}
	return false;
}

// One job on its way through the three stages: prepare (guards, filters, cache), the provider request
// (alone or batched with others), finalize (output guards, deliveries).
struct CJobState
{
	CQueueEntry Entry;
	CTranslationResult Result;
	uint64 StartMs;
	bool Done; // Result is final
	bool HaveTemplate; // masked translations are known (cache hit or provider answer)
	std::string Trimmed;
	std::string Masked;
	std::vector<std::string> Tags;
	std::vector<std::string> Targets; // whitelisted, distinct, without the language the line is detected in
	std::string Detected; // local guess of the source language, empty when unsure
	CCacheKey Key;
	std::map<std::string, std::string> MaskedTranslations;
	std::string SourceLanguage; // the model's, empty when it named none

	CJobState()
	    : StartMs(0)
	    , Done(false)
	    , HaveTemplate(false)
	{
	}
};

void skipJob(CJobState &st, CTranslationResult::TReason reason, const char *error)
{
	finishSkipped(st.Result, reason, error, st.StartMs);
	st.Done = true;
}

void prepareJob(CJobState &st, const std::shared_ptr<TRANSLATION::IProvider> &provider)
{
	const CTranslationJob &job = st.Entry.Job;
	st.StartMs = nowMs();
	st.Result = makeResult(job);
	st.Trimmed = trimText(job.Text);

	// the whitelisted, distinct targets of the line, in the order given
	std::vector<std::string> targets;
	for (std::vector<CTranslationTarget>::const_iterator it = job.Targets.begin(); it != job.Targets.end(); ++it)
	{
		const std::string code = normaliseTargetLang(it->Lang);
		if (isSupportedTargetLang(code) && std::find(targets.begin(), targets.end(), code) == targets.end())
			targets.push_back(code);
	}

	// queue age first: a late line is worthless, whoever would translate it
	const uint32 maxQueueAgeMs = ChatTranslationMaxQueueAgeMs.get();
	const uint64 enqueueMs = st.Entry.EnqueueMs;
	if (maxQueueAgeMs != 0 && enqueueMs != 0 && nowMs() > enqueueMs && nowMs() - enqueueMs > maxQueueAgeMs)
		return skipJob(st, CTranslationResult::Stale, "");
	if (!EnableChatTranslation.get() || !provider || dynamic_cast<TRANSLATION::CNullProvider *>(provider.get()))
		return skipJob(st, CTranslationResult::Disabled, "chat translation is not enabled");
	if (targets.empty())
		return skipJob(st, CTranslationResult::Unsupported, "unsupported target language");

	const TRANSLATION::CCapabilities capabilities = provider->capabilities();
	if (capabilities.MaxTextLength != 0 && job.Text.size() > capabilities.MaxTextLength)
		return skipJob(st, CTranslationResult::TooLong, "line over provider limit");
	if (st.Trimmed.size() < ChatTranslationMinLength.get() || !hasLetter(st.Trimmed) || isForgeryShape(job.Text))
		return skipJob(st, CTranslationResult::Guarded, "line is guarded");

	if (!maskTranslationTags(job.Text, st.Masked, st.Tags) || isOnlyPlaceholders(st.Masked, st.Tags))
		return skipJob(st, CTranslationResult::Guarded, "line is markup only");

	// nothing to translate in "gg", "lol", a name of the keep list or a bare item link
	if (isTrivialChatLine(st.Masked, TRANSLATION::currentKeepWords()))
		return skipJob(st, CTranslationResult::Trivial, "line is a common chat token");

	// local language guess: a line already in a target language needs no request for that target
	st.Detected = detectChatLanguage(st.Masked, normaliseTargetLang(job.SenderLanguage));
	if (!st.Detected.empty())
		targets.erase(std::remove(targets.begin(), targets.end(), st.Detected), targets.end());
	if (targets.empty())
	{
		st.Result.SourceLanguage = st.Detected;
		incStat(_Stats.DetectedLocal);
		return skipJob(st, CTranslationResult::SameLanguage, "line is already in every target language");
	}
	st.Targets = targets;

	std::string targetsKey;
	for (std::vector<std::string>::const_iterator it = targets.begin(); it != targets.end(); ++it)
		targetsKey += (targetsKey.empty() ? "" : ",") + *it;
	st.Key = std::make_pair(targetsKey, st.Masked);

	// a provider swap since the last job: drop cache and breaker state from the old provider
	{
		bool resetPending = false;
		{
			std::lock_guard<std::mutex> lock(_Mutex);
			resetPending = _ProviderResetPending;
			_ProviderResetPending = false;
		}
		if (resetPending)
		{
			std::lock_guard<std::mutex> lock(_StateMutex);
			_Cache.clear();
			_CacheOrder.clear();
			_ConsecutiveFailures = 0;
			_BreakerOpenUntilMs = 0;
		}
	}

	bool hit = false;
	bool skippedHit = false;
	CTranslationResult::TReason skipReason = CTranslationResult::None;
	std::string cachedSource;
	{
		std::lock_guard<std::mutex> lock(_StateMutex);
		std::map<CCacheKey, std::pair<CCacheEntry, std::list<CCacheKey>::iterator>>::iterator cacheIt = _Cache.find(st.Key);
		if (cacheIt != _Cache.end() && ChatTranslationCacheSize.get() != 0)
		{
			hit = true;
			_CacheOrder.splice(_CacheOrder.begin(), _CacheOrder, cacheIt->second.second);
			const CCacheEntry &entry = cacheIt->second.first;
			cachedSource = entry.SourceLanguage;
			if (entry.ProviderStatus == TRANSLATION::CResult::Skipped)
			{
				skippedHit = true;
				skipReason = entry.Reason;
			}
			else
			{
				st.MaskedTranslations = entry.MaskedTexts;
				st.SourceLanguage = entry.SourceLanguage;
				st.HaveTemplate = true;
			}
		}
	}
	if (hit)
		incStat(_Stats.CacheHits);
	else
		incStat(_Stats.CacheMisses);
	if (skippedHit)
	{
		st.Result.SourceLanguage = cachedSource;
		skipJob(st, skipReason, "cached provider skip");
	}
}

// The answer of one line of a request that went through: markup guard, cache, then finalize.
void applyLineResult(CJobState &st, const TRANSLATION::CResult &line, bool cacheSkips)
{
	if (line.Status == TRANSLATION::CResult::Skipped)
	{
		CTranslationResult::TReason reason = mapProviderReason(line.Reason);
		CCacheEntry entry;
		entry.ProviderStatus = TRANSLATION::CResult::Skipped;
		entry.Reason = reason;
		entry.SourceLanguage = line.SourceLanguage;
		// a refusal is about this model run, and a line missing from a batch about this batch: neither is remembered
		if (cacheSkips && reason != CTranslationResult::Refused)
		{
			std::lock_guard<std::mutex> lock(_StateMutex);
			cacheStoreLocked(st.Key, entry);
		}
		st.Result.SourceLanguage = line.SourceLanguage;
		skipJob(st, reason, line.Error.c_str());
		return;
	}

	// provider Ok: markup guard on every masked answer before it may enter cache or screen
	st.SourceLanguage = line.SourceLanguage;
	for (std::map<std::string, std::string>::const_iterator it = line.Translations.begin(); it != line.Translations.end(); ++it)
	{
		if (!hasForbiddenTranslationMarkup(it->second))
			st.MaskedTranslations[it->first] = it->second;
	}
	if (st.MaskedTranslations.empty())
	{
		CCacheEntry entry;
		entry.ProviderStatus = TRANSLATION::CResult::Skipped;
		entry.Reason = CTranslationResult::Unparsed;
		entry.SourceLanguage = line.SourceLanguage;
		cacheStore(st.Key, entry);
		st.Result.SourceLanguage = line.SourceLanguage;
		skipJob(st, CTranslationResult::Unparsed, "model answer carries markup");
		return;
	}

	CCacheEntry entry;
	entry.ProviderStatus = TRANSLATION::CResult::Ok;
	entry.Reason = CTranslationResult::None;
	entry.SourceLanguage = line.SourceLanguage;
	entry.MaskedTexts = st.MaskedTranslations;
	cacheStore(st.Key, entry);
	st.HaveTemplate = true;
}

// Output guards and deliveries from the masked translations of a job.
void finalizeJob(CJobState &st)
{
	const CTranslationJob &job = st.Entry.Job;
	CTranslationResult &result = st.Result;

	// Source: the model's own report wins, then the local guess, then the sender's login language.
	std::string sourceLanguage = st.SourceLanguage;
	if (sourceLanguage.empty())
		sourceLanguage = st.Detected;
	if (sourceLanguage.empty())
		sourceLanguage = isSupportedTargetLang(job.SenderLanguage) ? normaliseTargetLang(job.SenderLanguage) : "en";
	result.SourceLanguage = sourceLanguage;

	// one delivery per target; a target that fails a check is left out, the others still go out
	CTranslationResult::TReason lastSkip = CTranslationResult::SameLanguage;
	const char *lastError = "source equals target or original";
	for (std::vector<std::string>::const_iterator it = st.Targets.begin(); it != st.Targets.end(); ++it)
	{
		const std::string &target = *it;
		if (target == sourceLanguage)
			continue; // the line is already in this language

		std::map<std::string, std::string>::const_iterator found = st.MaskedTranslations.find(target);
		if (found == st.MaskedTranslations.end())
		{
			lastSkip = CTranslationResult::Unparsed;
			lastError = "no usable translation for this target";
			continue;
		}
		std::string restored;
		if (!restoreTranslationTags(found->second, st.Tags, restored))
		{
			lastSkip = CTranslationResult::Unparsed;
			lastError = "placeholder lost or invented";
			continue;
		}
		if (lowerAsciiText(trimText(restored)) == lowerAsciiText(st.Trimmed))
			continue; // echoes the original
		if (!translationPassesOutputGuard(job.Text, found->second, restored))
		{
			lastSkip = CTranslationResult::Unparsed;
			lastError = "translation failed the output guard";
			continue;
		}
		ucstring unicode;
		unicode.fromUtf8(restored);
		if (unicode.toUtf8() != restored)
		{
			lastSkip = CTranslationResult::Empty;
			lastError = "translation is not valid UTF-8";
			continue;
		}
		if (unicode.size() > CChatGroup::MaxClientTextLength)
		{
			lastSkip = CTranslationResult::TooLong;
			lastError = "translation over 255 UTF-16 units";
			continue;
		}

		CTranslationDelivery delivery;
		delivery.TargetLang = target;
		delivery.Text = restored;
		for (std::vector<CTranslationTarget>::const_iterator jt = job.Targets.begin(); jt != job.Targets.end(); ++jt)
		{
			if (normaliseTargetLang(jt->Lang) == target)
				delivery.Receivers.insert(delivery.Receivers.end(), jt->Receivers.begin(), jt->Receivers.end());
		}
		result.Deliveries.push_back(delivery);
	}

	st.Done = true;
	if (result.Deliveries.empty())
	{
		finishSkipped(result, lastSkip, lastError, st.StartMs);
		return;
	}
	result.Status = CTranslationResult::Ok;
	result.Reason = CTranslationResult::None;
	result.ElapsedMs = nowMs() - st.StartMs;
}

// Sends the jobs that still need the provider: one line alone, several as one batched request.
void sendRequest(std::vector<CJobState *> &pending, const std::shared_ptr<TRANSLATION::IProvider> &provider)
{
	// breaker and spending cap are checked once per request
	bool breakerOpen = false;
	bool probing = false;
	{
		std::lock_guard<std::mutex> lock(_StateMutex);
		if (_BreakerOpenUntilMs != 0 && nowMs() < _BreakerOpenUntilMs)
			breakerOpen = true;
		// reaching here with a past open-until means this call is the half-open probe:
		// its failure reopens immediately, its success (below) closes the breaker again
		probing = _BreakerOpenUntilMs != 0 && !breakerOpen;
	}
	if (breakerOpen)
	{
		for (size_t i = 0; i < pending.size(); ++i)
			skipJob(*pending[i], CTranslationResult::BreakerOpen, "provider breaker is open");
		return;
	}
	// the spending cap: lines stay untranslated for the rest of the month
	if (!_Usage.allow(time(0)))
	{
		for (size_t i = 0; i < pending.size(); ++i)
			skipJob(*pending[i], CTranslationResult::BudgetBlocked, "monthly translation budget reached");
		return;
	}

	incStat(_Stats.ProviderCalls);
	TRANSLATION::CResult request;
	std::vector<TRANSLATION::CResult> lines;
	const bool batch = pending.size() > 1;
	if (!batch)
	{
		request = provider->translate(TRANSLATION::CRequest(pending[0]->Masked, pending[0]->Targets));
		lines.push_back(request);
	}
	else
	{
		incStat(_Stats.BatchRequests);
		std::vector<TRANSLATION::CRequest> requests;
		for (size_t i = 0; i < pending.size(); ++i)
			requests.push_back(TRANSLATION::CRequest(pending[i]->Masked, pending[i]->Targets));
		TRANSLATION::CBatchResult batchResult;
		provider->translateBatch(requests, batchResult);
		request = batchResult.Request;
		lines = batchResult.Lines;
		lines.resize(pending.size()); // a provider that answered fewer lines leaves the rest untranslated
	}
	if (request.Charged)
		_Usage.record(time(0), request.InputTokens, request.OutputTokens);

	if (request.Status == TRANSLATION::CResult::Failed)
	{
		incStat(_Stats.ProviderFailures);
		if (noteProviderFailure(request, probing))
			incStat(_Stats.BreakerOpens);
		for (size_t i = 0; i < pending.size(); ++i)
		{
			CTranslationResult &result = pending[i]->Result;
			result.Status = CTranslationResult::Failed;
			result.Reason = CTranslationResult::ProviderFailed;
			result.Error = request.Error;
			result.ElapsedMs = nowMs() - pending[i]->StartMs;
			pending[i]->Done = true;
		}
		return;
	}

	{
		std::lock_guard<std::mutex> lock(_StateMutex);
		_ConsecutiveFailures = 0;
		_BreakerOpenUntilMs = 0; // an answered probe (Ok or Skipped) closes the breaker
	}

	for (size_t i = 0; i < pending.size(); ++i)
	{
		if (lines[i].Status == TRANSLATION::CResult::Failed)
		{
			CTranslationResult &result = pending[i]->Result;
			result.Status = CTranslationResult::Failed;
			result.Reason = CTranslationResult::ProviderFailed;
			result.Error = lines[i].Error;
			result.ElapsedMs = nowMs() - pending[i]->StartMs;
			pending[i]->Done = true;
			continue;
		}
		applyLineResult(*pending[i], lines[i], !batch);
	}
}

// A group of jobs (one, or several taken together for a batched request) to finished results.
void processGroup(std::vector<CQueueEntry> &entries, std::vector<CTranslationResult> &results)
{
	// own a copy of the current provider for the whole group: a swap on the main thread can
	// replace _Provider at any time without waiting for this call to finish (or freeing it under us)
	std::shared_ptr<TRANSLATION::IProvider> provider = currentProvider();

	std::vector<CJobState> states(entries.size());
	for (size_t i = 0; i < entries.size(); ++i)
	{
		states[i].Entry = entries[i];
		try
		{
			prepareJob(states[i], provider);
		}
		catch (...)
		{
			states[i].Result = makeResult(entries[i].Job);
			states[i].Result.Status = CTranslationResult::Failed;
			states[i].Result.Reason = CTranslationResult::ProviderFailed;
			states[i].Result.Error = "internal translator error";
			states[i].Done = true;
			incStat(_Stats.ProviderFailures);
		}
	}

	std::vector<CJobState *> pending;
	for (size_t i = 0; i < states.size(); ++i)
	{
		if (!states[i].Done && !states[i].HaveTemplate)
			pending.push_back(&states[i]);
	}
	try
	{
		if (!pending.empty())
			sendRequest(pending, provider);
		for (size_t i = 0; i < states.size(); ++i)
		{
			if (!states[i].Done && states[i].HaveTemplate)
				finalizeJob(states[i]);
		}
	}
	catch (...)
	{
		// one bad request must never take the worker (and test/release waits) down with it
		for (size_t i = 0; i < states.size(); ++i)
		{
			if (states[i].Done)
				continue;
			states[i].Result = makeResult(entries[i].Job);
			states[i].Result.Status = CTranslationResult::Failed;
			states[i].Result.Reason = CTranslationResult::ProviderFailed;
			states[i].Result.Error = "internal translator error";
			states[i].Done = true;
			incStat(_Stats.ProviderFailures);
		}
	}
	for (size_t i = 0; i < states.size(); ++i)
		results.push_back(states[i].Result);
}

void workerLoop()
{
	for (;;)
	{
		std::vector<CQueueEntry> group;
		{
			std::unique_lock<std::mutex> lock(_Mutex);
			// a stop request ends the loop before the next job: release() waits for this thread,
			// and draining a full queue there could block the server shutdown for many seconds
			_QueueCv.wait(lock, [] { return _StopWorker.load() || !_Queue.empty(); });
			if (_StopWorker)
				return;
			group.push_back(_Queue.front());
			_Queue.pop_front();

			// micro-batching: wait a short while for more lines and send them as one request
			const uint32 batchMax = ChatTranslationBatchMax.get();
			const uint32 windowMs = ChatTranslationBatchWindowMs.get();
			std::shared_ptr<TRANSLATION::IProvider> provider = currentProvider();
			if (batchMax > 1 && windowMs > 0 && provider && provider->capabilities().SupportsBatch)
			{
				const std::chrono::steady_clock::time_point deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(windowMs);
				++_Collecting;
				while (group.size() < batchMax && !_StopWorker)
				{
					if (!_Queue.empty())
					{
						group.push_back(_Queue.front());
						_Queue.pop_front();
						continue;
					}
					if (!_BatchCv.wait_until(lock, deadline, [] { return _StopWorker.load() || !_Queue.empty(); }))
						break; // the window is over
				}
				--_Collecting;
			}
		}

		std::vector<CTranslationResult> results;
		processGroup(group, results);

		{
			std::lock_guard<std::mutex> lock(_Mutex);
			for (size_t i = 0; i < group.size(); ++i)
			{
				std::map<std::string, uint32>::iterator it = _InFlightBySender.find(group[i].Job.SenderKey);
				if (it != _InFlightBySender.end())
				{
					if (it->second > 0)
						--it->second;
					if (it->second == 0)
						_InFlightBySender.erase(it);
				}
				++_Stats.CompletedJobs;
				countReasonLocked(results[i].Reason);
				if (results[i].Status == CTranslationResult::Ok)
					++_Stats.Translated;
				_Results.push_back(results[i]);
			}
		}
	}
}

// Runtime provider swap (called from update() on the main thread when a provider cvar changed):
// build and init the new one first; on any failure the current provider stays active.
void swapProvider(const std::string &kind)
{
	std::shared_ptr<TRANSLATION::IProvider> newProvider(TRANSLATION::createProvider(kind));
	if (!newProvider)
	{
		std::shared_ptr<TRANSLATION::IProvider> current = currentProvider();
		nlwarning("ChatTranslator: unknown provider kind '%s', keeping current provider '%s'", kind.c_str(), current ? current->name() : "none");
		return;
	}
	std::string error;
	if (!newProvider->init(error))
	{
		nlwarning("ChatTranslator: provider '%s' init failed: %s (keeping current provider)", kind.c_str(), error.c_str());
		return; // local shared_ptr deletes the failed candidate
	}

	{
		CAutoMutex<CMutex> lock(_ProviderMutex);
		_Provider = newProvider; // the old provider dies with its last shared copy (running call), never under a lock
	}
	{
		std::lock_guard<std::mutex> lock(_Mutex);
		_ProviderResetPending = true; // cache + breaker are shared state: the next worker resets them
	}
	nlinfo("ChatTranslator: provider switched to '%s'", newProvider->name());
}

class CWorkerRunnable : public IRunnable
{
public:
	void getName(std::string &result) const NL_OVERRIDE
	{
		result = "ChatTranslator";
	}
	void run() NL_OVERRIDE
	{
		workerLoop();
	}
};

} // anonymous namespace

//-----------------------------------------------
//	Tag masking (free functions for the translator and its tests)
//-----------------------------------------------

bool maskTranslationTags(const std::string &text, std::string &masked, std::vector<std::string> &tags)
{
	masked.clear();
	tags.clear();
	try
	{
		// {braces} and URLs are markup the model must not rewrite; a placeholder-shaped literal typed by
		// a player ("__TAG_0__") is masked the same way, so restore can never splice a real tag where
		// the model moved a player-forged token.
		static const std::regex zone("\\{[^}]*\\}|https?://\\S+|__\\s*tag\\s*_?\\s*[0-9]+\\s*__", std::regex::icase);
		std::string::size_type pos = 0;
		std::sregex_iterator it(text.begin(), text.end(), zone);
		const std::sregex_iterator end;
		for (; it != end; ++it)
		{
			const std::smatch &match = *it;
			masked.append(text, pos, match.position() - (std::string::difference_type)pos);
			tags.push_back(match.str());
			masked += "__TAG_" + std::to_string((unsigned long long)tags.size() - 1) + "__";
			pos = match.position() + match.length();
		}
		masked.append(text, pos, std::string::npos);
		return true;
	}
	catch (const std::regex_error &)
	{
		masked = text;
		tags.clear();
		return false;
	}
}

bool restoreTranslationTags(const std::string &maskedTranslation, const std::vector<std::string> &tags, std::string &restored)
{
	restored.clear();
	try
	{
		static const std::regex placeholder("__\\s*tag\\s*_?\\s*([0-9]+)\\s*__", std::regex::icase);
		std::vector<uint32> used(tags.size(), 0);
		std::string::size_type pos = 0;
		std::sregex_iterator it(maskedTranslation.begin(), maskedTranslation.end(), placeholder);
		const std::sregex_iterator end;
		for (; it != end; ++it)
		{
			const std::smatch &match = *it;
			restored.append(maskedTranslation, pos, match.position() - (std::string::difference_type)pos);
			// checked index parse: atol() on an absurd digit run is undefined behaviour
			const std::string digits = match[1].str();
			std::vector<std::string>::size_type index = 0;
			bool indexValid = true;
			for (std::string::size_type d = 0; d < digits.size(); ++d)
			{
				if (index > 1000000)
				{
					indexValid = false;
					break;
				}
				index = index * 10 + (digits[d] - '0');
			}
			if (!indexValid || index >= tags.size())
				return false;
			++used[(std::vector<std::string>::size_type)index];
			restored += tags[(std::vector<std::string>::size_type)index];
			pos = match.position() + match.length();
		}
		restored.append(maskedTranslation, pos, std::string::npos);
		for (std::vector<uint32>::size_type i = 0; i < used.size(); ++i)
		{
			if (used[i] != 1)
				return false;
		}
		return true;
	}
	catch (const std::regex_error &)
	{
		return false;
	}
}

bool hasForbiddenTranslationMarkup(const std::string &maskedTranslation)
{
	// the colour opener "@{" is covered by the '{' test; a bare '@' (names, addresses) is allowed
	return maskedTranslation.find('{') != std::string::npos || maskedTranslation.find('}') != std::string::npos;
}

bool translationPassesOutputGuard(const std::string &original, const std::string &maskedTranslation, const std::string &restored)
{
	if (hasForbiddenTranslationMarkup(maskedTranslation))
		return false;
	for (std::string::size_type i = 0; i < restored.size(); ++i)
	{
		const unsigned char c = (unsigned char)restored[i];
		if ((c < 0x20 && c != '\t') || c == 0x7F)
			return false;
	}
	if (restored.size() > original.size() * 3 + 40)
		return false;

	// a shape that the original did not carry has no business in the translation
	static const char *const shapes[] = { "http://", "https://", "ftp://", "www.", "](", "__tag_" };
	const std::string lowerOriginal = lowerAsciiText(original);
	const std::string lowerRestored = lowerAsciiText(restored);
	for (size_t i = 0; i < sizeof(shapes) / sizeof(shapes[0]); ++i)
	{
		if (lowerRestored.find(shapes[i]) != std::string::npos && lowerOriginal.find(shapes[i]) == std::string::npos)
			return false;
	}
	return true;
}

bool chatTranslationModeAllowed(const std::string &modes, const std::string &modeName)
{
	const std::string wanted = lowerAsciiText(trimText(modeName));
	if (wanted.empty())
		return false;
	std::string::size_type pos = 0;
	while (pos <= modes.size())
	{
		std::string::size_type comma = modes.find(',', pos);
		if (comma == std::string::npos)
			comma = modes.size();
		if (lowerAsciiText(trimText(modes.substr(pos, comma - pos))) == wanted)
			return true;
		pos = comma + 1;
	}
	return false;
}

std::string chatTranslationModeName(const std::string &groupName, const std::string &dynChanName)
{
	if (lowerAsciiText(groupName) == "dyn_chat" && lowerAsciiText(dynChanName).compare(0, 8, "faction_") == 0)
		return "faction";
	return groupName;
}

//-----------------------------------------------
//	CSlidingWindowLimiter
//-----------------------------------------------

bool CSlidingWindowLimiter::tryAcquire(const std::string &key, uint64 nowMs, uint32 limit, uint64 windowMs)
{
	if (limit == 0)
		return true;
	// a sweep keeps the map from growing with every sender that ever spoke
	if (_Hits.size() > 512)
	{
		for (std::map<std::string, std::vector<uint64> >::iterator it = _Hits.begin(); it != _Hits.end();)
		{
			if (it->second.empty() || nowMs - it->second.back() >= windowMs)
				it = _Hits.erase(it);
			else
				++it;
		}
	}
	std::vector<uint64> &hits = _Hits[key];
	// hits are in time order: drop the ones that left the window
	std::vector<uint64>::size_type expired = 0;
	while (expired < hits.size() && nowMs >= hits[expired] && nowMs - hits[expired] >= windowMs)
		++expired;
	hits.erase(hits.begin(), hits.begin() + expired);
	if (hits.size() >= limit)
		return false;
	hits.push_back(nowMs);
	return true;
}

//-----------------------------------------------
//	CChatTranslationUsage
//-----------------------------------------------

std::string chatTranslationMonthKey(time_t utc)
{
	// civil date from days since 1970-01-01 (no gmtime: it is not thread-safe everywhere)
	long long days = (long long)(utc / 86400);
	if (utc < 0 && utc % 86400 != 0)
		--days;
	days += 719468;
	const long long era = (days >= 0 ? days : days - 146096) / 146097;
	const long long doe = days - era * 146097;
	const long long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	long long year = yoe + era * 400;
	const long long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	const long long mp = (5 * doy + 2) / 153;
	const long long month = mp < 10 ? mp + 3 : mp - 9;
	if (month <= 2)
		++year;
	char buffer[32];
	std::snprintf(buffer, sizeof(buffer), "%04lld-%02lld", year, month);
	return buffer;
}

CChatTranslationUsage::CChatTranslationUsage()
    : _CapLogged(false)
{
}

void CChatTranslationUsage::setFile(const std::string &path, time_t now)
{
	std::lock_guard<std::mutex> lock(_Mutex);
	_File = path;
	_Usage = CChatTranslationUsageSnapshot();
	_CapLogged = false;
	if (!_File.empty())
	{
		std::ifstream file(_File.c_str());
		std::string line;
		if (file && std::getline(file, line))
		{
			std::istringstream in(line);
			CChatTranslationUsageSnapshot loaded;
			if (in >> loaded.Month >> loaded.InputTokens >> loaded.OutputTokens >> loaded.Usd >> loaded.Requests)
				_Usage = loaded;
			else
				nlwarning("ChatTranslation: usage file %s is damaged, counting from zero", _File.c_str());
		}
	}
	rollLocked(now);
}

void CChatTranslationUsage::rollLocked(time_t now)
{
	const std::string month = chatTranslationMonthKey(now);
	if (_Usage.Month != month)
	{
		_Usage = CChatTranslationUsageSnapshot();
		_Usage.Month = month;
		_CapLogged = false;
	}
}

void CChatTranslationUsage::saveLocked()
{
	if (_File.empty())
		return;
	const std::string tmp = _File + ".tmp";
	{
		std::ofstream out(tmp.c_str(), std::ios::trunc);
		if (!out)
		{
			nlwarning("ChatTranslation: cannot write %s", tmp.c_str());
			return;
		}
		char usd[64];
		std::snprintf(usd, sizeof(usd), "%.6f", _Usage.Usd);
		out << _Usage.Month << " " << _Usage.InputTokens << " " << _Usage.OutputTokens << " " << usd << " " << _Usage.Requests << "\n";
		out.flush();
		if (!out)
		{
			nlwarning("ChatTranslation: cannot write %s", tmp.c_str());
			return;
		}
	}
	if (!NLMISC::CFile::replaceFile(_File, tmp))
		nlwarning("ChatTranslation: cannot replace %s", _File.c_str());
}

bool CChatTranslationUsage::allow(time_t now)
{
	std::lock_guard<std::mutex> lock(_Mutex);
	const size_t before = _Usage.Month.size();
	const std::string oldMonth = _Usage.Month;
	rollLocked(now);
	if (before != 0 && oldMonth != _Usage.Month)
		saveLocked();
	const double budget = ChatTranslationMonthlyBudgetUsd.get();
	if (budget <= 0.0 || _Usage.Usd >= budget)
	{
		if (!_CapLogged)
		{
			_CapLogged = true;
			nlwarning("ChatTranslation: the monthly budget of %.2f USD is reached (spent %.4f in %s), lines stay untranslated until the month changes", budget, _Usage.Usd, _Usage.Month.c_str());
		}
		return false;
	}
	return true;
}

void CChatTranslationUsage::record(time_t now, uint32 inputTokens, uint32 outputTokens)
{
	std::lock_guard<std::mutex> lock(_Mutex);
	rollLocked(now);
	++_Usage.Requests;
	_Usage.InputTokens += inputTokens;
	_Usage.OutputTokens += outputTokens;
	_Usage.Usd += (double)inputTokens * ChatTranslationInputUsdPerMTok.get() / 1000000.0 + (double)outputTokens * ChatTranslationOutputUsdPerMTok.get() / 1000000.0;
	saveLocked();
}

CChatTranslationUsageSnapshot CChatTranslationUsage::snapshot(time_t now)
{
	std::lock_guard<std::mutex> lock(_Mutex);
	rollLocked(now);
	return _Usage;
}

//-----------------------------------------------
//	CFakeProvider
//-----------------------------------------------

CFakeProvider::CFakeProvider()
    : _DelayMs(0)
    , _FailEvery(0)
    , _Calls(0)
    , _SourceLanguage("de")
    , _Prefix("translated: ")
    , _InputTokens(0)
    , _OutputTokens(0)
    , _BatchSupport(false)
    , _Batches(0)
    , _LastBatchSize(0)
{
}

void CFakeProvider::setDelayMs(uint32 delayMs)
{
	CAutoMutex<CMutex> lock(_Mutex);
	_DelayMs = delayMs;
}

void CFakeProvider::setFailEvery(uint32 calls)
{
	CAutoMutex<CMutex> lock(_Mutex);
	_FailEvery = calls;
}

void CFakeProvider::setSourceLanguage(const std::string &code)
{
	CAutoMutex<CMutex> lock(_Mutex);
	_SourceLanguage = code;
}

void CFakeProvider::setTransformPrefix(const std::string &prefix)
{
	CAutoMutex<CMutex> lock(_Mutex);
	_Prefix = prefix;
}

void CFakeProvider::setUsage(uint32 inputTokens, uint32 outputTokens)
{
	CAutoMutex<CMutex> lock(_Mutex);
	_InputTokens = inputTokens;
	_OutputTokens = outputTokens;
}

std::vector<std::string> CFakeProvider::lastTargets() const
{
	CAutoMutex<CMutex> lock(_Mutex);
	return _LastTargets;
}

uint32 CFakeProvider::callCount() const
{
	CAutoMutex<CMutex> lock(_Mutex);
	return _Calls;
}

const char *CFakeProvider::name() const
{
	return "fake";
}

TRANSLATION::CCapabilities CFakeProvider::capabilities() const
{
	CAutoMutex<CMutex> lock(_Mutex);
	return TRANSLATION::CCapabilities(4096, _BatchSupport);
}

bool CFakeProvider::init(std::string &error)
{
	error.clear();
	return true;
}

TRANSLATION::CResult CFakeProvider::translate(const TRANSLATION::CRequest &request)
{
	bool fail = false;
	uint32 delayMs = 0;
	std::string sourceLanguage;
	std::string prefix;
	uint32 inputTokens = 0;
	uint32 outputTokens = 0;
	{
		CAutoMutex<CMutex> lock(_Mutex);
		++_Calls;
		fail = _FailEvery != 0 && (_Calls % _FailEvery) == 0;
		delayMs = _DelayMs;
		sourceLanguage = _SourceLanguage;
		prefix = _Prefix;
		inputTokens = _InputTokens;
		outputTokens = _OutputTokens;
		_LastTargets = request.Targets;
	}
	if (delayMs != 0)
		nlSleep(delayMs);

	TRANSLATION::CResult result;
	if (fail)
	{
		result.Status = TRANSLATION::CResult::Failed;
		result.Reason = TRANSLATION::CResult::Transport;
		result.Error = "fake transport failure";
		return result;
	}
	result.Status = TRANSLATION::CResult::Ok;
	result.Reason = TRANSLATION::CResult::None;
	result.SourceLanguage = sourceLanguage;
	for (std::vector<std::string>::const_iterator it = request.Targets.begin(); it != request.Targets.end(); ++it)
		result.Translations[*it] = prefix + request.Text;
	result.ElapsedMs = delayMs;
	if (inputTokens != 0 || outputTokens != 0)
	{
		result.Charged = true;
		result.InputTokens = inputTokens;
		result.OutputTokens = outputTokens;
	}
	return result;
}

void CFakeProvider::setBatchSupport(bool enabled)
{
	CAutoMutex<CMutex> lock(_Mutex);
	_BatchSupport = enabled;
}

uint32 CFakeProvider::batchCount() const
{
	CAutoMutex<CMutex> lock(_Mutex);
	return _Batches;
}

uint32 CFakeProvider::lastBatchSize() const
{
	CAutoMutex<CMutex> lock(_Mutex);
	return _LastBatchSize;
}

void CFakeProvider::translateBatch(const std::vector<TRANSLATION::CRequest> &requests, TRANSLATION::CBatchResult &out)
{
	std::string sourceLanguage;
	std::string prefix;
	uint32 inputTokens = 0, outputTokens = 0;
	{
		CAutoMutex<CMutex> lock(_Mutex);
		++_Batches;
		++_Calls;
		_LastBatchSize = (uint32)requests.size();
		sourceLanguage = _SourceLanguage;
		prefix = _Prefix;
		inputTokens = _InputTokens;
		outputTokens = _OutputTokens;
	}
	out = TRANSLATION::CBatchResult();
	out.Request.Status = TRANSLATION::CResult::Ok;
	if (inputTokens != 0 || outputTokens != 0)
	{
		out.Request.Charged = true;
		out.Request.InputTokens = inputTokens;
		out.Request.OutputTokens = outputTokens;
	}
	for (std::vector<TRANSLATION::CRequest>::const_iterator it = requests.begin(); it != requests.end(); ++it)
	{
		TRANSLATION::CResult line;
		line.Status = TRANSLATION::CResult::Ok;
		line.SourceLanguage = sourceLanguage;
		for (std::vector<std::string>::const_iterator jt = it->Targets.begin(); jt != it->Targets.end(); ++jt)
			line.Translations[*jt] = prefix + it->Text;
		out.Lines.push_back(line);
	}
}

void CFakeProvider::release()
{
}

//-----------------------------------------------
//	CChatTranslator (static manager)
//-----------------------------------------------

bool CChatTranslator::init()
{
	if (_Initialised)
		return true;

	// remember what configuration this attempt used, success or not: update() retries init()
	// only when a provider cvar actually changes afterwards
	_ProviderKindSnapshot = ChatTranslationProvider.get();
	_ProviderBaseUrlSnapshot = ChatTranslationBaseUrl.get();
	_ProviderModelSnapshot = ChatTranslationModel.get();
	_ProviderKeepFileSnapshot = ChatTranslationKeepFile.get();

	{
		std::lock_guard<std::mutex> lock(_Mutex);
		_Queue.clear();
		_Results.clear();
		_InFlightBySender.clear();
		_PlayerLimiter = CSlidingWindowLimiter();
		_Stats = CChatTranslatorStats();
	}
	{
		std::lock_guard<std::mutex> lock(_StateMutex);
		_Cache.clear();
		_CacheOrder.clear();
		_ConsecutiveFailures = 0;
		_BreakerOpenUntilMs = 0;
	}
	_StopWorker = false;
	_Usage.setFile(ChatTranslationUsageFile.get(), time(0));

	TRANSLATION::IProvider *provider = 0;
	_ProviderFromTest = false;
	if (_TestProviderSet)
	{
		provider = _TestProvider;
		_TestProvider = 0;
		_TestProviderSet = false;
		_ProviderFromTest = true;
	}
	else
	{
		provider = TRANSLATION::createProvider(ChatTranslationProvider.get());
	}
	if (!provider)
	{
		nlwarning("ChatTranslator: unknown provider kind '%s', translation stays off", ChatTranslationProvider.get().c_str());
		return false;
	}

	std::string error;
	if (!provider->init(error))
	{
		nlwarning("ChatTranslator: provider init failed: %s", error.c_str());
		if (!_ProviderFromTest)
			delete provider;
		return false;
	}

	// owned providers are deleted by the deleter; a test provider stays owned by the test
	const bool fromTest = _ProviderFromTest;
	{
		CAutoMutex<CMutex> lock(_ProviderMutex);
		_Provider = std::shared_ptr<TRANSLATION::IProvider>(provider, [fromTest](TRANSLATION::IProvider *p) {
			if (!fromTest)
				delete p;
		});
	}

	uint32 workers = ChatTranslationWorkers.get();
	workers = std::max<uint32>(1, std::min<uint32>(16, workers));
	for (uint32 i = 0; i < workers; ++i)
	{
		CWorkerRunnable *runnable = new CWorkerRunnable();
		IThread *thread = IThread::create(runnable);
		if (!thread)
		{
			delete runnable;
			continue;
		}
		thread->start();
		_WorkerThreads.push_back(thread);
	}
	if (_WorkerThreads.empty())
	{
		CAutoMutex<CMutex> lock(_ProviderMutex);
		_Provider.reset();
		return false;
	}
	_ProviderKindSnapshot = ChatTranslationProvider.get();
	_ProviderBaseUrlSnapshot = ChatTranslationBaseUrl.get();
	_ProviderModelSnapshot = ChatTranslationModel.get();
	_ProviderKeepFileSnapshot = ChatTranslationKeepFile.get();
	_Initialised = true;
	return true;
}

void CChatTranslator::release()
{
	{
		std::lock_guard<std::mutex> lock(_Mutex);
		_StopWorker = true;
	}
	_QueueCv.notify_all();
	_BatchCv.notify_all();
	for (std::vector<IThread *>::iterator it = _WorkerThreads.begin(); it != _WorkerThreads.end(); ++it)
	{
		IRunnable *runnable = (*it)->getRunnable();
		(*it)->wait();
		delete *it;
		delete runnable;
	}
	_WorkerThreads.clear();
	{
		CAutoMutex<CMutex> lock(_ProviderMutex);
		if (_Provider)
			_Provider->release(); // explicit teardown per the interface; the destructor (owned case) releases again idempotently
		_Provider.reset(); // owned provider is deleted here; a test provider stays owned by the test
	}
	_ProviderFromTest = false;
	// a pending test provider stays owned by the test (see setProviderForTest): never deleted here
	_TestProvider = 0;
	_TestProviderSet = false;
	{
		std::lock_guard<std::mutex> lock(_Mutex);
		_Queue.clear();
		_Results.clear();
		_InFlightBySender.clear();
	}
	{
		std::lock_guard<std::mutex> lock(_StateMutex);
		_Cache.clear();
		_CacheOrder.clear();
	}
	_Initialised = false;
	_StopWorker = false;
}

void CChatTranslator::update()
{
	// runtime provider swap: poll the provider cvars (a changed base URL/model/keep file snapshots
	// into the provider at init, so it needs the same swap as a changed kind). A failed init() at
	// startup is retried the same way once a cvar actually changes: not every tick, so a bad
	// configuration cannot spam provider construction and warnings.
	if (!_ProviderFromTest)
	{
		const std::string kind = ChatTranslationProvider.get();
		const std::string baseUrl = ChatTranslationBaseUrl.get();
		const std::string model = ChatTranslationModel.get();
		const std::string keepFile = ChatTranslationKeepFile.get();
		const bool configChanged = kind != _ProviderKindSnapshot || baseUrl != _ProviderBaseUrlSnapshot || model != _ProviderModelSnapshot || keepFile != _ProviderKeepFileSnapshot;
		if (configChanged)
		{
			_ProviderKindSnapshot = kind;
			_ProviderBaseUrlSnapshot = baseUrl;
			_ProviderModelSnapshot = model;
			_ProviderKeepFileSnapshot = keepFile;
			if (_Initialised)
				swapProvider(kind);
			else
				init(); // failed startup init: retry with the corrected configuration (init() re-snapshots)
		}
	}

	std::vector<CTranslationResult> drained;
	{
		std::lock_guard<std::mutex> lock(_Mutex);
		drained.assign(_Results.begin(), _Results.end());
		_Results.clear();
	}
	if (_ResultCallback)
	{
		for (std::vector<CTranslationResult>::const_iterator it = drained.begin(); it != drained.end(); ++it)
			_ResultCallback(*it);
	}
}

bool CChatTranslator::enqueue(const CTranslationJob &job)
{
	if (!_Initialised)
		return false;

	const uint32 queueSize = ChatTranslationQueueSize.get();
	const uint32 maxPerSender = ChatTranslationMaxJobsPerSender.get();

	{
		std::lock_guard<std::mutex> lock(_Mutex);
		bool throttled = false;
		if (queueSize == 0 || _Queue.size() >= queueSize)
			throttled = true;
		else if (maxPerSender != 0)
		{
			std::map<std::string, uint32>::const_iterator it = _InFlightBySender.find(job.SenderKey);
			if (it != _InFlightBySender.end() && it->second >= maxPerSender)
				throttled = true;
		}
		if (throttled)
		{
			++_Stats.Throttled;
			return false;
		}
		// the sliding window counts only lines that are going to be translated
		if (!_PlayerLimiter.tryAcquire(job.SenderKey, nowMs(), ChatTranslationMaxLinesPerPlayerPerMinute.get(), 60000))
		{
			++_Stats.PlayerThrottled;
			return false;
		}

		CQueueEntry entry;
		entry.Job = job;
		entry.EnqueueMs = nowMs();
		_Queue.push_back(entry);
		++_InFlightBySender[job.SenderKey];
		++_Stats.EnqueuedJobs;
	}
	{
		std::lock_guard<std::mutex> lock(_Mutex);
		if (_Collecting > 0)
			_BatchCv.notify_one();
		else
			_QueueCv.notify_one();
	}
	return true;
}

bool CChatTranslator::enqueueTest(const std::string &text, const std::string &targetLang)
{
	CTranslationJob job("translateTest", text, targetLang);
	job.ChatMode = 255;
	job.SenderName = "translateTest";
	return enqueue(job);
}

CChatTranslationUsageSnapshot CChatTranslator::getUsage()
{
	return _Usage.snapshot(time(0));
}

void CChatTranslator::setResultCallback(TResultCallback callback)
{
	_ResultCallback = callback;
}

void CChatTranslator::setProviderForTest(TRANSLATION::IProvider *provider)
{
	// not owned: a replaced pending pointer is simply forgotten (the caller still owns it)
	_TestProvider = provider;
	_TestProviderSet = provider != 0;
}

CChatTranslatorStats CChatTranslator::getStats()
{
	std::lock_guard<std::mutex> lock(_Mutex);
	return _Stats;
}

//-----------------------------------------------
//	Settings validation (untrusted client input, see chat_client.h)
//-----------------------------------------------

bool validateChatTranslationSettings(const CChatTranslationSettingsMsg &msg, const std::string &currentTarget, CChatTranslationSettingsState &out, std::string &error)
{
	error.clear();
	out.Enabled = msg.Enabled;

	std::string target = normaliseChatTranslationLanguageCode(msg.TargetLanguage);
	if (target.empty())
	{
		target = normaliseChatTranslationLanguageCode(currentTarget);
		out.TargetLanguage = isSupportedChatTranslationLanguage(target) ? target : "en";
	}
	else
	{
		// an explicit target outside the shared whitelist is refused, never silently rewritten:
		// the client validates with the same helper, so this only catches hand-written clients
		if (!isSupportedChatTranslationLanguage(target))
		{
			error = "unsupported target language";
			return false;
		}
		out.TargetLanguage = target;
	}

	if (msg.OptOut.size() > 6)
	{
		error = "too many opt-out languages";
		return false;
	}
	out.OptOut.clear();
	for (std::vector<std::string>::size_type i = 0; i < msg.OptOut.size(); ++i)
	{
		std::string code = normaliseChatTranslationLanguageCode(msg.OptOut[i]);
		if (code.size() > 3)
		{
			error = "opt-out language code too long";
			return false;
		}
		bool ascii = true;
		for (std::string::size_type j = 0; j < code.size(); ++j)
		{
			if ((unsigned char)code[j] >= 128)
				ascii = false;
		}
		if (code.empty() || !ascii || !isSupportedChatTranslationLanguage(code))
		{
			// deliberately not an error: an unknown extra code must not block the whole settings change,
			// but say so, or "why do I never get FR" stays undebuggable
			nldebug("ChatTranslation: dropping unsupported opt-out language '%s' from settings", code.c_str());
			continue;
		}
		if (std::find(out.OptOut.begin(), out.OptOut.end(), code) == out.OptOut.end())
			out.OptOut.push_back(code);
	}
	return true;
}

TChatTranslationRestore decideChatTranslationRestore(bool settingsSeen, bool saved, const CChatTranslationSettingsMsg &savedMsg, const std::string &currentTarget, CChatTranslationSettingsState &out)
{
	if (settingsSeen)
		return ChatTranslationKeep;
	std::string error;
	if (saved && validateChatTranslationSettings(savedMsg, currentTarget, out, error))
		return ChatTranslationApplySaved;
	return ChatTranslationInitDefault;
}

/* End of chat_translator.cpp */
