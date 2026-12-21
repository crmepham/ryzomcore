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

#ifndef RY_CHAT_TRANSLATOR_H
#define RY_CHAT_TRANSLATOR_H

#include "nel/misc/types_nl.h"
#include "nel/misc/entity_id.h"
#include "nel/misc/mutex.h"
#include "nel/misc/variable.h"

#include "game_share/base_types.h"

#include <ctime>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "server_share/chat_translation_provider.h"

// Translator cvars defined in chat_translator.cpp (declared here for the IOS files that read them)
extern NLMISC::CVariable<bool> EnableChatTranslation;
extern NLMISC::CVariable<uint32> ChatTranslationMaxTargetLangs;
extern NLMISC::CVariable<std::string> ChatTranslationModes;
extern NLMISC::CVariable<uint32> ChatTranslationWorkers;
extern NLMISC::CVariable<uint32> ChatTranslationBatchMax;
extern NLMISC::CVariable<uint32> ChatTranslationBatchWindowMs;
extern NLMISC::CVariable<uint32> ChatTranslationMaxLinesPerPlayerPerMinute;
extern NLMISC::CVariable<float> ChatTranslationMonthlyBudgetUsd;
extern NLMISC::CVariable<float> ChatTranslationInputUsdPerMTok;
extern NLMISC::CVariable<float> ChatTranslationOutputUsdPerMTok;
extern NLMISC::CVariable<std::string> ChatTranslationUsageFile;

/// One target language of a line and the players who read it.
struct CTranslationTarget
{
	std::string Lang; // lower-case whitelist code
	std::vector<TDataSetRow> Receivers; // snapshot taken at enqueue time

	CTranslationTarget() { }
	CTranslationTarget(const std::string &lang, const std::vector<TDataSetRow> &receivers)
	    : Lang(lang)
	    , Receivers(receivers)
	{
	}
};

/// One unit of translation work for CChatTranslator: ONE chat line and every target language it is
/// wanted in (one provider request per line). Text is the original line in UTF-8 (unmasked; masking,
/// cache and guards happen inside the translator). SenderKey is the fairness identity (the sender
/// entity id as text); it never reaches the provider. SenderName is for the chat log only.
struct CTranslationJob
{
	std::string SenderKey;
	std::string SenderName;
	std::string Text;
	std::string SenderLanguage; // sender's login language code; fallback source when the model reports none
	std::vector<CTranslationTarget> Targets;

	// Matching and delivery context, filled by the chat hooks: the result carries them back
	// unchanged so the client can attach the translation to its displayed line by hash.
	TDataSetIndex CompressedIndex;
	uint8 ChatMode;
	NLMISC::CEntityId DynChatChanID;
	uint64 TextHash;
	uint64 JobId; // key of the held line in the chat manager (0 = none), carried back in the result

	CTranslationJob()
	    : CompressedIndex(INVALID_DATASET_INDEX)
	    , ChatMode(0)
	    , DynChatChanID(NLMISC::CEntityId::Unknown)
	    , TextHash(0)
	    , JobId(0)
	{
	}
	/// Single target without receivers (tests, tools)
	CTranslationJob(const std::string &senderKey, const std::string &text, const std::string &targetLang)
	    : SenderKey(senderKey)
	    , Text(text)
	    , CompressedIndex(INVALID_DATASET_INDEX)
	    , ChatMode(0)
	    , DynChatChanID(NLMISC::CEntityId::Unknown)
	    , TextHash(0)
	    , JobId(0)
	{
		Targets.push_back(CTranslationTarget(targetLang, std::vector<TDataSetRow>()));
	}
};

/// A finished translation of one target language, for its receivers.
struct CTranslationDelivery
{
	std::string TargetLang;
	std::string Text; // restored translation (tags back), UTF-8
	std::vector<TDataSetRow> Receivers;
};

/// The outcome of one job, delivered on the main thread by CChatTranslator::update().
/// Deliveries are only set when Status is Ok. Player text can be in Deliveries, never in Error.
struct CTranslationResult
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
		Disabled, // feature off, or no provider
		Guarded, // too short, digits/punctuation only, markup only, forgery shape
		Trivial, // only common chat tokens, keep-list words or placeholders (gg, lol, an item link)
		Throttled, // per-sender in-flight cap, or queue full (counted at enqueue, no result emitted)
		Stale, // waited in the queue past ChatTranslationMaxQueueAgeMs
		BreakerOpen, // circuit breaker is cooling down
		Unsupported, // no target language inside the whitelist
		Unparsed, // not the expected JSON object, lost/invented placeholder, output guard
		Empty, // empty translation, or failed UTF-8 round trip
		TooLong, // over the provider limit, or over 255 UTF-16 units after translation
		SameLanguage, // model source equals every target, or the answer echoes the original
		ProviderFailed, // provider transport/HTTP/envelope failure (feeds the breaker)
		BudgetBlocked, // the monthly spending cap is reached
		Refused // the model refused the line or ran out of tokens
	};

	TStatus Status;
	TReason Reason;
	std::string SenderKey;
	std::string SenderName;
	std::string SourceLanguage; // lower-case whitelist code the model named (or the sender fallback)
	std::vector<CTranslationDelivery> Deliveries;
	std::string Error; // plain reason, no message text
	uint64 ElapsedMs;

	// carried back from the job for the delivery callback (see CTranslationJob)
	TDataSetIndex CompressedIndex;
	uint8 ChatMode;
	NLMISC::CEntityId DynChatChanID;
	uint64 TextHash;
	uint64 JobId;

	CTranslationResult()
	    : Status(Failed)
	    , Reason(None)
	    , ElapsedMs(0)
	    , CompressedIndex(INVALID_DATASET_INDEX)
	    , ChatMode(0)
	    , DynChatChanID(NLMISC::CEntityId::Unknown)
	    , TextHash(0)
	    , JobId(0)
	{
	}
};

/// Counters for one translator run. Reason counters count results; Throttled is counted at enqueue
/// (a throttled job never becomes a result). Only Failed feeds the breaker.
struct CChatTranslatorStats
{
	uint32 EnqueuedJobs; // accepted by enqueue()
	uint32 CompletedJobs; // processed by the worker (result queued)
	uint32 CacheHits;
	uint32 CacheMisses;
	uint32 ProviderCalls;
	uint32 ProviderFailures;
	uint32 BreakerOpens;
	uint32 Disabled;
	uint32 Guarded;
	uint32 Trivial; // only chat tokens / keep-list words (no request)
	uint32 DetectedLocal; // every target equals the locally detected source language (no request)
	uint32 BatchRequests; // requests that carried several lines
	uint32 Throttled;
	uint32 PlayerThrottled; // over ChatTranslationMaxLinesPerPlayerPerMinute (counted at enqueue)
	uint32 BudgetBlocked;
	uint32 Refused;
	uint32 Translated; // lines with at least one translation delivered
	uint32 Stale;
	uint32 BreakerOpen;
	uint32 Unsupported;
	uint32 Unparsed;
	uint32 Empty;
	uint32 TooLong;
	uint32 SameLanguage;
	uint32 Failed;

	CChatTranslatorStats()
	    : EnqueuedJobs(0)
	    , CompletedJobs(0)
	    , CacheHits(0)
	    , CacheMisses(0)
	    , ProviderCalls(0)
	    , ProviderFailures(0)
	    , BreakerOpens(0)
	    , Disabled(0)
	    , Guarded(0)
	    , Trivial(0)
	    , DetectedLocal(0)
	    , BatchRequests(0)
	    , Throttled(0)
	    , PlayerThrottled(0)
	    , BudgetBlocked(0)
	    , Refused(0)
	    , Translated(0)
	    , Stale(0)
	    , BreakerOpen(0)
	    , Unsupported(0)
	    , Unparsed(0)
	    , Empty(0)
	    , TooLong(0)
	    , SameLanguage(0)
	    , Failed(0)
	{
	}
};

/// Replaces every `{...}` token and every http(s) URL by `__TAG_n__` and keeps the matches in tags.
/// This is all the markup that can survive filterClientInput: colour codes and a leading `&` are
/// already rewritten to `.` there, and core4 chat has no item-link form.
bool maskTranslationTags(const std::string &text, std::string &masked, std::vector<std::string> &tags);

/// Puts the tags back into a masked translation. Placeholders are recognised case-insensitively and
/// with optional whitespace (`__ tag_0 __` counts), but every index must appear exactly once:
/// a lost or invented placeholder fails (the caller then reports Unparsed).
bool restoreTranslationTags(const std::string &maskedTranslation, const std::vector<std::string> &tags, std::string &restored);

/// The output guard: a masked translation must not carry `{`, `}` or the colour opener `@{`.
/// A bare `@` (names, addresses) is fine.
bool hasForbiddenTranslationMarkup(const std::string &maskedTranslation);

/// The output guard for one finished translation: the masked answer carries no `{`/`}`, and the
/// restored text has no control characters, is not longer than 3x the original + 40 bytes, and
/// carries no URL (http://, https://, ftp://, www.), markdown link (`](`) or `__TAG_` leftover
/// unless the original line had that same shape.
bool translationPassesOutputGuard(const std::string &original, const std::string &maskedTranslation, const std::string &restored);

/// True when modeName (e.g. "universe", from CChatGroup::groupTypeToString) is one of the names in the
/// comma list modes (ChatTranslationModes); case-insensitive, spaces around names ignored.
bool chatTranslationModeAllowed(const std::string &modes, const std::string &modeName);
/// The name a chat line is matched against ChatTranslationModes: "faction" for a dyn chat channel whose
/// EGS name starts with FACTION_ (the Kami, Karavan and nation channels), else groupName (e.g. "universe").
std::string chatTranslationModeName(const std::string &groupName, const std::string &dynChanName);

/// Sliding-window limiter: at most `limit` lines per key within windowMs. Not thread-safe by itself
/// (the translator calls it under its lock). limit 0 is unlimited.
class CSlidingWindowLimiter
{
public:
	bool tryAcquire(const std::string &key, uint64 nowMs, uint32 limit, uint64 windowMs);

private:
	std::map<std::string, std::vector<uint64> > _Hits;
};

/// "YYYY-MM" of a UTC time.
std::string chatTranslationMonthKey(time_t utc);

struct CChatTranslationUsageSnapshot
{
	std::string Month;
	uint64 Requests;
	uint64 InputTokens;
	uint64 OutputTokens;
	double Usd;

	CChatTranslationUsageSnapshot()
	    : Requests(0)
	    , InputTokens(0)
	    , OutputTokens(0)
	    , Usd(0)
	{
	}
};

/**
 * CChatTranslationUsage
 * Spend of the current UTC calendar month, kept in a small text file ("month input output usd
 * requests", written via temp file + rename after every change). A new month starts again at zero.
 * When the spend reaches ChatTranslationMonthlyBudgetUsd, allow() refuses until the month changes
 * (budget 0 always refuses). Thread-safe: the workers update it. Times are passed in for the tests.
 *
 * \author bierdosenhalter
 * \date 2026
 */
class CChatTranslationUsage
{
public:
	CChatTranslationUsage();
	/// Sets the file and loads it (a missing or damaged file starts at zero)
	void setFile(const std::string &path, time_t now);
	/// True when a request may be sent now; warns once per month when the cap is hit
	bool allow(time_t now);
	/// Adds one billed request
	void record(time_t now, uint32 inputTokens, uint32 outputTokens);
	CChatTranslationUsageSnapshot snapshot(time_t now);

private:
	void rollLocked(time_t now);
	void saveLocked();

	std::mutex _Mutex;
	std::string _File;
	CChatTranslationUsageSnapshot _Usage;
	bool _CapLogged;
};

/**
 * CFakeProvider
 * Deterministic provider for tests: configurable delay and failure cadence, no network.
 * Thread-safe counter/configuration; the configured delay itself runs outside the lock.
 *
 * \author bierdosenhalter
 * \date 2026
 */
class CFakeProvider : public TRANSLATION::IProvider
{
public:
	CFakeProvider();

	void setDelayMs(uint32 delayMs);
	void setFailEvery(uint32 calls); // 0: never fail; otherwise every n-th call fails
	void setSourceLanguage(const std::string &code); // lower-case, default "de"
	void setBatchSupport(bool enabled); // default off: lines go one by one
	uint32 batchCount() const; // batched requests received
	uint32 lastBatchSize() const;
	void setUsage(uint32 inputTokens, uint32 outputTokens); // reported (and charged) with every answer
	std::vector<std::string> lastTargets() const; // targets of the last request
	void setTransformPrefix(const std::string &prefix); // default "translated: "

	uint32 callCount() const;

	const char *name() const NL_OVERRIDE;
	TRANSLATION::CCapabilities capabilities() const NL_OVERRIDE;
	bool init(std::string &error) NL_OVERRIDE;
	TRANSLATION::CResult translate(const TRANSLATION::CRequest &request) NL_OVERRIDE;
	void translateBatch(const std::vector<TRANSLATION::CRequest> &requests, TRANSLATION::CBatchResult &result) NL_OVERRIDE;
	void release() NL_OVERRIDE;

private:
	uint32 _DelayMs;
	uint32 _FailEvery;
	uint32 _Calls;
	mutable NLMISC::CMutex _Mutex; // counter only; the delay itself runs unlocked
	std::string _SourceLanguage;
	std::string _Prefix;
	uint32 _InputTokens;
	uint32 _OutputTokens;
	bool _BatchSupport;
	uint32 _Batches;
	uint32 _LastBatchSize;
	std::vector<std::string> _LastTargets;
};

/**
 * Static translator manager: bounded queue, ChatTranslationWorkers worker threads (NLMISC::IRunnable), LRU cache on the
 * masked text, circuit breaker, queue-age limit and per-sender fairness. enqueue() is called from the
 * main thread (Step 7 hooks), the worker blocks in the provider, update() drains results on the main
 * thread. Nothing here touches the chat manager; delivery is the caller's callback.
 *
 * \author bierdosenhalter
 * \date 2026
 */
class CChatTranslator
{
public:
	typedef void (*TResultCallback)(const CTranslationResult &result);

	static bool init();
	static void release();
	static void update(); // drains finished results into the callback

	static bool enqueue(const CTranslationJob &job); // false = throttled (counter only, no result)
	/// Queues one test line (tagged "translateTest") through the normal worker path: never blocks the
	/// caller. The result comes back through the result callback. For the translateTest admin command.
	static bool enqueueTest(const std::string &text, const std::string &targetLang);
	static CChatTranslationUsageSnapshot getUsage();
	static void setResultCallback(TResultCallback callback);
	static void setProviderForTest(TRANSLATION::IProvider *provider); // not owned by the translator; call before init()
	static CChatTranslatorStats getStats();

private:
	CChatTranslator() { }
};

#endif // RY_CHAT_TRANSLATOR_H

/* End of chat_translator.h */
