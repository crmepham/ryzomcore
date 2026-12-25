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

// The chat-translation provider: the JSON answer format of the model, the OpenAI-compatible and
// Anthropic envelopes around it, and the factory. No network: the HTTP transport is faked.

#include <gtest/gtest.h>

#include "nel/misc/types_nl.h"
#include "nel/misc/json.h"
#include "nel/misc/mem_stream.h"
#include "nel/misc/path.h"
#include "nel/misc/variable.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "server_share/chat_translation_provider.h"
#include "server_share/chat_translation_cvars.h"
#include "chat_translator.h"
#include "chat_translation_filter.h"
#include "chat_translation_hold.h"
#include "chat_client.h"
#include "game_share/chat_translation.h"

using namespace TRANSLATION;

// provider cvars are declared in server_share/chat_translation_cvars.h (included above)
extern NLMISC::CVariable<bool> EnableChatTranslation;
extern NLMISC::CVariable<uint32> ChatTranslationQueueSize;
extern NLMISC::CVariable<uint32> ChatTranslationMaxQueueAgeMs;
extern NLMISC::CVariable<uint32> ChatTranslationCacheSize;
extern NLMISC::CVariable<uint32> ChatTranslationMinLength;
extern NLMISC::CVariable<uint32> ChatTranslationMaxJobsPerSender;
extern NLMISC::CVariable<uint32> ChatTranslationMaxErrors;
extern NLMISC::CVariable<uint32> ChatTranslationCooldownSec;

namespace /* anonymous */ {

class CFakeTransport : public CHttpTransport
{
public:
	CFakeTransport()
	    : Ok(true)
	    , Calls(0)
	    , TimeoutMs(0)
	{
		Response = R"({"choices":[{"message":{"role":"assistant","content":"{\"source\":\"de\",\"translations\":{\"es\":\"Como se dice loot en espanol?\"}}"}}]})";
	}

	bool postJson(const std::string &url, const std::string &body, const std::vector<std::string> &headers, uint32 timeoutMs, std::string &response, std::string &error) NL_OVERRIDE
	{
		++Calls;
		Url = url;
		Body = body;
		Headers = headers;
		TimeoutMs = timeoutMs;
		response = Response;
		error = Error;
		return Ok;
	}

	bool Ok;
	std::string Response;
	std::string Error;
	std::string Url;
	std::string Body;
	std::vector<std::string> Headers;
	uint32 TimeoutMs;
	int Calls;
};

const char *const s_KeyFile = "chat_translation_test_key.txt";
const char *const s_SecretKey = "sk-ant-test-SECRET-1234";

void writeKeyFile(const std::string &content)
{
	std::ofstream out(s_KeyFile, std::ios::binary | std::ios::trunc);
	out << content;
}

void setProviderConfig()
{
	ChatTranslationBaseUrl.set("http://127.0.0.1:1234/");
	ChatTranslationModel.set("test-model");
	ChatTranslationApiKey.set("");
	ChatTranslationApiKeyFile.set("chat_translation_test_no_such_key_file.txt");
	ChatTranslationExtraHeader.set("");
	ChatTranslationKeepFile.set("");
	ChatTranslationTimeoutMs.set(2000);
}

bool hasHeader(const CFakeTransport &transport, const std::string &header)
{
	return std::find(transport.Headers.begin(), transport.Headers.end(), header) != transport.Headers.end();
}

std::vector<std::string> vec(const char *a, const char *b = 0, const char *c = 0)
{
	std::vector<std::string> v;
	v.push_back(a);
	if (b)
		v.push_back(b);
	if (c)
		v.push_back(c);
	return v;
}

// An Anthropic Messages answer with one text block carrying the given JSON text (already escaped for JSON).
std::string anthropicAnswer(const std::string &escapedText, const std::string &stopReason = "end_turn", int inTok = 120, int outTok = 40)
{
	return "{\"id\":\"msg_1\",\"type\":\"message\",\"role\":\"assistant\",\"content\":[{\"type\":\"text\",\"text\":\"" + escapedText + "\"}],\"stop_reason\":\"" + stopReason + "\",\"usage\":{\"input_tokens\":" + std::to_string(inTok) + ",\"output_tokens\":" + std::to_string(outTok) + "}}";
}

const char *const s_TwoTargetAnswer = "{\\\"source\\\":\\\"de\\\",\\\"translations\\\":{\\\"en\\\":\\\"Hello world\\\",\\\"fr\\\":\\\"Bonjour le monde\\\"}}";

} // anonymous namespace

TEST(ChatTranslationParser, ValidJsonAnswer)
{
	CResult result;
	parseTranslationContent(R"({"source":"de","translations":{"es":"Como se dice loot en espanol?"}})", vec("es"), result);
	EXPECT_EQ(result.Status, CResult::Ok);
	EXPECT_EQ(result.Reason, CResult::None);
	EXPECT_EQ(result.SourceLanguage, "de");
	ASSERT_EQ(result.Translations.size(), 1u);
	EXPECT_EQ(result.Translations["es"], "Como se dice loot en espanol?");
}

TEST(ChatTranslationParser, SeveralTargetsAndUpperCaseSource)
{
	CResult result;
	parseTranslationContent("  \r\n{\"source\":\"JA\",\"translations\":{\"en\":\"one\",\"fr\":\"un\",\"de\":\"eins\"}}\r\n ", vec("en", "fr", "de"), result);
	EXPECT_EQ(result.Status, CResult::Ok);
	EXPECT_EQ(result.SourceLanguage, "ja");
	EXPECT_EQ(result.Translations.size(), 3u);
	EXPECT_EQ(result.Translations["fr"], "un");
}

TEST(ChatTranslationParser, UnknownSourceStaysEmpty)
{
	CResult result;
	parseTranslationContent(R"({"source":"UNKNOWN","translations":{"en":"lol"}})", vec("en"), result);
	EXPECT_EQ(result.Status, CResult::Ok);
	EXPECT_TRUE(result.SourceLanguage.empty());

	parseTranslationContent(R"({"source":"","translations":{"en":"Hola"}})", vec("en"), result);
	EXPECT_EQ(result.Status, CResult::Ok);
	EXPECT_TRUE(result.SourceLanguage.empty());
}

TEST(ChatTranslationParser, CodeFenceIsStripped)
{
	CResult result;
	parseTranslationContent("```json\r\n{\"source\":\"fr\",\"translations\":{\"en\":\"Hello\"}}\r\n```", vec("en"), result);
	EXPECT_EQ(result.Status, CResult::Ok);
	EXPECT_EQ(result.SourceLanguage, "fr");
}

TEST(ChatTranslationParser, ProseAroundObjectIsUnparsed)
{
	CResult result;
	parseTranslationContent(R"(Sure! {"source":"de","translations":{"en":"Hi"}})", vec("en"), result);
	EXPECT_EQ(result.Status, CResult::Skipped);
	EXPECT_EQ(result.Reason, CResult::Unparsed);
}

TEST(ChatTranslationParser, MissingFieldIsUnparsed)
{
	CResult result;
	parseTranslationContent(R"({"source":"de"})", vec("en"), result);
	EXPECT_EQ(result.Reason, CResult::Unparsed);
	parseTranslationContent(R"({"translations":{"en":"Hi"}})", vec("en"), result);
	EXPECT_EQ(result.Reason, CResult::Unparsed);
	// the old one-target shape is no answer any more
	parseTranslationContent(R"({"source":"de","translation":"Hi"})", vec("en"), result);
	EXPECT_EQ(result.Reason, CResult::Unparsed);
	// a requested target that is not in the answer, with nothing else usable
	parseTranslationContent(R"({"source":"de","translations":{"fr":"Salut"}})", vec("en"), result);
	EXPECT_EQ(result.Status, CResult::Skipped);
}

TEST(ChatTranslationParser, PartialAnswerKeepsTheGoodTargets)
{
	CResult result;
	parseTranslationContent(R"({"source":"de","translations":{"en":"Hi","fr":5,"es":"   "}})", vec("en", "fr", "es"), result);
	EXPECT_EQ(result.Status, CResult::Ok);
	ASSERT_EQ(result.Translations.size(), 1u);
	EXPECT_EQ(result.Translations["en"], "Hi");
}

TEST(ChatTranslationParser, BrokenJsonIsUnparsed)
{
	CResult result;
	parseTranslationContent(R"({"source":"de","translations":{"en":"Hola"})", vec("en"), result);
	EXPECT_EQ(result.Reason, CResult::Unparsed);
	parseTranslationContent("{\"source\":\"de\",\"translations\":{\"en\":\"Hola\"}} done", vec("en"), result);
	EXPECT_EQ(result.Reason, CResult::Unparsed);
}

TEST(ChatTranslationParser, EscapedQuoteIsKept)
{
	CResult result;
	parseTranslationContent(R"({"source":"de","translations":{"en":"He said \"Hello\""}})", vec("en"), result);
	EXPECT_EQ(result.Status, CResult::Ok);
	EXPECT_EQ(result.Translations["en"], "He said \"Hello\"");
}

TEST(ChatTranslationParser, MultiLineTranslationIsDropped)
{
	CResult result;
	parseTranslationContent(R"({"source":"de","translations":{"en":"Hi\nthere"}})", vec("en"), result);
	EXPECT_EQ(result.Status, CResult::Skipped);
	EXPECT_EQ(result.Reason, CResult::Unparsed);
	EXPECT_TRUE(result.Translations.empty());
}

TEST(ChatTranslationParser, EmptyTranslationIsEmpty)
{
	CResult result;
	parseTranslationContent(R"({"source":"fr","translations":{"en":"   "}})", vec("en"), result);
	EXPECT_EQ(result.Status, CResult::Skipped);
	EXPECT_EQ(result.Reason, CResult::Empty);
	EXPECT_EQ(result.SourceLanguage, "fr");
}

TEST(ChatTranslationParser, HostileAnswersAreRefused)
{
	CResult result;

	std::string nested = "{\"source\":\"de\",\"translations\":";
	nested.append(400, '[');
	nested.append(400, ']');
	nested += "}";
	parseTranslationContent(nested, vec("en"), result);
	EXPECT_EQ(result.Reason, CResult::Unparsed);

	parseTranslationContent("{\"source\":\"de\",\"translations\":{\"en\":\"a\\u0000b\"}}", vec("en"), result);
	EXPECT_EQ(result.Status, CResult::Skipped);
	EXPECT_TRUE(result.Translations.empty());

	parseTranslationContent("{\"source\":\"de\",\"translations\":{\"en\":\"a\\u000bb\"}}", vec("en"), result);
	EXPECT_EQ(result.Status, CResult::Skipped);

	// bytes that are not UTF-8 are copied as they are here; the translator's UTF-8 round trip
	// refuses them one layer later
	std::string invalid = "{\"source\":\"de\",\"translations\":{\"en\":\"a";
	invalid += (char)0xFF;
	invalid += "b\"}}";
	parseTranslationContent(invalid, vec("en"), result);
	EXPECT_EQ(result.Status, CResult::Ok);
	EXPECT_EQ(result.Translations["en"].size(), 3u);
}

TEST(ChatTranslationProvider, NullProviderSkips)
{
	IProvider *provider = createProvider("none");
	ASSERT_NE(provider, nullptr);
	EXPECT_EQ(std::string(provider->name()), "none");
	EXPECT_EQ(provider->capabilities().MaxTextLength, 0u);

	std::string error;
	EXPECT_TRUE(provider->init(error));
	CResult result = provider->translate(CRequest("Hallo", "en"));
	EXPECT_EQ(result.Status, CResult::Skipped);
	EXPECT_EQ(result.Reason, CResult::Disabled);
	provider->release();
	delete provider;
}

TEST(ChatTranslationProvider, UnknownKindReturnsNull)
{
	IProvider *provider = createProvider("definitely-not-a-provider");
	EXPECT_EQ(provider, nullptr);
}

TEST(ChatTranslationProvider, FactoryKnowsAnthropic)
{
	IProvider *provider = createProvider("anthropic");
	ASSERT_NE(provider, nullptr);
	EXPECT_EQ(std::string(provider->name()), "anthropic");
	delete provider;
}

TEST(ChatTranslationProvider, OpenAIInitRefusesEmptyBaseUrl)
{
	setProviderConfig();
	ChatTranslationBaseUrl.set("");

	CFakeTransport transport;
	COpenAICompatProvider provider(&transport);
	std::string error;
	EXPECT_FALSE(provider.init(error));
	EXPECT_FALSE(error.empty());
}

TEST(ChatTranslationProvider, OpenAINormalRoundTrip)
{
	setProviderConfig();
	ChatTranslationApiKey.set("secret");

	CFakeTransport transport;
	COpenAICompatProvider provider(&transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;
	EXPECT_EQ(std::string(provider.name()), "openai");
	EXPECT_EQ(provider.capabilities().MaxTextLength, 4096u);

	CResult result = provider.translate(CRequest("Wie sagt man loot auf Spanisch?", "es"));
	EXPECT_EQ(result.Status, CResult::Ok) << result.Error;
	EXPECT_EQ(result.SourceLanguage, "de");
	EXPECT_EQ(result.Translations["es"], "Como se dice loot en espanol?");

	EXPECT_EQ(transport.Calls, 1);
	EXPECT_EQ(transport.Url, "http://127.0.0.1:1234/v1/chat/completions");
	EXPECT_EQ(transport.TimeoutMs, 2000u);
	EXPECT_TRUE(hasHeader(transport, "Content-Type: application/json"));
	EXPECT_TRUE(hasHeader(transport, "Authorization: Bearer secret"));
	EXPECT_NE(transport.Body.find("\"model\":\"test-model\""), std::string::npos);
	EXPECT_NE(transport.Body.find("\"temperature\":0"), std::string::npos);
	// plain JSON instruction, no grammar (a fixed-order code list biased the source label)
	EXPECT_EQ(transport.Body.find("\"grammar\""), std::string::npos);
	EXPECT_NE(transport.Body.find("Answer only"), std::string::npos);
	EXPECT_NE(transport.Body.find("translations"), std::string::npos);
	EXPECT_NE(transport.Body.find("es (Spanish)"), std::string::npos);
	EXPECT_NE(transport.Body.find("Do not copy the message"), std::string::npos);
	EXPECT_NE(transport.Body.find("\"chat_template_kwargs\":{\"enable_thinking\":false}"), std::string::npos);
	EXPECT_NE(transport.Body.find("player names, guild names, place names"), std::string::npos);
	EXPECT_NE(transport.Body.find("Karavan"), std::string::npos);
	EXPECT_NE(transport.Body.find("Wie sagt man loot auf Spanisch?"), std::string::npos);
	provider.release();
}

TEST(ChatTranslationProvider, OpenAIOneRequestForSeveralTargets)
{
	setProviderConfig();
	CFakeTransport transport;
	transport.Response = R"({"choices":[{"message":{"content":"{\"source\":\"de\",\"translations\":{\"en\":\"Hello\",\"fr\":\"Salut\"}}"}}]})";
	COpenAICompatProvider provider(&transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;

	CResult result = provider.translate(CRequest("Hallo", vec("en", "fr")));
	EXPECT_EQ(result.Status, CResult::Ok) << result.Error;
	EXPECT_EQ(transport.Calls, 1);
	EXPECT_EQ(result.Translations.size(), 2u);
	EXPECT_NE(transport.Body.find("en (English), fr (French)"), std::string::npos);
	provider.release();
}

TEST(ChatTranslationProvider, OpenAIKeyFileWinsOverCvar)
{
	setProviderConfig();
	ChatTranslationApiKey.set("cvar-key");
	writeKeyFile("file-key\r\n");
	ChatTranslationApiKeyFile.set(s_KeyFile);

	CFakeTransport transport;
	COpenAICompatProvider provider(&transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;
	provider.translate(CRequest("Hallo", "en"));
	EXPECT_TRUE(hasHeader(transport, "Authorization: Bearer file-key"));
	provider.release();
	ChatTranslationApiKeyFile.set("chat_translation_test_no_such_key_file.txt");
	ChatTranslationApiKey.set("");
	std::remove(s_KeyFile);
}

TEST(ChatTranslationProvider, OpenAIExtraHeaderIsSent)
{
	setProviderConfig();
	ChatTranslationExtraHeader.set("X-Internal: shard");

	CFakeTransport transport;
	COpenAICompatProvider provider(&transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;
	provider.translate(CRequest("Hallo", "en"));
	EXPECT_TRUE(hasHeader(transport, "X-Internal: shard"));
	provider.release();
}

TEST(ChatTranslationProvider, OpenAIInitRefusesHeaderInjection)
{
	setProviderConfig();
	ChatTranslationExtraHeader.set("X-Internal: 1\r\nX-Evil: 1");

	CFakeTransport transport;
	COpenAICompatProvider provider(&transport);
	std::string error;
	EXPECT_FALSE(provider.init(error));
	EXPECT_FALSE(error.empty());
	EXPECT_EQ(transport.Calls, 0);

	ChatTranslationApiKey.set("token\r\nX-Evil: 1");
	EXPECT_FALSE(provider.init(error));
	EXPECT_EQ(transport.Calls, 0);

	ChatTranslationApiKey.set("");
	ChatTranslationExtraHeader.set("");
}

TEST(ChatTranslationProvider, TransportRefusesHeaderInjection)
{
	// Validation runs before connect, so this test needs no listening socket.
	TRANSLATION::CCurlTransport transport;
	const std::string url = "http://127.0.0.1:1/v1/chat/completions";
	std::string response;
	std::string error;

	std::vector<std::string> headers;
	headers.push_back("X-Inject: 1\r\nX-Evil: 1");
	EXPECT_FALSE(transport.postJson(url, "{}", headers, 100, response, error));
	EXPECT_EQ(error, "invalid HTTP header");

	headers[0] = std::string("X-Nul: a\0b", 10);
	EXPECT_FALSE(transport.postJson(url, "{}", headers, 100, response, error));
	EXPECT_EQ(error, "invalid HTTP header");

	headers[0] = "Content-Type application/json";
	EXPECT_FALSE(transport.postJson(url, "{}", headers, 100, response, error));
	EXPECT_EQ(error, "invalid HTTP header");

	headers[0] = "";
	EXPECT_FALSE(transport.postJson(url, "{}", headers, 100, response, error));
	EXPECT_EQ(error, "invalid HTTP header");
}

TEST(ChatTranslationProvider, OpenAITransportFailureIsFailed)
{
	setProviderConfig();

	CFakeTransport transport;
	transport.Ok = false;
	transport.Error = "could not connect";
	COpenAICompatProvider provider(&transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;

	CResult result = provider.translate(CRequest("Hallo", "en"));
	EXPECT_EQ(result.Status, CResult::Failed);
	EXPECT_EQ(result.Reason, CResult::Transport);
	EXPECT_EQ(result.Error, "could not connect");
	provider.release();
}

TEST(ChatTranslationProvider, OpenAIHttpErrorIsFailed)
{
	setProviderConfig();

	CFakeTransport transport;
	transport.Response = "HTTP/1.1 500 Internal Server Error\r\nContent-Type: application/json\r\n\r\n{}";
	COpenAICompatProvider provider(&transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;

	CResult result = provider.translate(CRequest("Hallo", "en"));
	EXPECT_EQ(result.Status, CResult::Failed);
	EXPECT_EQ(result.Reason, CResult::HttpError);
	provider.release();
}

TEST(ChatTranslationProvider, OpenAIHeaderBlockIsStripped)
{
	setProviderConfig();

	CFakeTransport transport;
	transport.Response = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n\r\n" + transport.Response;
	COpenAICompatProvider provider(&transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;

	CResult result = provider.translate(CRequest("Wie sagt man loot auf Spanisch?", "es"));
	EXPECT_EQ(result.Status, CResult::Ok) << result.Error;
	provider.release();
}

TEST(ChatTranslationProvider, OpenAILegacyTextChoice)
{
	setProviderConfig();

	CFakeTransport transport;
	transport.Response = R"({"choices":[{"text":"{\"source\":\"en\",\"translations\":{\"fr\":\"Bonjour\"}}"}]})";
	COpenAICompatProvider provider(&transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;

	CResult result = provider.translate(CRequest("Hallo", "fr"));
	EXPECT_EQ(result.Status, CResult::Ok) << result.Error;
	EXPECT_EQ(result.SourceLanguage, "en");
	EXPECT_EQ(result.Translations["fr"], "Bonjour");
	provider.release();
}

TEST(ChatTranslationProvider, OpenAIContentParts)
{
	setProviderConfig();

	CFakeTransport transport;
	transport.Response = R"({"choices":[{"message":{"content":[{"type":"text","text":"{\"source\":\"de\",\"translations\":{\"es\":\"Hola"},{"type":"text","text":" mundo\"}}"}]}}]})";
	COpenAICompatProvider provider(&transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;

	CResult result = provider.translate(CRequest("Wie geht es?", "es"));
	EXPECT_EQ(result.Status, CResult::Ok) << result.Error;
	EXPECT_EQ(result.Translations["es"], "Hola mundo");
	provider.release();
}

TEST(ChatTranslationProvider, OpenAIBadEnvelopeIsFailed)
{
	setProviderConfig();

	CFakeTransport transport;
	transport.Response = R"({"not_choices":true})";
	COpenAICompatProvider provider(&transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;

	CResult result = provider.translate(CRequest("Hallo", "en"));
	EXPECT_EQ(result.Status, CResult::Failed);
	EXPECT_EQ(result.Reason, CResult::BadEnvelope);
	provider.release();
}

TEST(ChatTranslationProvider, OpenAIUnparsedModelAnswerIsSkipped)
{
	setProviderConfig();

	CFakeTransport transport;
	transport.Response = R"({"choices":[{"message":{"content":"Of course! DE\nHola"}}]})";
	COpenAICompatProvider provider(&transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;

	CResult result = provider.translate(CRequest("Hallo", "es"));
	EXPECT_EQ(result.Status, CResult::Skipped);
	EXPECT_EQ(result.Reason, CResult::Unparsed);
	provider.release();
}

TEST(ChatTranslationProvider, OpenAIUnsupportedTargetIsSkipped)
{
	setProviderConfig();

	CFakeTransport transport;
	COpenAICompatProvider provider(&transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;

	CResult result = provider.translate(CRequest("Hallo", "xx"));
	EXPECT_EQ(result.Status, CResult::Skipped);
	EXPECT_EQ(result.Reason, CResult::Unsupported);
	EXPECT_EQ(transport.Calls, 0);
	provider.release();
}

//-----------------------------------------------
//	Anthropic provider
//-----------------------------------------------

namespace /* anonymous */ {

struct CAnthropicScope
{
	CFakeTransport Transport;

	CAnthropicScope()
	{
		setProviderConfig();
		ChatTranslationBaseUrl.set("");
		ChatTranslationModel.set("");
		writeKeyFile(std::string(s_SecretKey) + "\n");
		ChatTranslationApiKeyFile.set(s_KeyFile);
		Transport.Response = anthropicAnswer(s_TwoTargetAnswer);
	}
	~CAnthropicScope()
	{
		ChatTranslationApiKeyFile.set("chat_translation_test_no_such_key_file.txt");
		std::remove(s_KeyFile);
	}
};

} // anonymous namespace

TEST(ChatTranslationAnthropic, RequestHasTheExactShape)
{
	CAnthropicScope scope;
	CAnthropicProvider provider(&scope.Transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;

	CResult result = provider.translate(CRequest("Hallo Welt", vec("en", "fr")));
	ASSERT_EQ(result.Status, CResult::Ok) << result.Error;
	EXPECT_EQ(scope.Transport.Calls, 1);
	EXPECT_EQ(scope.Transport.Url, "https://api.anthropic.com/v1/messages");
	EXPECT_EQ(scope.Transport.TimeoutMs, 2000u);
	EXPECT_TRUE(hasHeader(scope.Transport, std::string("x-api-key: ") + s_SecretKey));
	EXPECT_TRUE(hasHeader(scope.Transport, "anthropic-version: 2026-10-21"));
	EXPECT_TRUE(hasHeader(scope.Transport, "content-type: application/json"));

	NLMISC::CJsonValue body;
	std::string parseError;
	ASSERT_TRUE(body.parse(scope.Transport.Body, parseError)) << parseError;
	EXPECT_EQ(body.get("model").getString(), "claude-haiku-5-5");
	EXPECT_EQ(body.get("max_tokens").getInt(), 1024);
	EXPECT_EQ(body.get("thinking").get("type").getString(), "disabled");
	EXPECT_EQ(body.get("output_config").get("effort").getString(), "low");
	const NLMISC::CJsonValue &format = body.get("output_config").get("format");
	EXPECT_EQ(format.get("type").getString(), "json_schema");
	EXPECT_TRUE(body.get("system").isString());
	ASSERT_EQ(body.get("messages").size(), 1u);
	EXPECT_EQ(body.get("messages").at(0).get("role").getString(), "user");
	EXPECT_EQ(body.get("messages").at(0).get("content").getString(), "Hallo Welt");

	// none of the sampling fields the model refuses, and no prefill
	EXPECT_FALSE(body.has("temperature"));
	EXPECT_FALSE(body.has("top_p"));
	EXPECT_FALSE(body.has("top_k"));
	EXPECT_EQ(scope.Transport.Body.find("temperature"), std::string::npos);
	EXPECT_EQ(scope.Transport.Body.find("assistant"), std::string::npos);

	// the schema requires exactly this line's targets and nothing else
	const NLMISC::CJsonValue &schema = format.get("schema");
	EXPECT_FALSE(schema.get("additionalProperties").getBool(true));
	const NLMISC::CJsonValue &translations = schema.get("properties").get("translations");
	EXPECT_FALSE(translations.get("additionalProperties").getBool(true));
	ASSERT_EQ(translations.get("required").size(), 2u);
	EXPECT_EQ(translations.get("required").at(0).getString(), "en");
	EXPECT_EQ(translations.get("required").at(1).getString(), "fr");
	EXPECT_TRUE(translations.get("properties").has("en"));
	EXPECT_TRUE(translations.get("properties").has("fr"));
	EXPECT_FALSE(translations.get("properties").has("de"));
	EXPECT_EQ(schema.get("properties").get("source").get("enum").size(), 6u);
	provider.release();
}

TEST(ChatTranslationAnthropic, CustomModelAndBaseUrl)
{
	CAnthropicScope scope;
	ChatTranslationBaseUrl.set("http://127.0.0.1:9999/");
	ChatTranslationModel.set("claude-test");
	CAnthropicProvider provider(&scope.Transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;
	provider.translate(CRequest("Hallo", vec("en", "fr")));
	EXPECT_EQ(scope.Transport.Url, "http://127.0.0.1:9999/v1/messages");
	EXPECT_NE(scope.Transport.Body.find("\"model\":\"claude-test\""), std::string::npos);
	provider.release();
}

TEST(ChatTranslationAnthropic, ZeroTimeoutBecomesThreeSeconds)
{
	CAnthropicScope scope;
	ChatTranslationTimeoutMs.set(0);
	CAnthropicProvider provider(&scope.Transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;
	provider.translate(CRequest("Hallo", vec("en", "fr")));
	EXPECT_EQ(scope.Transport.TimeoutMs, 5000u);
	provider.release();
	ChatTranslationTimeoutMs.set(2000);
}

TEST(ChatTranslationAnthropic, ResponseParsingAndUsage)
{
	CAnthropicScope scope;
	CAnthropicProvider provider(&scope.Transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;

	CResult result = provider.translate(CRequest("Hallo Welt", vec("en", "fr")));
	ASSERT_EQ(result.Status, CResult::Ok) << result.Error;
	EXPECT_EQ(result.SourceLanguage, "de");
	EXPECT_EQ(result.Translations["en"], "Hello world");
	EXPECT_EQ(result.Translations["fr"], "Bonjour le monde");
	EXPECT_TRUE(result.Charged);
	EXPECT_EQ(result.InputTokens, 120u);
	EXPECT_EQ(result.OutputTokens, 40u);
	provider.release();
}

TEST(ChatTranslationAnthropic, TextBlockIsFoundWhenItIsNotFirst)
{
	CAnthropicScope scope;
	scope.Transport.Response = std::string("{\"type\":\"message\",\"content\":[{\"type\":\"thinking\",\"thinking\":\"hmm\",\"signature\":\"x\"},{\"type\":\"text\",\"text\":\"") + s_TwoTargetAnswer + "\"}],\"stop_reason\":\"end_turn\",\"usage\":{\"input_tokens\":7,\"output_tokens\":3}}";
	CAnthropicProvider provider(&scope.Transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;
	CResult result = provider.translate(CRequest("Hallo Welt", vec("en", "fr")));
	EXPECT_EQ(result.Status, CResult::Ok) << result.Error;
	EXPECT_EQ(result.Translations.size(), 2u);
	provider.release();
}

TEST(ChatTranslationAnthropic, NoTextBlockIsABadEnvelope)
{
	CAnthropicScope scope;
	scope.Transport.Response = R"({"type":"message","content":[{"type":"thinking","thinking":"x"}],"stop_reason":"end_turn","usage":{"input_tokens":7,"output_tokens":3}})";
	CAnthropicProvider provider(&scope.Transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;
	CResult result = provider.translate(CRequest("Hallo Welt", vec("en", "fr")));
	EXPECT_EQ(result.Status, CResult::Failed);
	EXPECT_EQ(result.Reason, CResult::BadEnvelope);
	EXPECT_TRUE(result.Charged); // the tokens were billed
	provider.release();
}

TEST(ChatTranslationAnthropic, RefusalAndMaxTokensKeepTheOriginal)
{
	CAnthropicScope scope;
	CAnthropicProvider provider(&scope.Transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;

	scope.Transport.Response = anthropicAnswer(s_TwoTargetAnswer, "refusal", 90, 5);
	CResult result = provider.translate(CRequest("Hallo Welt", vec("en", "fr")));
	EXPECT_EQ(result.Status, CResult::Skipped);
	EXPECT_EQ(result.Reason, CResult::Refused);
	EXPECT_TRUE(result.Translations.empty());
	EXPECT_EQ(result.InputTokens, 90u); // still billed

	scope.Transport.Response = anthropicAnswer(s_TwoTargetAnswer, "max_tokens", 90, 1024);
	result = provider.translate(CRequest("Hallo Welt", vec("en", "fr")));
	EXPECT_EQ(result.Status, CResult::Skipped);
	EXPECT_EQ(result.Reason, CResult::Truncated);
	EXPECT_TRUE(result.Translations.empty());
	EXPECT_EQ(result.OutputTokens, 1024u);
	provider.release();
}

TEST(ChatTranslationAnthropic, OverloadAndServerErrorsFailWithRetryAfter)
{
	CAnthropicScope scope;
	CAnthropicProvider provider(&scope.Transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;

	scope.Transport.Response = "HTTP/1.1 429 Too Many Requests\r\nretry-after: 17\r\ncontent-type: application/json\r\n\r\n{\"type\":\"error\"}";
	CResult result = provider.translate(CRequest("Hallo Welt", vec("en")));
	EXPECT_EQ(result.Status, CResult::Failed);
	EXPECT_EQ(result.Reason, CResult::RateLimited);
	EXPECT_EQ(result.RetryAfterSec, 17u);
	EXPECT_FALSE(result.Fatal);

	scope.Transport.Response = "HTTP/1.1 529 \r\nRetry-After: 3\r\n\r\n{}";
	result = provider.translate(CRequest("Hallo Welt", vec("en")));
	EXPECT_EQ(result.Reason, CResult::RateLimited);
	EXPECT_EQ(result.RetryAfterSec, 3u);

	scope.Transport.Response = "HTTP/1.1 503 Service Unavailable\r\n\r\n{}";
	result = provider.translate(CRequest("Hallo Welt", vec("en")));
	EXPECT_EQ(result.Status, CResult::Failed);
	EXPECT_EQ(result.Reason, CResult::HttpError);
	EXPECT_EQ(result.RetryAfterSec, 0u);
	EXPECT_EQ(scope.Transport.Calls, 3); // no retries
	provider.release();
}

TEST(ChatTranslationAnthropic, RejectedKeyIsFatalAndNeverLogged)
{
	CAnthropicScope scope;
	CAnthropicProvider provider(&scope.Transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;

	scope.Transport.Response = "HTTP/1.1 401 Unauthorized\r\n\r\n{\"type\":\"error\"}";
	CResult result = provider.translate(CRequest("Hallo Welt", vec("en")));
	EXPECT_EQ(result.Status, CResult::Failed);
	EXPECT_EQ(result.Reason, CResult::AuthError);
	EXPECT_TRUE(result.Fatal);
	EXPECT_EQ(result.Error.find(s_SecretKey), std::string::npos);
	EXPECT_EQ(result.Error.find("SECRET"), std::string::npos);

	scope.Transport.Response = "HTTP/1.1 403 Forbidden\r\n\r\n{}";
	result = provider.translate(CRequest("Hallo Welt", vec("en")));
	EXPECT_TRUE(result.Fatal);
	provider.release();
}

TEST(ChatTranslationAnthropic, MissingKeyFileFailsWithoutAnyRequest)
{
	CAnthropicScope scope;
	ChatTranslationApiKeyFile.set("chat_translation_test_no_such_key_file.txt");
	CAnthropicProvider provider(&scope.Transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error; // the key may arrive later
	CResult result = provider.translate(CRequest("Hallo Welt", vec("en")));
	EXPECT_EQ(result.Status, CResult::Failed);
	EXPECT_EQ(result.Reason, CResult::AuthError);
	EXPECT_TRUE(result.Fatal);
	EXPECT_EQ(scope.Transport.Calls, 0);
	provider.release();
}

TEST(ChatTranslationAnthropic, KeyFileIsReloadedWhenItChanges)
{
	CAnthropicScope scope;
	CAnthropicProvider provider(&scope.Transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;
	provider.translate(CRequest("Hallo Welt", vec("en", "fr")));
	EXPECT_TRUE(hasHeader(scope.Transport, std::string("x-api-key: ") + s_SecretKey));

	std::this_thread::sleep_for(std::chrono::milliseconds(2100)); // file mtimes have a one second resolution
	writeKeyFile("sk-ant-rotated-9999");
	provider.translate(CRequest("Hallo Welt", vec("en", "fr")));
	EXPECT_TRUE(hasHeader(scope.Transport, "x-api-key: sk-ant-rotated-9999"));

	// a key that is not one clean token is refused, the request is not sent
	std::this_thread::sleep_for(std::chrono::milliseconds(2100));
	writeKeyFile("bad key with spaces");
	const int calls = scope.Transport.Calls;
	CResult result = provider.translate(CRequest("Hallo Welt", vec("en", "fr")));
	EXPECT_EQ(result.Reason, CResult::AuthError);
	EXPECT_EQ(scope.Transport.Calls, calls);
	provider.release();
}

TEST(ChatTranslationAnthropic, UnsupportedTargetIsSkippedWithoutARequest)
{
	CAnthropicScope scope;
	CAnthropicProvider provider(&scope.Transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;
	CResult result = provider.translate(CRequest("Hallo", vec("en", "xx")));
	EXPECT_EQ(result.Status, CResult::Skipped);
	EXPECT_EQ(result.Reason, CResult::Unsupported);
	EXPECT_EQ(scope.Transport.Calls, 0);
	provider.release();
}

TEST(ChatTranslationAnthropic, SchemaBuilderRequiresTheGivenTargets)
{
	NLMISC::CJsonValue schema;
	std::string parseError;
	ASSERT_TRUE(schema.parse(buildTranslationSchemaJson(vec("ru")), parseError));
	const NLMISC::CJsonValue &translations = schema.get("properties").get("translations");
	ASSERT_EQ(translations.get("required").size(), 1u);
	EXPECT_EQ(translations.get("required").at(0).getString(), "ru");
	EXPECT_EQ(schema.get("required").size(), 2u);
}

//-----------------------------------------------
//	chatTextHash (game_share): frozen values, so a build host cannot drift the matching key
//-----------------------------------------------

TEST(ChatTranslationHash, FrozenValues)
{
	EXPECT_EQ(chatTextHash(std::string("")), 14695981039346656037ULL);
	EXPECT_EQ(chatTextHash(std::string("Hello, world!")), 4094109891673226228ULL);
	EXPECT_EQ(chatTextHash(std::string("WTS {no_bubble} now")), 5036306800652687051ULL);

	ucstring unicode;
	unicode.fromUtf8("Bonjour le monde");
	EXPECT_EQ(chatTextHash(unicode), 14538794171787802450ULL);
	EXPECT_EQ(chatTextHash(unicode), chatTextHash(std::string("Bonjour le monde")));
}

//-----------------------------------------------
//	Settings validation (untrusted client input)
//-----------------------------------------------

TEST(ChatTranslationSettings, ValidMessageIsNormalised)
{
	CChatTranslationSettingsMsg msg;
	msg.Enabled = true;
	msg.TargetLanguage = "FR";
	msg.OptOut = { "EN", "en", "xx", "d\xc3\xa9", "" }; // dup, unsupported, non-ASCII, empty are dropped

	CChatTranslationSettingsState out;
	std::string error;
	ASSERT_TRUE(validateChatTranslationSettings(msg, "de", out, error)) << error;
	EXPECT_TRUE(out.Enabled);
	EXPECT_EQ(out.TargetLanguage, "fr");
	ASSERT_EQ(out.OptOut.size(), 1u);
	EXPECT_EQ(out.OptOut[0], "en");
}

TEST(ChatTranslationSettings, EmptyTargetKeepsCurrent)
{
	CChatTranslationSettingsMsg msg;
	CChatTranslationSettingsState out;
	std::string error;

	msg.TargetLanguage = "";
	ASSERT_TRUE(validateChatTranslationSettings(msg, "de", out, error));
	EXPECT_EQ(out.TargetLanguage, "de");
}

TEST(ChatTranslationSettings, UnsupportedTargetIsRefused)
{
	// explicit unsupported targets are refused, never silently rewritten to en:
	// the client validates against the same game_share whitelist before sending
	CChatTranslationSettingsMsg msg;
	CChatTranslationSettingsState out;
	std::string error;

	msg.TargetLanguage = "it";
	EXPECT_FALSE(validateChatTranslationSettings(msg, "de", out, error));
	EXPECT_FALSE(error.empty());
}

TEST(ChatTranslationSettings, HostileStringLengthIsBoundedByStream)
{
	// A hand-written client can declare an absurd string length. NeL's bit stream refuses it
	// (length past stream size) before allocating; our handler catches that exception.
	NLMISC::CMemStream out;
	bool enabled = true;
	out.serial(enabled);
	uint32 hugeLength = 0xFFFFFF;
	out.serial(hugeLength);

	NLMISC::CMemStream in(true);
	in.fill(out.buffer(), out.length());

	CChatTranslationSettingsMsg msg;
	EXPECT_THROW(in.serial(msg), NLMISC::Exception);
}

TEST(ChatTranslationSettings, TooManyOrTooLongOptOutRefuses)
{
	CChatTranslationSettingsMsg msg;
	CChatTranslationSettingsState out;
	std::string error;

	msg.OptOut = { "de", "en", "fr", "es", "ru", "ja", "de" };
	EXPECT_FALSE(validateChatTranslationSettings(msg, "en", out, error));

	msg.OptOut = { "english" };
	EXPECT_FALSE(validateChatTranslationSettings(msg, "en", out, error));
}

// What the EGS-saved settings do at registration (cbCharacterNameAndLang), also after an IOS restart.
TEST(ChatTranslationSettings, RestoreFromTheEgs)
{
	CChatTranslationSettingsMsg saved;
	saved.Enabled = true;
	saved.TargetLanguage = "FR";
	saved.OptOut.push_back("de");
	CChatTranslationSettingsState out;

	// settings the client already sent this session are never replaced
	EXPECT_EQ(decideChatTranslationRestore(true, true, saved, "en", out), ChatTranslationKeep);
	EXPECT_EQ(decideChatTranslationRestore(true, false, saved, "en", out), ChatTranslationKeep);

	// not seen yet and a valid saved state: applied, validated like the client's
	ASSERT_EQ(decideChatTranslationRestore(false, true, saved, "en", out), ChatTranslationApplySaved);
	EXPECT_TRUE(out.Enabled);
	EXPECT_EQ(out.TargetLanguage, "fr");
	ASSERT_EQ(out.OptOut.size(), 1u);
	EXPECT_EQ(out.OptOut[0], "de");

	// nothing saved: the login language default
	EXPECT_EQ(decideChatTranslationRestore(false, false, saved, "en", out), ChatTranslationInitDefault);

	// an invalid saved state (unsupported target) is ignored
	CChatTranslationSettingsMsg bad = saved;
	bad.TargetLanguage = "xx";
	EXPECT_EQ(decideChatTranslationRestore(false, true, bad, "en", out), ChatTranslationInitDefault);
	bad = saved;
	bad.OptOut.assign(7, "de");
	EXPECT_EQ(decideChatTranslationRestore(false, true, bad, "en", out), ChatTranslationInitDefault);
}

// Which lines reach a receiver at all. The target language is the player's own, the ignore list adds
// further source languages; nothing is compared against the target.
TEST(ChatTranslationSettings, SkipsLinesInTheOwnOrAnIgnoredLanguage)
{
	const std::vector<std::string> none;

	// a line already in the target language (the player's own) arrives as it was written
	EXPECT_TRUE(chatTranslationSkipsSource("de", "de", none));
	EXPECT_TRUE(chatTranslationSkipsSource("DE", "de", none));

	const std::vector<std::string> optOut = { "en", "fr" };
	// the languages added with /translation ignore stay untranslated as well
	EXPECT_TRUE(chatTranslationSkipsSource("en", "de", optOut));
	EXPECT_TRUE(chatTranslationSkipsSource(" fr\r\n", "de", optOut));
	// every other source is translated into the target
	EXPECT_FALSE(chatTranslationSkipsSource("es", "de", optOut));
	// an unknown source is no skip: the translator's sender-language fallback fills it in
	EXPECT_FALSE(chatTranslationSkipsSource("", "de", optOut));
	EXPECT_FALSE(chatTranslationSkipsSource("xx", "de", optOut));

	// the ignore list names source languages, never the target: a player who lists his own target
	// language still gets every other language translated (the queue used to drop him entirely)
	const std::vector<std::string> ownTarget = { "de" };
	EXPECT_FALSE(chatTranslationSkipsSource("en", "de", ownTarget));
	EXPECT_FALSE(chatTranslationSkipsSource("fr", "de", ownTarget));
}

//-----------------------------------------------
//	Masking and the output guard (translator side)
//-----------------------------------------------

TEST(ChatTranslationMasking, TagsAndUrlsBecomePlaceholders)
{
	std::string masked;
	std::vector<std::string> tags;
	ASSERT_TRUE(maskTranslationTags("WTS {no_bubble} see https://example.com/item now", masked, tags));
	EXPECT_EQ(masked, "WTS __TAG_0__ see __TAG_1__ now");
	ASSERT_EQ(tags.size(), 2u);
	EXPECT_EQ(tags[0], "{no_bubble}");
	EXPECT_EQ(tags[1], "https://example.com/item");
}

TEST(ChatTranslationMasking, PlayerForgedPlaceholderIsMaskedToo)
{
	// a player literal must not reach the model, otherwise restore can splice a real tag where the
	// model moved the forged token
	std::string masked;
	std::vector<std::string> tags;
	ASSERT_TRUE(maskTranslationTags("sell __TAG_0__ {break} cheap", masked, tags));
	EXPECT_EQ(masked, "sell __TAG_0__ __TAG_1__ cheap");
	ASSERT_EQ(tags.size(), 2u);
	EXPECT_EQ(tags[0], "__TAG_0__");
}

TEST(ChatTranslationMasking, RestoreIsCaseAndSpaceTolerant)
{
	const std::vector<std::string> tags = { "{break}", "https://x.y" };
	std::string restored;
	ASSERT_TRUE(restoreTranslationTags("go __tag_1__ __ TAG_0 __ end", tags, restored));
	EXPECT_EQ(restored, "go https://x.y {break} end");
}

TEST(ChatTranslationMasking, LostOrInventedPlaceholderFails)
{
	const std::vector<std::string> tags = { "{break}" };
	std::string restored;
	EXPECT_FALSE(restoreTranslationTags("no placeholder here", tags, restored));
	EXPECT_FALSE(restoreTranslationTags("__TAG_0__ __TAG_1__", tags, restored));
	EXPECT_FALSE(restoreTranslationTags("__TAG_0__ __TAG_0__", tags, restored));
	// an absurd digit run must fail cleanly, not overflow the index parse
	EXPECT_FALSE(restoreTranslationTags("__TAG_999999999999999999999__", tags, restored));
}

TEST(ChatTranslationMasking, OutputGuard)
{
	EXPECT_TRUE(hasForbiddenTranslationMarkup("hello {break}"));
	EXPECT_TRUE(hasForbiddenTranslationMarkup("hello }"));
	EXPECT_TRUE(hasForbiddenTranslationMarkup("@{FF0000}red"));
	EXPECT_FALSE(hasForbiddenTranslationMarkup("mail me at home@example.org"));
	EXPECT_FALSE(hasForbiddenTranslationMarkup("plain text"));
}

//-----------------------------------------------
//	CChatTranslator (queue, cache, fairness, breaker, budget)
//-----------------------------------------------

namespace /* anonymous */ {

const char *const s_UsageFile = "chat_translation_test_usage.txt";

std::vector<CTranslationResult> g_Results;

void collectResult(const CTranslationResult &result)
{
	g_Results.push_back(result);
}

/// A provider that always answers the same text for every target, for the placeholder/markup failure paths.
class CStaticProvider : public TRANSLATION::IProvider
{
public:
	std::string AnswerText;
	const char *name() const NL_OVERRIDE { return "static"; }
	TRANSLATION::CCapabilities capabilities() const NL_OVERRIDE { return TRANSLATION::CCapabilities(4096); }
	bool init(std::string &error) NL_OVERRIDE
	{
		error.clear();
		return true;
	}
	TRANSLATION::CResult translate(const TRANSLATION::CRequest &request) NL_OVERRIDE
	{
		TRANSLATION::CResult result;
		result.Status = TRANSLATION::CResult::Ok;
		result.Reason = TRANSLATION::CResult::None;
		result.SourceLanguage = "de";
		for (std::vector<std::string>::const_iterator it = request.Targets.begin(); it != request.Targets.end(); ++it)
			result.Translations[*it] = AnswerText;
		return result;
	}
	void release() NL_OVERRIDE { }
};

/// A provider that returns a prepared result.
class CScriptedProvider : public TRANSLATION::IProvider
{
public:
	CScriptedProvider()
	    : Calls(0)
	{
	}
	TRANSLATION::CResult Answer;
	std::atomic<int> Calls;
	const char *name() const NL_OVERRIDE { return "scripted"; }
	TRANSLATION::CCapabilities capabilities() const NL_OVERRIDE { return TRANSLATION::CCapabilities(4096); }
	bool init(std::string &error) NL_OVERRIDE
	{
		error.clear();
		return true;
	}
	TRANSLATION::CResult translate(const TRANSLATION::CRequest &) NL_OVERRIDE
	{
		++Calls;
		return Answer;
	}
	void release() NL_OVERRIDE { }
};

void configureTranslatorCvars()
{
	g_Results.clear();
	std::remove(s_UsageFile);
	std::remove((std::string(s_UsageFile) + ".tmp").c_str());
	EnableChatTranslation.set(true);
	ChatTranslationQueueSize.set(64);
	ChatTranslationMaxQueueAgeMs.set(20000);
	ChatTranslationCacheSize.set(1024);
	ChatTranslationMinLength.set(2);
	ChatTranslationMaxJobsPerSender.set(2);
	ChatTranslationMaxErrors.set(5);
	ChatTranslationCooldownSec.set(30);
	ChatTranslationMaxLinesPerPlayerPerMinute.set(0);
	ChatTranslationMonthlyBudgetUsd.set(20.0f);
	ChatTranslationInputUsdPerMTok.set(0.10f);
	ChatTranslationOutputUsdPerMTok.set(0.50f);
	ChatTranslationUsageFile.set(s_UsageFile);
	ChatTranslationWorkers.set(4);
	ChatTranslationBatchMax.set(8);
	ChatTranslationBatchWindowMs.set(150);
}

bool waitFor(uint32 count)
{
	for (int i = 0; i < 500; ++i)
	{
		CChatTranslator::update();
		if (g_Results.size() >= count)
			return true;
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	CChatTranslator::update();
	return g_Results.size() >= count;
}

struct CTranslatorScope
{
	CFakeProvider Fake;

	CTranslatorScope()
	{
		configureTranslatorCvars();
		CChatTranslator::setResultCallback(&collectResult);
		CChatTranslator::setProviderForTest(&Fake);
		EXPECT_TRUE(CChatTranslator::init());
	}

	~CTranslatorScope()
	{
		CChatTranslator::release();
		std::remove(s_UsageFile);
	}

	bool waitResults(uint32 count) { return waitFor(count); }
};

/// One job through a provider the test owns; returns the first result.
CTranslationResult runOne(TRANSLATION::IProvider *provider, const CTranslationJob &job)
{
	configureTranslatorCvars();
	CChatTranslator::setResultCallback(&collectResult);
	CChatTranslator::setProviderForTest(provider);
	EXPECT_TRUE(CChatTranslator::init());
	EXPECT_TRUE(CChatTranslator::enqueue(job));
	CTranslationResult result;
	if (waitFor(1))
		result = g_Results[0];
	CChatTranslator::release();
	std::remove(s_UsageFile);
	return result;
}

} // anonymous namespace

TEST(ChatTranslator, BasicTranslationAndCacheHit)
{
	CTranslatorScope scope;
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("alice", "Hallo Welt", "en")));
	ASSERT_TRUE(scope.waitResults(1));
	EXPECT_EQ(g_Results[0].Status, CTranslationResult::Ok);
	ASSERT_EQ(g_Results[0].Deliveries.size(), 1u);
	EXPECT_EQ(g_Results[0].Deliveries[0].TargetLang, "en");
	EXPECT_EQ(g_Results[0].Deliveries[0].Text, "translated: Hallo Welt");
	EXPECT_EQ(g_Results[0].SourceLanguage, "de");
	EXPECT_EQ(scope.Fake.callCount(), 1u);

	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("alice", "Hallo Welt", "en")));
	ASSERT_TRUE(scope.waitResults(2));
	EXPECT_EQ(g_Results[1].Status, CTranslationResult::Ok);
	EXPECT_EQ(scope.Fake.callCount(), 1u); // second time from the LRU cache
	EXPECT_GE(CChatTranslator::getStats().CacheHits, 1u);
	EXPECT_EQ(CChatTranslator::getStats().Translated, 2u);
}

TEST(ChatTranslator, OneRequestPerLineWithSeveralTargetsSplitsTheDeliveries)
{
	CTranslatorScope scope;
	ChatTranslationMaxJobsPerSender.set(1); // the fairness cap counts lines: one line with 3 targets is one
	CTranslationJob job;
	job.SenderKey = "alice";
	job.Text = "Hallo Welt";
	job.Targets.push_back(CTranslationTarget("en", std::vector<TDataSetRow>(2)));
	job.Targets.push_back(CTranslationTarget("fr", std::vector<TDataSetRow>(1)));
	job.Targets.push_back(CTranslationTarget("es", std::vector<TDataSetRow>(3)));
	ASSERT_TRUE(CChatTranslator::enqueue(job));
	ASSERT_TRUE(scope.waitResults(1));

	EXPECT_EQ(scope.Fake.callCount(), 1u); // one provider call for the line
	ASSERT_EQ(scope.Fake.lastTargets().size(), 3u);
	EXPECT_EQ(g_Results[0].Status, CTranslationResult::Ok);
	ASSERT_EQ(g_Results[0].Deliveries.size(), 3u);
	EXPECT_EQ(g_Results[0].Deliveries[0].TargetLang, "en");
	EXPECT_EQ(g_Results[0].Deliveries[0].Receivers.size(), 2u);
	EXPECT_EQ(g_Results[0].Deliveries[1].TargetLang, "fr");
	EXPECT_EQ(g_Results[0].Deliveries[1].Receivers.size(), 1u);
	EXPECT_EQ(g_Results[0].Deliveries[2].TargetLang, "es");
	EXPECT_EQ(g_Results[0].Deliveries[2].Receivers.size(), 3u);
	EXPECT_EQ(CChatTranslator::getStats().EnqueuedJobs, 1u);
}

TEST(ChatTranslator, TargetEqualToTheSourceIsSkipped)
{
	CTranslatorScope scope;
	scope.Fake.setSourceLanguage("fr");
	CTranslationJob job;
	job.SenderKey = "alice";
	job.Text = "Bonjour tout le monde";
	job.Targets.push_back(CTranslationTarget("en", std::vector<TDataSetRow>(1)));
	job.Targets.push_back(CTranslationTarget("fr", std::vector<TDataSetRow>(4)));
	ASSERT_TRUE(CChatTranslator::enqueue(job));
	ASSERT_TRUE(scope.waitResults(1));
	EXPECT_EQ(g_Results[0].Status, CTranslationResult::Ok);
	ASSERT_EQ(g_Results[0].Deliveries.size(), 1u);
	EXPECT_EQ(g_Results[0].Deliveries[0].TargetLang, "en");
}

TEST(ChatTranslator, TagsSurviveTheRoundTrip)
{
	CTranslatorScope scope;
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "WTS {no_bubble} now", "fr")));
	ASSERT_TRUE(scope.waitResults(1));
	ASSERT_EQ(g_Results[0].Status, CTranslationResult::Ok) << g_Results[0].Error;
	EXPECT_EQ(g_Results[0].Deliveries[0].Text, "translated: WTS {no_bubble} now");
}

TEST(ChatTranslator, GuardsSkipShortAndDigitLines)
{
	CTranslatorScope scope;
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "x", "en")));
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "12345", "en")));
	ASSERT_TRUE(scope.waitResults(2));
	EXPECT_EQ(g_Results[0].Reason, CTranslationResult::Guarded);
	EXPECT_EQ(g_Results[1].Reason, CTranslationResult::Guarded);
	EXPECT_EQ(scope.Fake.callCount(), 0u);
}

TEST(ChatTranslator, SameLanguageIsSkipped)
{
	CTranslatorScope scope;
	scope.Fake.setSourceLanguage("en");
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "Hello there", "en")));
	ASSERT_TRUE(scope.waitResults(1));
	EXPECT_EQ(g_Results[0].Status, CTranslationResult::Skipped);
	EXPECT_EQ(g_Results[0].Reason, CTranslationResult::SameLanguage);
}

TEST(ChatTranslator, MissingSourceFallsBackToSenderLanguage)
{
	CTranslatorScope scope;
	scope.Fake.setSourceLanguage("");

	CTranslationJob job("bob", "Hallo Welt", "en");
	job.SenderLanguage = "fr";
	ASSERT_TRUE(CChatTranslator::enqueue(job));
	ASSERT_TRUE(scope.waitResults(1));
	EXPECT_EQ(g_Results[0].Status, CTranslationResult::Ok);
	EXPECT_EQ(g_Results[0].SourceLanguage, "fr");

	CTranslationJob job2("alice", "Hallo Welt", "en");
	job2.SenderLanguage = "de";
	ASSERT_TRUE(CChatTranslator::enqueue(job2));
	ASSERT_TRUE(scope.waitResults(2));
	EXPECT_EQ(g_Results[1].Status, CTranslationResult::Ok);
	EXPECT_EQ(g_Results[1].SourceLanguage, "de");
	EXPECT_EQ(scope.Fake.callCount(), 1u);
}

TEST(ChatTranslator, FallbackSourceEqualTargetSkips)
{
	CTranslatorScope scope;
	scope.Fake.setSourceLanguage("");

	CTranslationJob job("bob", "Hello there", "en");
	job.SenderLanguage = "en";
	ASSERT_TRUE(CChatTranslator::enqueue(job));
	ASSERT_TRUE(scope.waitResults(1));
	EXPECT_EQ(g_Results[0].Status, CTranslationResult::Skipped);
	EXPECT_EQ(g_Results[0].Reason, CTranslationResult::SameLanguage);
}

TEST(ChatTranslator, DisabledFeatureSkips)
{
	CTranslatorScope scope;
	EnableChatTranslation.set(false);
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "Hallo Welt", "en")));
	ASSERT_TRUE(scope.waitResults(1));
	EXPECT_EQ(g_Results[0].Reason, CTranslationResult::Disabled);
	EXPECT_EQ(scope.Fake.callCount(), 0u);
}

TEST(ChatTranslator, PerSenderFairnessThrottles)
{
	CTranslatorScope scope;
	scope.Fake.setDelayMs(300);
	ChatTranslationMaxJobsPerSender.set(2);
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("spam", "first line here", "en")));
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("spam", "second line here", "en")));
	EXPECT_FALSE(CChatTranslator::enqueue(CTranslationJob("spam", "third line here", "en")));
	EXPECT_EQ(CChatTranslator::getStats().Throttled, 1u);
	ASSERT_TRUE(scope.waitResults(2));
}

TEST(ChatTranslator, ZeroQueueSizeThrottlesEverything)
{
	CTranslatorScope scope;
	ChatTranslationQueueSize.set(0);
	EXPECT_FALSE(CChatTranslator::enqueue(CTranslationJob("bob", "Hallo Welt", "en")));
	EXPECT_EQ(CChatTranslator::getStats().Throttled, 1u);
}

TEST(ChatTranslator, WorkersRunInParallel)
{
	CTranslatorScope scope;
	scope.Fake.setDelayMs(400);
	ChatTranslationMaxJobsPerSender.set(8);
	const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
	for (int i = 0; i < 4; ++i)
		ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("sender" + std::to_string(i), "different line number " + std::to_string(i), "en")));
	ASSERT_TRUE(scope.waitResults(4));
	const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
	EXPECT_LT(ms, 1400); // one worker would need 1600 ms
	EXPECT_EQ(scope.Fake.callCount(), 4u);
}

TEST(ChatTranslator, StaleJobIsDroppedAtDequeue)
{
	CTranslatorScope scope;
	ChatTranslationWorkers.set(1); // read at init: restart with one worker so the second job really waits
	CChatTranslator::release();
	scope.Fake.setDelayMs(250);
	CChatTranslator::setProviderForTest(&scope.Fake);
	ASSERT_TRUE(CChatTranslator::init());
	ChatTranslationMaxQueueAgeMs.set(50);
	ChatTranslationMaxJobsPerSender.set(8);
	g_Results.clear();
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "first line here", "en")));
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "second line here", "en")));
	ASSERT_TRUE(scope.waitResults(2));
	EXPECT_EQ(g_Results[0].Status, CTranslationResult::Ok);
	EXPECT_EQ(g_Results[1].Status, CTranslationResult::Skipped);
	EXPECT_EQ(g_Results[1].Reason, CTranslationResult::Stale);
	ChatTranslationWorkers.set(4);
}

TEST(ChatTranslator, BreakerOpensAfterMaxErrors)
{
	CTranslatorScope scope;
	scope.Fake.setFailEvery(1);
	ChatTranslationMaxErrors.set(2);
	ChatTranslationCooldownSec.set(60);

	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "first failing line", "en")));
	ASSERT_TRUE(scope.waitResults(1));
	EXPECT_EQ(g_Results[0].Status, CTranslationResult::Failed);

	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "second failing line", "en")));
	ASSERT_TRUE(scope.waitResults(2));
	EXPECT_EQ(g_Results[1].Status, CTranslationResult::Failed);
	EXPECT_EQ(CChatTranslator::getStats().BreakerOpens, 1u);

	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "third line blocked", "en")));
	ASSERT_TRUE(scope.waitResults(3));
	EXPECT_EQ(g_Results[2].Status, CTranslationResult::Skipped);
	EXPECT_EQ(g_Results[2].Reason, CTranslationResult::BreakerOpen);
	EXPECT_EQ(scope.Fake.callCount(), 2u);
}

TEST(ChatTranslator, BreakerProbeFailureReopensImmediately)
{
	CTranslatorScope scope;
	scope.Fake.setFailEvery(1);
	ChatTranslationMaxErrors.set(2);
	ChatTranslationCooldownSec.set(1);

	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "probe line one", "en")));
	ASSERT_TRUE(scope.waitResults(1));
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "probe line two", "en")));
	ASSERT_TRUE(scope.waitResults(2));
	EXPECT_EQ(CChatTranslator::getStats().BreakerOpens, 1u);

	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "probe line three", "en")));
	ASSERT_TRUE(scope.waitResults(3));
	EXPECT_EQ(g_Results[2].Reason, CTranslationResult::BreakerOpen);
	EXPECT_EQ(scope.Fake.callCount(), 2u);

	std::this_thread::sleep_for(std::chrono::milliseconds(1100));
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "probe line four", "en")));
	ASSERT_TRUE(scope.waitResults(4));
	EXPECT_EQ(g_Results[3].Status, CTranslationResult::Failed);
	EXPECT_EQ(scope.Fake.callCount(), 3u);
	EXPECT_EQ(CChatTranslator::getStats().BreakerOpens, 2u);

	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "probe line five", "en")));
	ASSERT_TRUE(scope.waitResults(5));
	EXPECT_EQ(g_Results[4].Reason, CTranslationResult::BreakerOpen);
	EXPECT_EQ(scope.Fake.callCount(), 3u);
}

TEST(ChatTranslator, RejectedKeyOpensTheBreakerAtOnce)
{
	CScriptedProvider provider;
	provider.Answer.Status = TRANSLATION::CResult::Failed;
	provider.Answer.Reason = TRANSLATION::CResult::AuthError;
	provider.Answer.Fatal = true;
	provider.Answer.Error = "the API refused the key (HTTP 401)";

	configureTranslatorCvars();
	CChatTranslator::setResultCallback(&collectResult);
	CChatTranslator::setProviderForTest(&provider);
	ASSERT_TRUE(CChatTranslator::init());
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "first line here", "en")));
	ASSERT_TRUE(waitFor(1));
	EXPECT_EQ(g_Results[0].Status, CTranslationResult::Failed);
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "second line here", "en")));
	ASSERT_TRUE(waitFor(2));
	EXPECT_EQ(g_Results[1].Reason, CTranslationResult::BreakerOpen);
	EXPECT_EQ(provider.Calls.load(), 1);
	CChatTranslator::release();
	std::remove(s_UsageFile);
}

TEST(ChatTranslator, RetryAfterIsTheBreakerCooldown)
{
	CScriptedProvider provider;
	provider.Answer.Status = TRANSLATION::CResult::Failed;
	provider.Answer.Reason = TRANSLATION::CResult::RateLimited;
	provider.Answer.RetryAfterSec = 1;

	configureTranslatorCvars();
	ChatTranslationCooldownSec.set(600); // the retry-after of 1 s must win over this
	CChatTranslator::setResultCallback(&collectResult);
	CChatTranslator::setProviderForTest(&provider);
	ASSERT_TRUE(CChatTranslator::init());
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "first line here", "en")));
	ASSERT_TRUE(waitFor(1));
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "second line here", "en")));
	ASSERT_TRUE(waitFor(2));
	EXPECT_EQ(g_Results[1].Reason, CTranslationResult::BreakerOpen);

	std::this_thread::sleep_for(std::chrono::milliseconds(1200));
	provider.Answer = TRANSLATION::CResult();
	provider.Answer.Status = TRANSLATION::CResult::Ok;
	provider.Answer.SourceLanguage = "de";
	provider.Answer.Translations["en"] = "probe answered";
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "third line here", "en")));
	ASSERT_TRUE(waitFor(3));
	EXPECT_EQ(g_Results[2].Status, CTranslationResult::Ok);
	CChatTranslator::release();
	std::remove(s_UsageFile);
}

TEST(ChatTranslator, RefusalKeepsTheOriginalAndIsCounted)
{
	CScriptedProvider provider;
	provider.Answer.Status = TRANSLATION::CResult::Skipped;
	provider.Answer.Reason = TRANSLATION::CResult::Refused;
	provider.Answer.Charged = true;
	provider.Answer.InputTokens = 100;
	provider.Answer.OutputTokens = 3;

	configureTranslatorCvars();
	CChatTranslator::setResultCallback(&collectResult);
	CChatTranslator::setProviderForTest(&provider);
	ASSERT_TRUE(CChatTranslator::init());
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "some line here", "en")));
	ASSERT_TRUE(waitFor(1));
	EXPECT_EQ(g_Results[0].Status, CTranslationResult::Skipped);
	EXPECT_EQ(g_Results[0].Reason, CTranslationResult::Refused);
	EXPECT_TRUE(g_Results[0].Deliveries.empty());
	EXPECT_EQ(CChatTranslator::getStats().Refused, 1u);
	EXPECT_EQ(CChatTranslator::getUsage().InputTokens, 100u); // billed all the same
	CChatTranslator::release();
	std::remove(s_UsageFile);
}

TEST(ChatTranslator, LruEvictsLeastRecentlyUsed)
{
	CTranslatorScope scope;
	ChatTranslationCacheSize.set(2);
	ChatTranslationMaxJobsPerSender.set(16);

	const char *texts[5] = { "alpha line", "bravo line", "alpha line", "charlie line", "bravo line" };
	for (uint32 i = 0; i < 5; ++i)
	{
		ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", texts[i], "en")));
		ASSERT_TRUE(scope.waitResults(i + 1));
	}
	EXPECT_EQ(scope.Fake.callCount(), 4u);
	EXPECT_EQ(CChatTranslator::getStats().CacheHits, 1u);
	EXPECT_EQ(CChatTranslator::getStats().CacheMisses, 4u);
}

TEST(ChatTranslator, LostPlaceholderIsUnparsed)
{
	CStaticProvider provider;
	provider.AnswerText = "nothing usable";
	const CTranslationResult result = runOne(&provider, CTranslationJob("bob", "look {no_bubble} here", "en"));
	EXPECT_EQ(result.Status, CTranslationResult::Skipped);
	EXPECT_EQ(result.Reason, CTranslationResult::Unparsed);
}

TEST(ChatTranslator, RuntimeProviderSwap)
{
	// real init path (no test provider): the cvar change alone must swap the provider
	configureTranslatorCvars();
	ChatTranslationMaxJobsPerSender.set(8);
	ChatTranslationApiKey.set("");
	ChatTranslationExtraHeader.set("");
	ChatTranslationKeepFile.set("");
	ChatTranslationBaseUrl.set("");
	ChatTranslationModel.set("");
	ChatTranslationProvider.set("none");
	CChatTranslator::setResultCallback(&collectResult);
	ASSERT_TRUE(CChatTranslator::init());

	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "first line here", "en")));
	ASSERT_TRUE(waitFor(1));
	EXPECT_EQ(g_Results[0].Reason, CTranslationResult::Disabled);

	// point the cvar at a dead local endpoint and let update() perform the swap
	ChatTranslationBaseUrl.set("http://127.0.0.1:9");
	ChatTranslationModel.set("x");
	ChatTranslationProvider.set("openai");
	CChatTranslator::update();
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "second line here", "en")));
	ASSERT_TRUE(waitFor(2));
	EXPECT_EQ(g_Results[1].Status, CTranslationResult::Failed); // connection refused, not Disabled anymore

	ChatTranslationProvider.set("bogus");
	CChatTranslator::update();
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "third line here", "en")));
	ASSERT_TRUE(waitFor(3));
	EXPECT_EQ(g_Results[2].Status, CTranslationResult::Failed);

	ChatTranslationProvider.set("none");
	CChatTranslator::update();
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "fourth line here", "en")));
	ASSERT_TRUE(waitFor(4));
	EXPECT_EQ(g_Results[3].Reason, CTranslationResult::Disabled);

	CChatTranslator::release();
	std::remove(s_UsageFile);
	ChatTranslationProvider.set("none");
	ChatTranslationBaseUrl.set("");
	ChatTranslationModel.set("");
}

TEST(ChatTranslator, MarkupInAnswerIsUnparsed)
{
	CStaticProvider provider;
	provider.AnswerText = "translated {break} text";
	const CTranslationResult result = runOne(&provider, CTranslationJob("bob", "Hallo Welt", "en"));
	EXPECT_EQ(result.Status, CTranslationResult::Skipped);
	EXPECT_EQ(result.Reason, CTranslationResult::Unparsed);
}

TEST(ChatTranslator, InvalidUtf8AnswerIsDropped)
{
	CStaticProvider provider;
	provider.AnswerText = "Hallo ";
	provider.AnswerText += (char)0xFF;
	provider.AnswerText += " Welt";
	const CTranslationResult result = runOne(&provider, CTranslationJob("bob", "Hallo Welt", "en"));
	EXPECT_EQ(result.Status, CTranslationResult::Skipped);
	EXPECT_EQ(result.Reason, CTranslationResult::Empty);
}

TEST(ChatTranslator, OutputGuardDropsALinkTheOriginalDidNotHave)
{
	CStaticProvider provider;
	provider.AnswerText = "great deal see www.evil.example now";
	const CTranslationResult result = runOne(&provider, CTranslationJob("bob", "Hallo Welt", "en"));
	EXPECT_EQ(result.Status, CTranslationResult::Skipped);
	EXPECT_EQ(result.Reason, CTranslationResult::Unparsed);
	EXPECT_TRUE(result.Deliveries.empty());
}

//-----------------------------------------------
//	Output guard, mode filter, per-player window
//-----------------------------------------------

TEST(ChatTranslationGuard, OutputGuardRules)
{
	EXPECT_TRUE(translationPassesOutputGuard("Hallo Welt", "Hello world", "Hello world"));
	// URL shapes the original did not have
	EXPECT_FALSE(translationPassesOutputGuard("Hallo", "see http://x.y", "see http://x.y"));
	EXPECT_FALSE(translationPassesOutputGuard("Hallo", "see HTTPS://x.y", "see HTTPS://x.y"));
	EXPECT_FALSE(translationPassesOutputGuard("Hallo", "visit www.x.y", "visit www.x.y"));
	EXPECT_FALSE(translationPassesOutputGuard("Hallo", "[a](b)", "[a](b)"));
	EXPECT_FALSE(translationPassesOutputGuard("Hallo", "left __TAG_0__ over", "left __TAG_0__ over"));
	// the same shape in the original is fine (a link the player wrote)
	EXPECT_TRUE(translationPassesOutputGuard("look www.fan.site", "regarde www.fan.site", "regarde www.fan.site"));
	// braces in the masked answer, control characters, and the length bound
	EXPECT_FALSE(translationPassesOutputGuard("Hallo", "a {b} c", "a {b} c"));
	EXPECT_FALSE(translationPassesOutputGuard("Hallo", "a}", "a}"));
	EXPECT_FALSE(translationPassesOutputGuard("Hallo", "a\x01" "b", "a\x01" "b"));
	EXPECT_FALSE(translationPassesOutputGuard("Hallo", "a\x7f" "b", "a\x7f" "b"));
	EXPECT_TRUE(translationPassesOutputGuard("Hi", std::string(46, 'x'), std::string(46, 'x'))); // 3 * 2 + 40
	EXPECT_FALSE(translationPassesOutputGuard("Hi", std::string(47, 'x'), std::string(47, 'x')));
	// a restored tag brace is fine: the brace check is on the masked answer only
	EXPECT_TRUE(translationPassesOutputGuard("WTS {no_bubble} now", "VTS __TAG_0__ nu", "VTS {no_bubble} nu"));
}

TEST(ChatTranslationModes, ListedModesAreAccepted)
{
	const std::string defaults = "universe,guild,team,region,say,shout,tell";
	EXPECT_TRUE(chatTranslationModeAllowed(defaults, "universe"));
	EXPECT_TRUE(chatTranslationModeAllowed(defaults, "guild"));
	EXPECT_TRUE(chatTranslationModeAllowed(defaults, "team"));
	EXPECT_TRUE(chatTranslationModeAllowed(defaults, "region"));
	EXPECT_TRUE(chatTranslationModeAllowed(defaults, "say"));
	EXPECT_TRUE(chatTranslationModeAllowed(defaults, "shout"));
	EXPECT_TRUE(chatTranslationModeAllowed(defaults, "tell"));
	EXPECT_FALSE(chatTranslationModeAllowed("universe,guild", "tell"));
	// anything not listed is rejected: dyn chat channels, civilization, system
	EXPECT_FALSE(chatTranslationModeAllowed(defaults, "dyn_chat"));
	EXPECT_FALSE(chatTranslationModeAllowed(defaults, "civilization"));
	EXPECT_FALSE(chatTranslationModeAllowed(defaults, "territory"));
	EXPECT_FALSE(chatTranslationModeAllowed(defaults, "system"));
	EXPECT_FALSE(chatTranslationModeAllowed(defaults, ""));
	// names are matched whole
	EXPECT_FALSE(chatTranslationModeAllowed("universe", "uni"));
	EXPECT_FALSE(chatTranslationModeAllowed("shout", "out"));
	// spaces and case do not matter; the list is editable
	EXPECT_TRUE(chatTranslationModeAllowed(" Universe , REGION ", "region"));
	EXPECT_TRUE(chatTranslationModeAllowed("universe,dyn_chat", "dyn_chat"));
	EXPECT_FALSE(chatTranslationModeAllowed("", "universe"));
}

TEST(ChatTranslationModes, DefaultCvarCoversTheFreeChatModes)
{
	EXPECT_TRUE(chatTranslationModeAllowed(ChatTranslationModes.get(), "universe"));
	EXPECT_TRUE(chatTranslationModeAllowed(ChatTranslationModes.get(), "say"));
	EXPECT_TRUE(chatTranslationModeAllowed(ChatTranslationModes.get(), "tell"));
	EXPECT_TRUE(chatTranslationModeAllowed(ChatTranslationModes.get(), "faction"));
}

TEST(ChatTranslationModes, FactionChannelsHaveTheirOwnModeName)
{
	// the Kami, Karavan and nation channels (EGS names FACTION_<CLAN>) are "faction"
	EXPECT_EQ("faction", chatTranslationModeName("dyn_chat", "FACTION_KAMI"));
	EXPECT_EQ("faction", chatTranslationModeName("dyn_chat", "FACTION_ZORAI"));
	EXPECT_EQ("faction", chatTranslationModeName("dyn_chat", "faction_karavan"));
	// any other dyn chat channel stays "dyn_chat": community, language, event and player channels
	EXPECT_EQ("dyn_chat", chatTranslationModeName("dyn_chat", "en"));
	EXPECT_EQ("dyn_chat", chatTranslationModeName("dyn_chat", ""));
	EXPECT_EQ("dyn_chat", chatTranslationModeName("dyn_chat", "FACTIONS"));
	// a name only matters for dyn chat
	EXPECT_EQ("universe", chatTranslationModeName("universe", "FACTION_KAMI"));
	// so the default list takes faction channels and leaves the other dyn chat channels out
	EXPECT_TRUE(chatTranslationModeAllowed(ChatTranslationModes.get(), chatTranslationModeName("dyn_chat", "FACTION_FYROS")));
	EXPECT_FALSE(chatTranslationModeAllowed(ChatTranslationModes.get(), chatTranslationModeName("dyn_chat", "fr")));
	EXPECT_FALSE(chatTranslationModeAllowed(ChatTranslationModes.get(), "dyn_chat"));
}

TEST(ChatTranslationLimit, SlidingWindowPerSender)
{
	CSlidingWindowLimiter limiter;
	const uint64 window = 60000;
	// 3 per minute
	EXPECT_TRUE(limiter.tryAcquire("a", 1000, 3, window));
	EXPECT_TRUE(limiter.tryAcquire("a", 2000, 3, window));
	EXPECT_TRUE(limiter.tryAcquire("a", 3000, 3, window));
	EXPECT_FALSE(limiter.tryAcquire("a", 4000, 3, window));
	// another sender has its own window
	EXPECT_TRUE(limiter.tryAcquire("b", 4000, 3, window));
	// a refused line does not extend the window: the first hit leaves at 61000
	EXPECT_FALSE(limiter.tryAcquire("a", 60999, 3, window));
	EXPECT_TRUE(limiter.tryAcquire("a", 61000, 3, window));
	EXPECT_FALSE(limiter.tryAcquire("a", 61500, 3, window)); // 2000, 3000, 61000 are inside
	EXPECT_TRUE(limiter.tryAcquire("a", 63000, 3, window)); // 2000 left
	// 0 is unlimited
	for (int i = 0; i < 50; ++i)
		EXPECT_TRUE(limiter.tryAcquire("c", 1000 + i, 0, window));
}

TEST(ChatTranslator, PerPlayerLimitStopsTheLinesAndIsCounted)
{
	CTranslatorScope scope;
	ChatTranslationMaxLinesPerPlayerPerMinute.set(2);
	ChatTranslationMaxJobsPerSender.set(10);
	EXPECT_TRUE(CChatTranslator::enqueue(CTranslationJob("alice", "first line here", "en")));
	EXPECT_TRUE(CChatTranslator::enqueue(CTranslationJob("alice", "second line here", "en")));
	EXPECT_FALSE(CChatTranslator::enqueue(CTranslationJob("alice", "third line here", "en")));
	EXPECT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "bob line here", "en"))); // other player
	EXPECT_EQ(CChatTranslator::getStats().PlayerThrottled, 1u);
	ASSERT_TRUE(scope.waitResults(3));
}

//-----------------------------------------------
//	Spending cap
//-----------------------------------------------

TEST(ChatTranslationUsage, MonthKeyIsUtcCalendarMonth)
{
	EXPECT_EQ(chatTranslationMonthKey(0), "1970-01");
	EXPECT_EQ(chatTranslationMonthKey(1798675200), "2026-12"); // 2026-12-31 00:00:00 UTC
	EXPECT_EQ(chatTranslationMonthKey(1798675200 + 86400), "2027-01");
	EXPECT_EQ(chatTranslationMonthKey(1798675200 + 86400 - 1), "2026-12");
	EXPECT_EQ(chatTranslationMonthKey(1709164800), "2024-02"); // 2024-02-29 00:00:00 UTC, leap day
	EXPECT_EQ(chatTranslationMonthKey(1709164800 + 86400), "2024-03");
}

TEST(ChatTranslationUsage, AccountsPersistsAndRollsOver)
{
	std::remove(s_UsageFile);
	ChatTranslationMonthlyBudgetUsd.set(20.0f);
	ChatTranslationInputUsdPerMTok.set(1.0f); // $1 per million: easy numbers
	ChatTranslationOutputUsdPerMTok.set(5.0f);
	const time_t dec = 1797465600; // 2026-12-17
	{
		CChatTranslationUsage usage;
		usage.setFile(s_UsageFile, dec);
		EXPECT_TRUE(usage.allow(dec));
		usage.record(dec, 1000000, 200000); // $1 + $1
		usage.record(dec, 500000, 0); // $0.5
		const CChatTranslationUsageSnapshot snap = usage.snapshot(dec);
		EXPECT_EQ(snap.Month, "2026-12");
		EXPECT_EQ(snap.Requests, 2u);
		EXPECT_EQ(snap.InputTokens, 1500000u);
		EXPECT_EQ(snap.OutputTokens, 200000u);
		EXPECT_NEAR(snap.Usd, 2.5, 1e-6);
	}
	{
		// a restart reads the file back, in the same month
		CChatTranslationUsage usage;
		usage.setFile(s_UsageFile, dec);
		const CChatTranslationUsageSnapshot snap = usage.snapshot(dec);
		EXPECT_EQ(snap.Requests, 2u);
		EXPECT_NEAR(snap.Usd, 2.5, 1e-6);

		// the next month starts again at zero
		const time_t jan = dec + 20 * 86400;
		EXPECT_TRUE(usage.allow(jan));
		const CChatTranslationUsageSnapshot next = usage.snapshot(jan);
		EXPECT_EQ(next.Month, "2027-01");
		EXPECT_EQ(next.Requests, 0u);
		EXPECT_NEAR(next.Usd, 0.0, 1e-9);
		usage.record(jan, 1000000, 0);
	}
	{
		// the file holds the new month now, and no temp file is left behind
		CChatTranslationUsage usage;
		usage.setFile(s_UsageFile, dec + 20 * 86400);
		EXPECT_EQ(usage.snapshot(dec + 20 * 86400).Requests, 1u);
		std::ifstream tmp((std::string(s_UsageFile) + ".tmp").c_str());
		EXPECT_FALSE(tmp.good());
	}
	std::remove(s_UsageFile);
	ChatTranslationInputUsdPerMTok.set(0.10f);
	ChatTranslationOutputUsdPerMTok.set(0.50f);
}

TEST(ChatTranslationUsage, CapBlocksUntilTheMonthChanges)
{
	std::remove(s_UsageFile);
	ChatTranslationMonthlyBudgetUsd.set(1.0f);
	ChatTranslationInputUsdPerMTok.set(1.0f);
	ChatTranslationOutputUsdPerMTok.set(1.0f);
	const time_t dec = 1797465600;
	CChatTranslationUsage usage;
	usage.setFile(s_UsageFile, dec);
	EXPECT_TRUE(usage.allow(dec));
	usage.record(dec, 900000, 0); // 0.90 of 1.00
	EXPECT_TRUE(usage.allow(dec));
	usage.record(dec, 100000, 0); // 1.00: reached
	EXPECT_FALSE(usage.allow(dec));
	EXPECT_FALSE(usage.allow(dec + 86400));
	EXPECT_TRUE(usage.allow(dec + 20 * 86400)); // January

	ChatTranslationMonthlyBudgetUsd.set(0.0f); // 0 means no translation at all
	EXPECT_FALSE(usage.allow(dec + 20 * 86400));
	std::remove(s_UsageFile);
	ChatTranslationMonthlyBudgetUsd.set(20.0f);
	ChatTranslationInputUsdPerMTok.set(0.10f);
	ChatTranslationOutputUsdPerMTok.set(0.50f);
}

TEST(ChatTranslationUsage, DamagedFileStartsFromZero)
{
	std::remove(s_UsageFile);
	{
		std::ofstream out(s_UsageFile);
		out << "garbage in the file\n";
	}
	CChatTranslationUsage usage;
	usage.setFile(s_UsageFile, 1797465600);
	EXPECT_EQ(usage.snapshot(1797465600).Requests, 0u);
	std::remove(s_UsageFile);
}

TEST(ChatTranslator, BudgetCapStopsTheRequests)
{
	CTranslatorScope scope;
	ChatTranslationMonthlyBudgetUsd.set(1.0f);
	ChatTranslationInputUsdPerMTok.set(1.0f);
	ChatTranslationOutputUsdPerMTok.set(1.0f);
	scope.Fake.setUsage(1000000, 0); // one answer costs the whole budget
	ChatTranslationMaxJobsPerSender.set(8);

	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "first line here", "en")));
	ASSERT_TRUE(scope.waitResults(1));
	EXPECT_EQ(g_Results[0].Status, CTranslationResult::Ok);
	EXPECT_EQ(scope.Fake.callCount(), 1u);

	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "second line here", "en")));
	ASSERT_TRUE(scope.waitResults(2));
	EXPECT_EQ(g_Results[1].Status, CTranslationResult::Skipped);
	EXPECT_EQ(g_Results[1].Reason, CTranslationResult::BudgetBlocked);
	EXPECT_EQ(scope.Fake.callCount(), 1u); // no request was sent
	EXPECT_EQ(CChatTranslator::getStats().BudgetBlocked, 1u);

	// a line already in the cache is still served: it costs nothing
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "first line here", "en")));
	ASSERT_TRUE(scope.waitResults(3));
	EXPECT_EQ(g_Results[2].Status, CTranslationResult::Ok);

	const CChatTranslationUsageSnapshot usage = CChatTranslator::getUsage();
	EXPECT_EQ(usage.Requests, 1u);
	EXPECT_NEAR(usage.Usd, 1.0, 1e-6);

	ChatTranslationMonthlyBudgetUsd.set(20.0f);
	ChatTranslationInputUsdPerMTok.set(0.10f);
	ChatTranslationOutputUsdPerMTok.set(0.50f);
}

TEST(ChatTranslator, ZeroBudgetMeansNoTranslation)
{
	CTranslatorScope scope;
	ChatTranslationMonthlyBudgetUsd.set(0.0f);
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "first line here", "en")));
	ASSERT_TRUE(scope.waitResults(1));
	EXPECT_EQ(g_Results[0].Reason, CTranslationResult::BudgetBlocked);
	EXPECT_EQ(scope.Fake.callCount(), 0u);
	ChatTranslationMonthlyBudgetUsd.set(20.0f);
}

//-----------------------------------------------
//	Trivial lines and the local language guess
//-----------------------------------------------

TEST(ChatTranslationFilter, CommonChatTokensAreTrivial)
{
	const std::vector<std::string> none;
	const char *trivial[] = { "gg", "GG!", "lol", "LMAO lol", "ty", "thx", "ok", "OK.", "k", "brb", "afk", "gn", "glhf", "o/", "\\o", "o7", "^^", "xd", "XD", ":)", ":(", ":D", ";)", "<3",
		"hi", "Hey", "yo", "gg wp", "(lol)", "lol!!!", "12345", "!!!", "...", "", "   ", "\xF0\x9F\x98\x80", "\xF0\x9F\x98\x80 \xF0\x9F\x91\x8D 42", "__TAG_0__", "__TAG_0__ lol", "__TAG_0__ __TAG_1__ gg" };
	for (size_t i = 0; i < sizeof(trivial) / sizeof(*trivial); ++i)
		EXPECT_TRUE(isTrivialChatLine(trivial[i], none)) << "'" << trivial[i] << "'";

	const char *real[] = { "gg ez", "hello there", "wts armor", "ty for the help", "o7 chief", "bonjour", "lol what", "x", "Привет", "__TAG_0__ cheap" };
	for (size_t i = 0; i < sizeof(real) / sizeof(*real); ++i)
		EXPECT_FALSE(isTrivialChatLine(real[i], none)) << "'" << real[i] << "'";
}

TEST(ChatTranslationFilter, KeepListWordsAreTrivialToo)
{
	std::vector<std::string> keep;
	keep.push_back("ryzom");
	keep.push_back("fyros");
	EXPECT_TRUE(isTrivialChatLine("Ryzom", keep));
	EXPECT_TRUE(isTrivialChatLine("Fyros, ryzom!", keep));
	EXPECT_TRUE(isTrivialChatLine("fyros lol", keep));
	EXPECT_FALSE(isTrivialChatLine("Fyros rocks", keep));
	EXPECT_FALSE(isTrivialChatLine("Ryzom", std::vector<std::string>()));
}

TEST(ChatTranslationFilter, BuiltInListIsOneModestPlace)
{
	const std::vector<std::string> &tokens = builtInTrivialChatTokens();
	EXPECT_LT(tokens.size(), 60u);
	EXPECT_NE(std::find(tokens.begin(), tokens.end(), "gg"), tokens.end());
	EXPECT_NE(std::find(tokens.begin(), tokens.end(), "o7"), tokens.end());
}

TEST(ChatTranslationDetect, ScriptDecides)
{
	EXPECT_EQ(detectChatLanguage("Привет всем, кто идет в Пирамиду?", ""), "ru");
	EXPECT_EQ(detectChatLanguage("продам броню", "en"), "ru");
	EXPECT_EQ(detectChatLanguage("こんにちは、みなさん", ""), "ja");
	EXPECT_EQ(detectChatLanguage("装備を売ります", ""), "ja");
	EXPECT_EQ(detectChatLanguage("ナイス", ""), "ja");
	EXPECT_EQ(detectChatLanguage("", ""), "");
	EXPECT_EQ(detectChatLanguage("12345 !!!", ""), "");
}

TEST(ChatTranslationDetect, LatinLanguagesByCommonWords)
{
	EXPECT_EQ(detectChatLanguage("Does anyone want to go to the Pyramid with me?", ""), "en");
	EXPECT_EQ(detectChatLanguage("Hello there, I need help with this", ""), "en");
	EXPECT_EQ(detectChatLanguage("Bonjour tout le monde, qui veut aller dans la pyramide ?", ""), "fr");
	EXPECT_EQ(detectChatLanguage("Je cherche un groupe pour les kitins", ""), "fr");
	EXPECT_EQ(detectChatLanguage("Hallo zusammen, wer hat Lust auf die Pyramide? Ich suche eine Gruppe", ""), "de");
	EXPECT_EQ(detectChatLanguage("Ich bin nicht sicher, aber das ist gut", ""), "de");
	EXPECT_EQ(detectChatLanguage("Hola a todos, busco un grupo para las pirámides", ""), "es");
	EXPECT_EQ(detectChatLanguage("¿Alguien quiere ir con nosotros?", ""), "es");
	// placeholders do not count
	EXPECT_EQ(detectChatLanguage("Je vends __TAG_0__ pour les gens", ""), "fr");
}

TEST(ChatTranslationDetect, DiacriticsAreDecisiveOnlyWhenSharp)
{
	EXPECT_EQ(detectChatLanguage("Straße", ""), "de");
	EXPECT_EQ(detectChatLanguage("mañana", ""), "es");
	// one accent on an otherwise unknown word is not enough
	EXPECT_EQ(detectChatLanguage("café", ""), "");
	EXPECT_EQ(detectChatLanguage("Zoraï", ""), "");
}

TEST(ChatTranslationDetect, UnsureStaysUnknown)
{
	EXPECT_EQ(detectChatLanguage("WTS armor 250k", ""), "");
	EXPECT_EQ(detectChatLanguage("hello", ""), "");
	EXPECT_EQ(detectChatLanguage("kitin", ""), "");
	EXPECT_EQ(detectChatLanguage("ok pyramide", ""), "");
	// a mix of languages with no clear lead
	EXPECT_EQ(detectChatLanguage("the le", ""), "");
}

TEST(ChatTranslationDetect, SenderLanguageOnlyBreaksTies)
{
	// one stopword of each: no lead, the hint alone decides nothing
	EXPECT_EQ(detectChatLanguage("the Zoraï le", "fr"), "");
	// a lead of one that the sender's language agrees with is enough
	EXPECT_EQ(detectChatLanguage("je cherche Zoraï the", "fr"), "fr");
	EXPECT_EQ(detectChatLanguage("je cherche Zoraï the", "en"), "");
	// the hint never overrides what the text says
	EXPECT_EQ(detectChatLanguage("Je cherche un groupe pour les kitins", "de"), "fr");
	// and never answers alone
	EXPECT_EQ(detectChatLanguage("WTS armor 250k", "fr"), "");
}

//-----------------------------------------------
//	Translator: trivial lines, local detection
//-----------------------------------------------

TEST(ChatTranslator, TrivialLineSendsNoRequestAndIsCounted)
{
	CTranslatorScope scope;
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "gg wp", "fr")));
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("alice", "lol", "fr")));
	ASSERT_TRUE(scope.waitResults(2));
	EXPECT_EQ(g_Results[0].Reason, CTranslationResult::Trivial);
	EXPECT_EQ(g_Results[1].Reason, CTranslationResult::Trivial);
	EXPECT_EQ(scope.Fake.callCount(), 0u);
	EXPECT_EQ(CChatTranslator::getStats().Trivial, 2u);
}

TEST(ChatTranslator, KeepWordLineIsTrivial)
{
	CTranslatorScope scope;
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "Karavan", "fr"))); // a built-in keep word
	ASSERT_TRUE(scope.waitResults(1));
	EXPECT_EQ(g_Results[0].Reason, CTranslationResult::Trivial);
	EXPECT_EQ(scope.Fake.callCount(), 0u);
}

TEST(ChatTranslator, LocalDetectionSkipsTheRequestWhenEveryTargetMatches)
{
	CTranslatorScope scope;
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "Does anyone want to go to the Pyramid with me?", "en")));
	ASSERT_TRUE(scope.waitResults(1));
	EXPECT_EQ(g_Results[0].Status, CTranslationResult::Skipped);
	EXPECT_EQ(g_Results[0].Reason, CTranslationResult::SameLanguage);
	EXPECT_EQ(g_Results[0].SourceLanguage, "en");
	EXPECT_EQ(scope.Fake.callCount(), 0u);
	EXPECT_EQ(CChatTranslator::getStats().DetectedLocal, 1u);
}

TEST(ChatTranslator, LocalDetectionDropsOnlyTheMatchingTargets)
{
	CTranslatorScope scope;
	scope.Fake.setSourceLanguage(""); // the model names no source: the local guess is used
	CTranslationJob job;
	job.SenderKey = "bob";
	job.Text = "Bonjour tout le monde, qui veut aller dans la pyramide ?";
	job.Targets.push_back(CTranslationTarget("fr", std::vector<TDataSetRow>(5)));
	job.Targets.push_back(CTranslationTarget("de", std::vector<TDataSetRow>(2)));
	job.Targets.push_back(CTranslationTarget("en", std::vector<TDataSetRow>(1)));
	ASSERT_TRUE(CChatTranslator::enqueue(job));
	ASSERT_TRUE(scope.waitResults(1));
	ASSERT_EQ(scope.Fake.lastTargets().size(), 2u); // fr never reaches the model
	EXPECT_EQ(scope.Fake.lastTargets()[0], "de");
	EXPECT_EQ(scope.Fake.lastTargets()[1], "en");
	ASSERT_EQ(g_Results[0].Status, CTranslationResult::Ok);
	EXPECT_EQ(g_Results[0].Deliveries.size(), 2u);
	EXPECT_EQ(g_Results[0].SourceLanguage, "fr");
}

TEST(ChatTranslator, TheModelsSourceBeatsTheLocalGuess)
{
	CTranslatorScope scope;
	scope.Fake.setSourceLanguage("es"); // the model says Spanish for a line that scores French
	CTranslationJob job;
	job.SenderKey = "bob";
	job.Text = "Je cherche un groupe pour les kitins";
	job.Targets.push_back(CTranslationTarget("en", std::vector<TDataSetRow>(1)));
	job.Targets.push_back(CTranslationTarget("es", std::vector<TDataSetRow>(1)));
	ASSERT_TRUE(CChatTranslator::enqueue(job));
	ASSERT_TRUE(scope.waitResults(1));
	EXPECT_EQ(g_Results[0].SourceLanguage, "es");
	ASSERT_EQ(g_Results[0].Deliveries.size(), 1u); // es is the model's source: skipped
	EXPECT_EQ(g_Results[0].Deliveries[0].TargetLang, "en");
}

//-----------------------------------------------
//	Micro-batching
//-----------------------------------------------

namespace /* anonymous */ {

void useBatching(CTranslatorScope &scope, uint32 windowMs, uint32 batchMax)
{
	ChatTranslationBatchWindowMs.set(windowMs);
	ChatTranslationBatchMax.set(batchMax);
	ChatTranslationWorkers.set(1);
	CChatTranslator::release();
	scope.Fake.setBatchSupport(true);
	CChatTranslator::setProviderForTest(&scope.Fake);
	g_Results.clear();
	ASSERT_TRUE(CChatTranslator::init());
	ChatTranslationMaxJobsPerSender.set(20);
}

} // anonymous namespace

TEST(ChatTranslator, BurstOfLinesGoesOutAsOneRequest)
{
	CTranslatorScope scope;
	useBatching(scope, 400, 8);
	for (int i = 0; i < 5; ++i)
		ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("s" + std::to_string(i), "line number " + std::to_string(i) + " for sale", "fr")));
	ASSERT_TRUE(scope.waitResults(5));
	EXPECT_EQ(scope.Fake.batchCount(), 1u);
	EXPECT_EQ(scope.Fake.lastBatchSize(), 5u);
	EXPECT_EQ(CChatTranslator::getStats().BatchRequests, 1u);
	EXPECT_EQ(CChatTranslator::getStats().ProviderCalls, 1u);
	for (size_t i = 0; i < g_Results.size(); ++i)
	{
		EXPECT_EQ(g_Results[i].Status, CTranslationResult::Ok);
		ASSERT_EQ(g_Results[i].Deliveries.size(), 1u);
	}
	// every line is answered by its own entry
	EXPECT_EQ(g_Results[2].Deliveries[0].Text, "translated: line number 2 for sale");
}

TEST(ChatTranslator, BatchIsCappedAtBatchMax)
{
	CTranslatorScope scope;
	useBatching(scope, 400, 3);
	for (int i = 0; i < 7; ++i)
		ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("s" + std::to_string(i), "line number " + std::to_string(i) + " for sale", "fr")));
	ASSERT_TRUE(scope.waitResults(7));
	EXPECT_EQ(scope.Fake.batchCount(), 2u); // 3 + 3, the last one goes alone
	EXPECT_EQ(scope.Fake.callCount(), 3u);
}

TEST(ChatTranslator, SingleLineStaysASingleRequest)
{
	CTranslatorScope scope;
	useBatching(scope, 100, 8);
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("bob", "just one line for sale", "fr")));
	ASSERT_TRUE(scope.waitResults(1));
	EXPECT_EQ(scope.Fake.batchCount(), 0u);
	EXPECT_EQ(scope.Fake.callCount(), 1u);
	EXPECT_EQ(g_Results[0].Status, CTranslationResult::Ok);
}

TEST(ChatTranslator, WindowZeroMeansNoBatching)
{
	CTranslatorScope scope;
	useBatching(scope, 0, 8);
	for (int i = 0; i < 3; ++i)
		ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("s" + std::to_string(i), "line number " + std::to_string(i) + " for sale", "fr")));
	ASSERT_TRUE(scope.waitResults(3));
	EXPECT_EQ(scope.Fake.batchCount(), 0u);
	EXPECT_EQ(scope.Fake.callCount(), 3u);
}

TEST(ChatTranslator, BatchedLinesStillCountAgainstThePlayerLimit)
{
	CTranslatorScope scope;
	useBatching(scope, 300, 8);
	ChatTranslationMaxLinesPerPlayerPerMinute.set(3);
	for (int i = 0; i < 3; ++i)
		EXPECT_TRUE(CChatTranslator::enqueue(CTranslationJob("alice", "line number " + std::to_string(i) + " for sale", "fr")));
	EXPECT_FALSE(CChatTranslator::enqueue(CTranslationJob("alice", "line number 9 for sale", "fr")));
	EXPECT_EQ(CChatTranslator::getStats().PlayerThrottled, 1u);
	ASSERT_TRUE(scope.waitResults(3));
}

TEST(ChatTranslator, BatchCostIsAccountedOncePerRequest)
{
	CTranslatorScope scope;
	useBatching(scope, 400, 8);
	scope.Fake.setUsage(500, 200);
	for (int i = 0; i < 4; ++i)
		ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("s" + std::to_string(i), "line number " + std::to_string(i) + " for sale", "fr")));
	ASSERT_TRUE(scope.waitResults(4));
	const CChatTranslationUsageSnapshot usage = CChatTranslator::getUsage();
	EXPECT_EQ(usage.Requests, 1u);
	EXPECT_EQ(usage.InputTokens, 500u);
	EXPECT_EQ(usage.OutputTokens, 200u);
}

TEST(ChatTranslator, BatchSkipsTrivialLinesBeforeTheRequest)
{
	CTranslatorScope scope;
	useBatching(scope, 400, 8);
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("a", "gg", "fr")));
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("b", "line number two for sale", "fr")));
	ASSERT_TRUE(CChatTranslator::enqueue(CTranslationJob("c", "line number three for sale", "fr")));
	ASSERT_TRUE(scope.waitResults(3));
	EXPECT_EQ(scope.Fake.lastBatchSize(), 2u); // the trivial line never joined the request
	EXPECT_EQ(g_Results[0].Reason, CTranslationResult::Trivial);
}

//-----------------------------------------------
//	Anthropic: prompt size and batched requests
//-----------------------------------------------

TEST(ChatTranslationAnthropic, SystemPromptIsShort)
{
	CAnthropicScope scope;
	CAnthropicProvider provider(&scope.Transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;
	provider.translate(CRequest("Hallo Welt", vec("en", "fr")));
	NLMISC::CJsonValue body;
	std::string parseError;
	ASSERT_TRUE(body.parse(scope.Transport.Body, parseError));
	const std::string system = body.get("system").getString();
	// about 100 tokens (chars / 4), the format is carried by the schema and not described
	EXPECT_LT(system.size() / 4, 130u) << system;
	EXPECT_GT(system.size() / 4, 60u);
	EXPECT_NE(system.find("__TAG_n__"), std::string::npos);
	EXPECT_NE(system.find("Ryzom"), std::string::npos); // the keep list
	EXPECT_EQ(system.find("JSON"), std::string::npos);
	printf("[ INFO ] single-line system prompt: %u chars, about %u tokens\n", (unsigned)system.size(), (unsigned)(system.size() / 4));
	provider.release();
}

TEST(ChatTranslationAnthropic, BatchRequestShapeAndAnswersMappedById)
{
	CAnthropicScope scope;
	scope.Transport.Response = anthropicAnswer(
	    "{\\\"lines\\\":[{\\\"id\\\":2,\\\"source\\\":\\\"fr\\\",\\\"translations\\\":{\\\"en\\\":\\\"Hello\\\"}},"
	    "{\\\"id\\\":1,\\\"source\\\":\\\"de\\\",\\\"translations\\\":{\\\"en\\\":\\\"Good day\\\",\\\"fr\\\":\\\"Bonjour\\\"}}]}",
	    "end_turn", 300, 90);
	CAnthropicProvider provider(&scope.Transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;
	EXPECT_TRUE(provider.capabilities().SupportsBatch);

	std::vector<CRequest> requests;
	requests.push_back(CRequest("Guten Tag", vec("en", "fr")));
	requests.push_back(CRequest("Bonjour", vec("en")));
	CBatchResult result;
	provider.translateBatch(requests, result);
	EXPECT_EQ(scope.Transport.Calls, 1);
	ASSERT_EQ(result.Lines.size(), 2u);
	EXPECT_EQ(result.Request.Status, CResult::Ok);
	EXPECT_TRUE(result.Request.Charged);
	EXPECT_EQ(result.Request.InputTokens, 300u);
	EXPECT_EQ(result.Request.OutputTokens, 90u);
	EXPECT_EQ(result.Lines[0].Status, CResult::Ok);
	EXPECT_EQ(result.Lines[0].SourceLanguage, "de");
	EXPECT_EQ(result.Lines[0].Translations["fr"], "Bonjour");
	EXPECT_EQ(result.Lines[1].SourceLanguage, "fr");
	EXPECT_EQ(result.Lines[1].Translations["en"], "Hello");

	NLMISC::CJsonValue body;
	std::string parseError;
	ASSERT_TRUE(body.parse(scope.Transport.Body, parseError));
	EXPECT_FALSE(body.has("temperature"));
	// the user content is a JSON array of {id,text,targets}
	NLMISC::CJsonValue content;
	ASSERT_TRUE(content.parse(body.get("messages").at(0).get("content").getString(), parseError)) << parseError;
	ASSERT_TRUE(content.isArray());
	ASSERT_EQ(content.size(), 2u);
	EXPECT_EQ(content.at(0).get("id").getInt(), 1);
	EXPECT_EQ(content.at(0).get("text").getString(), "Guten Tag");
	EXPECT_EQ(content.at(0).get("targets").size(), 2u);
	EXPECT_EQ(content.at(1).get("id").getInt(), 2);
	// the schema returns lines[] with id, source and translations
	const NLMISC::CJsonValue &schema = body.get("output_config").get("format").get("schema");
	const NLMISC::CJsonValue &item = schema.get("properties").get("lines").get("items");
	EXPECT_TRUE(item.get("properties").has("id"));
	EXPECT_TRUE(item.get("properties").get("translations").get("properties").has("en"));
	EXPECT_TRUE(item.get("properties").get("translations").get("properties").has("fr"));
	EXPECT_FALSE(item.get("properties").get("translations").get("properties").has("de"));
	EXPECT_NE(body.get("system").getString().find("id"), std::string::npos);
	provider.release();
}

TEST(ChatTranslationAnthropic, BatchMissingOrInvalidLineStaysUntranslated)
{
	CAnthropicScope scope;
	scope.Transport.Response = anthropicAnswer(
	    "{\\\"lines\\\":[{\\\"id\\\":1,\\\"source\\\":\\\"de\\\",\\\"translations\\\":{\\\"en\\\":\\\"Hi\\\"}},"
	    "{\\\"id\\\":7,\\\"source\\\":\\\"de\\\",\\\"translations\\\":{\\\"en\\\":\\\"stray\\\"}},"
	    "{\\\"id\\\":3,\\\"source\\\":\\\"de\\\",\\\"translations\\\":{\\\"en\\\":5}}]}");
	CAnthropicProvider provider(&scope.Transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;
	std::vector<CRequest> requests;
	requests.push_back(CRequest("Hallo", vec("en")));
	requests.push_back(CRequest("Tschuess", vec("en")));
	requests.push_back(CRequest("Danke", vec("en")));
	CBatchResult result;
	provider.translateBatch(requests, result);
	EXPECT_EQ(result.Lines[0].Status, CResult::Ok);
	EXPECT_EQ(result.Lines[1].Status, CResult::Skipped); // missing
	EXPECT_EQ(result.Lines[1].Reason, CResult::Unparsed);
	EXPECT_EQ(result.Lines[2].Status, CResult::Skipped); // invalid
	EXPECT_TRUE(result.Lines[2].Translations.empty());
	provider.release();
}

TEST(ChatTranslationAnthropic, BatchRefusalAndFailureCoverEveryLine)
{
	CAnthropicScope scope;
	CAnthropicProvider provider(&scope.Transport);
	std::string error;
	ASSERT_TRUE(provider.init(error)) << error;
	std::vector<CRequest> requests;
	requests.push_back(CRequest("Hallo", vec("en")));
	requests.push_back(CRequest("Danke", vec("en")));

	scope.Transport.Response = anthropicAnswer("{}", "refusal", 80, 2);
	CBatchResult result;
	provider.translateBatch(requests, result);
	EXPECT_EQ(result.Request.Reason, CResult::Refused);
	EXPECT_TRUE(result.Request.Charged);
	for (size_t i = 0; i < result.Lines.size(); ++i)
		EXPECT_EQ(result.Lines[i].Reason, CResult::Refused);

	scope.Transport.Response = "HTTP/1.1 529 \r\nretry-after: 9\r\n\r\n{}";
	provider.translateBatch(requests, result);
	EXPECT_EQ(result.Request.Status, CResult::Failed);
	EXPECT_EQ(result.Request.RetryAfterSec, 9u);
	EXPECT_EQ(result.Lines[1].Status, CResult::Failed);
	provider.release();
}

TEST(ChatTranslationAnthropic, BatchParserIgnoresRepeatedAndUnknownIds)
{
	std::vector<CRequest> requests;
	requests.push_back(CRequest("a", vec("en")));
	requests.push_back(CRequest("b", vec("en")));
	std::vector<CResult> lines;
	parseBatchContent(R"({"lines":[{"id":1,"source":"de","translations":{"en":"first"}},{"id":1,"source":"de","translations":{"en":"again"}},{"id":0,"source":"de","translations":{"en":"zero"}}]})", requests, lines);
	ASSERT_EQ(lines.size(), 2u);
	EXPECT_EQ(lines[0].Translations["en"], "first");
	EXPECT_EQ(lines[1].Status, CResult::Skipped);

	parseBatchContent("not json", requests, lines);
	EXPECT_EQ(lines[0].Status, CResult::Skipped);
	EXPECT_EQ(lines[1].Reason, CResult::Unparsed);
}

//-----------------------------------------------
// Hold and deliver once
//-----------------------------------------------

namespace {

TDataSetRow rowOf(uint32 n)
{
	return TDataSetRow::createFromRawIndex(n);
}

CHoldCandidate readerOf(uint32 n, const std::string &target, bool enabled = true)
{
	CHoldCandidate c;
	c.Row = rowOf(n);
	c.Enabled = enabled;
	c.Target = target;
	return c;
}

std::vector<TDataSetRow> rowsOf(uint32 a, uint32 b = 0, uint32 c = 0)
{
	std::vector<TDataSetRow> v;
	v.push_back(rowOf(a));
	if (b)
		v.push_back(rowOf(b));
	if (c)
		v.push_back(rowOf(c));
	return v;
}

CTranslationResult okResult(const std::string &source, const std::string &lang, const std::string &text)
{
	CTranslationResult r;
	r.Status = CTranslationResult::Ok;
	r.SourceLanguage = source;
	CTranslationDelivery d;
	d.TargetLang = lang;
	d.Text = text;
	r.Deliveries.push_back(d);
	return r;
}

CTranslationResult skippedResult(CTranslationResult::TReason reason)
{
	CTranslationResult r;
	r.Status = CTranslationResult::Skipped;
	r.Reason = reason;
	return r;
}

/// Every receiver of every send, so a test can check "once and only once"
std::vector<uint32> allReceivers(const CHeldRelease &rel)
{
	std::vector<uint32> out;
	for (size_t i = 0; i < rel.Sends.size(); ++i)
		for (size_t j = 0; j < rel.Sends[i].Receivers.size(); ++j)
			out.push_back(rel.Sends[i].Receivers[j].getIndex());
	std::sort(out.begin(), out.end());
	return out;
}

const char *s_French = "bonjour tout le monde, comment allez-vous aujourd'hui";
const char *s_English = "hello everyone, how are you doing today";

} // namespace

TEST(ChatTranslationHold, TrivialLineHoldsNobody)
{
	std::vector<CHoldCandidate> readers;
	readers.push_back(readerOf(1, "en"));
	std::string detected;
	EXPECT_TRUE(chooseHeldReaders("gg", "fr", readers, detected).empty());
	EXPECT_TRUE(chooseHeldReaders("lol!!", "fr", readers, detected).empty());
	EXPECT_TRUE(chooseHeldReaders("12345", "fr", readers, detected).empty());
}

TEST(ChatTranslationHold, ConfidentSameLanguageIsNotHeld)
{
	std::vector<CHoldCandidate> readers;
	readers.push_back(readerOf(1, "en"));
	readers.push_back(readerOf(2, "fr"));
	std::string detected;
	std::vector<TDataSetRow> held = chooseHeldReaders(s_English, "en", readers, detected);
	EXPECT_EQ(detected, "en");
	ASSERT_EQ(held.size(), 1u);
	EXPECT_EQ(held[0].getIndex(), rowOf(2).getIndex());
}

TEST(ChatTranslationHold, UnknownSourceIsHeld)
{
	std::vector<CHoldCandidate> readers;
	readers.push_back(readerOf(1, "en"));
	readers.push_back(readerOf(2, "fr"));
	std::string detected;
	std::vector<TDataSetRow> held = chooseHeldReaders("zorbleflax quimbo", "de", readers, detected);
	EXPECT_TRUE(detected.empty());
	EXPECT_EQ(held.size(), 2u);
}

TEST(ChatTranslationHold, DisabledOrUnsupportedReaderIsNotHeld)
{
	std::vector<CHoldCandidate> readers;
	readers.push_back(readerOf(1, "en", false));
	readers.push_back(readerOf(2, "xx"));
	readers.push_back(readerOf(3, "en"));
	std::string detected;
	std::vector<TDataSetRow> held = chooseHeldReaders(s_French, "fr", readers, detected);
	ASSERT_EQ(held.size(), 1u);
	EXPECT_EQ(held[0].getIndex(), rowOf(3).getIndex());
}

TEST(ChatTranslationHold, OptedOutSourceIsNotHeld)
{
	CHoldCandidate opted = readerOf(1, "en");
	opted.OptOut.push_back("fr");
	std::vector<CHoldCandidate> readers;
	readers.push_back(opted);
	readers.push_back(readerOf(2, "en"));
	std::string detected;
	std::vector<TDataSetRow> held = chooseHeldReaders(s_French, "fr", readers, detected);
	ASSERT_EQ(held.size(), 1u);
	EXPECT_EQ(held[0].getIndex(), rowOf(2).getIndex());
}

TEST(ChatTranslationHold, SingleReceiverTellIsReleasedWithTellMode)
{
	CChatHoldTable table;
	std::vector<CTranslationTarget> targets;
	targets.push_back(CTranslationTarget("en", rowsOf(4)));
	ucstring original;
	original.fromUtf8("salut");
	const uint64 id = table.add(rowOf(9), (uint8)CChatGroup::tell, NLMISC::CEntityId::Unknown, "Zed", original, targets, 1000);
	EXPECT_EQ(table.size(), 1u);
	CHeldRelease rel;
	ASSERT_TRUE(table.resolve(id, okResult("de", "en", "hi"), rel));
	EXPECT_EQ(table.size(), 0u);
	EXPECT_EQ(rel.Mode, (uint8)CChatGroup::tell);
	ASSERT_EQ(rel.Sends.size(), 1u);
	EXPECT_EQ(rel.Sends[0].Content.toUtf8(), "[de] hi");
	EXPECT_EQ(allReceivers(rel), (std::vector<uint32>{4}));
	// a late second answer is ignored: the tell is delivered once
	CHeldRelease again;
	EXPECT_FALSE(table.resolve(id, okResult("de", "en", "hi"), again));
}

TEST(ChatTranslationHold, ExpiredTellReleasesTheOriginalWithTellMode)
{
	CChatHoldTable table;
	std::vector<CTranslationTarget> targets;
	targets.push_back(CTranslationTarget("en", rowsOf(4)));
	ucstring original;
	original.fromUtf8("salut");
	table.add(rowOf(9), (uint8)CChatGroup::tell, NLMISC::CEntityId::Unknown, "Zed", original, targets, 1000);
	std::vector<CHeldRelease> releases;
	table.expire(100000, 8000, releases);
	ASSERT_EQ(releases.size(), 1u);
	EXPECT_EQ(releases[0].Mode, (uint8)CChatGroup::tell);
	ASSERT_EQ(releases[0].Sends.size(), 1u);
	EXPECT_FALSE(releases[0].Sends[0].Translated);
	EXPECT_EQ(releases[0].Sends[0].Content.toUtf8(), "salut");
}

TEST(ChatTranslationHold, TranslationIsDeliveredOnceWithSourcePrefix)
{
	CChatHoldTable table;
	std::vector<CTranslationTarget> targets;
	targets.push_back(CTranslationTarget("en", rowsOf(1, 2)));
	ucstring original;
	original.fromUtf8("bonjour");
	const uint64 id = table.add(rowOf(9), 3, NLMISC::CEntityId::Unknown, "Zed", original, targets, 1000);
	EXPECT_NE(id, 0u);
	EXPECT_EQ(table.size(), 1u);

	CHeldRelease rel;
	ASSERT_TRUE(table.resolve(id, okResult("fr", "en", "hello"), rel));
	ASSERT_EQ(rel.Sends.size(), 1u);
	EXPECT_TRUE(rel.Sends[0].Translated);
	EXPECT_EQ(rel.Sends[0].Content.toUtf8(), "[fr] hello");
	EXPECT_EQ(rel.Sends[0].TranslatedUtf8, "hello");
	EXPECT_EQ(rel.Sends[0].SourceLang, "fr");
	EXPECT_EQ(rel.Sender.getIndex(), rowOf(9).getIndex());
	EXPECT_EQ(rel.Mode, 3);
	EXPECT_EQ(rel.SenderName, "Zed");
	EXPECT_EQ(allReceivers(rel), (std::vector<uint32>{1, 2}));
	EXPECT_EQ(table.size(), 0u);

	// a second answer for the same line finds nothing: nobody gets it twice
	CHeldRelease again;
	EXPECT_FALSE(table.resolve(id, okResult("fr", "en", "hello"), again));
}

TEST(ChatTranslationHold, TargetWithoutTranslationGetsTheOriginal)
{
	CChatHoldTable table;
	std::vector<CTranslationTarget> targets;
	targets.push_back(CTranslationTarget("en", rowsOf(1)));
	targets.push_back(CTranslationTarget("de", rowsOf(2, 3)));
	ucstring original;
	original.fromUtf8("bonjour");
	const uint64 id = table.add(rowOf(9), 0, NLMISC::CEntityId::Unknown, "Zed", original, targets, 0);

	CHeldRelease rel;
	ASSERT_TRUE(table.resolve(id, okResult("fr", "en", "hello"), rel));
	ASSERT_EQ(rel.Sends.size(), 2u);
	EXPECT_TRUE(rel.Sends[0].Translated);
	EXPECT_EQ(rel.Sends[0].Receivers.size(), 1u);
	EXPECT_FALSE(rel.Sends[1].Translated);
	EXPECT_EQ(rel.Sends[1].Content.toUtf8(), "bonjour");
	EXPECT_EQ(rel.Sends[1].Receivers.size(), 2u);
	EXPECT_EQ(allReceivers(rel), (std::vector<uint32>{1, 2, 3}));
}

TEST(ChatTranslationHold, EveryFailureReleasesTheOriginalToEveryone)
{
	const CTranslationResult::TReason reasons[] = {
		CTranslationResult::Disabled, CTranslationResult::Guarded, CTranslationResult::Trivial, CTranslationResult::Throttled, CTranslationResult::Stale,
		CTranslationResult::BreakerOpen, CTranslationResult::Unsupported, CTranslationResult::Unparsed, CTranslationResult::Empty, CTranslationResult::TooLong,
		CTranslationResult::SameLanguage, CTranslationResult::BudgetBlocked, CTranslationResult::Refused
	};
	for (size_t i = 0; i < sizeof(reasons) / sizeof(reasons[0]); ++i)
	{
		CChatHoldTable table;
		std::vector<CTranslationTarget> targets;
		targets.push_back(CTranslationTarget("en", rowsOf(1, 2)));
		targets.push_back(CTranslationTarget("es", rowsOf(3)));
		ucstring original;
		original.fromUtf8("bonjour");
		const uint64 id = table.add(rowOf(9), 0, NLMISC::CEntityId::Unknown, "Zed", original, targets, 0);
		CHeldRelease rel;
		ASSERT_TRUE(table.resolve(id, skippedResult(reasons[i]), rel)) << "reason " << (int)reasons[i];
		ASSERT_EQ(rel.Sends.size(), 1u);
		EXPECT_FALSE(rel.Sends[0].Translated);
		EXPECT_EQ(rel.Sends[0].Content.toUtf8(), "bonjour");
		EXPECT_EQ(allReceivers(rel), (std::vector<uint32>{1, 2, 3}));
	}

	// a failed provider call too
	CChatHoldTable table;
	std::vector<CTranslationTarget> targets;
	targets.push_back(CTranslationTarget("en", rowsOf(1)));
	const uint64 id = table.add(rowOf(9), 0, NLMISC::CEntityId::Unknown, "Zed", ucstring("x"), targets, 0);
	CTranslationResult failed;
	failed.Status = CTranslationResult::Failed;
	failed.Reason = CTranslationResult::ProviderFailed;
	CHeldRelease rel;
	ASSERT_TRUE(table.resolve(id, failed, rel));
	ASSERT_EQ(rel.Sends.size(), 1u);
	EXPECT_FALSE(rel.Sends[0].Translated);
}

TEST(ChatTranslationHold, ReceiverNamedTwiceGetsTheLineOnce)
{
	CChatHoldTable table;
	std::vector<CTranslationTarget> targets;
	targets.push_back(CTranslationTarget("en", rowsOf(1, 2, 1)));
	targets.push_back(CTranslationTarget("de", rowsOf(2, 3)));
	const uint64 id = table.add(rowOf(9), 0, NLMISC::CEntityId::Unknown, "Zed", ucstring("x"), targets, 0);
	CHeldRelease rel;
	ASSERT_TRUE(table.resolve(id, okResult("fr", "en", "hello"), rel));
	EXPECT_EQ(allReceivers(rel), (std::vector<uint32>{1, 2, 3}));
}

TEST(ChatTranslationHold, ExpiredLineGoesOutAsOriginalAndLateResultIsIgnored)
{
	CChatHoldTable table;
	std::vector<CTranslationTarget> targets;
	targets.push_back(CTranslationTarget("en", rowsOf(1, 2)));
	ucstring original;
	original.fromUtf8("bonjour");
	const uint64 old = table.add(rowOf(9), 0, NLMISC::CEntityId::Unknown, "Zed", original, targets, 1000);
	const uint64 fresh = table.add(rowOf(9), 0, NLMISC::CEntityId::Unknown, "Zed", original, targets, 7000);

	std::vector<CHeldRelease> releases;
	table.expire(8000, 8000, releases); // nothing is 8 s old yet
	EXPECT_TRUE(releases.empty());
	table.expire(9000, 8000, releases);
	ASSERT_EQ(releases.size(), 1u);
	ASSERT_EQ(releases[0].Sends.size(), 1u);
	EXPECT_FALSE(releases[0].Sends[0].Translated);
	EXPECT_EQ(releases[0].Sends[0].Content.toUtf8(), "bonjour");
	EXPECT_EQ(allReceivers(releases[0]), (std::vector<uint32>{1, 2}));
	EXPECT_EQ(table.size(), 1u);

	// the late answer of the dropped line is ignored, the fresh one still resolves
	CHeldRelease late;
	EXPECT_FALSE(table.resolve(old, okResult("fr", "en", "hello"), late));
	EXPECT_TRUE(table.resolve(fresh, okResult("fr", "en", "hello"), late));

	// expiring twice releases nothing more
	releases.clear();
	table.expire(99999, 8000, releases);
	EXPECT_TRUE(releases.empty());
}

TEST(ChatTranslationHold, RefusedEnqueueLeavesNothingHeld)
{
	CChatHoldTable table;
	std::vector<CTranslationTarget> targets;
	targets.push_back(CTranslationTarget("en", rowsOf(1)));
	const uint64 id = table.add(rowOf(9), 0, NLMISC::CEntityId::Unknown, "Zed", ucstring("x"), targets, 0);
	table.discard(id);
	EXPECT_EQ(table.size(), 0u);
	std::vector<CHeldRelease> releases;
	table.expire(1000000, 0, releases);
	EXPECT_TRUE(releases.empty());
	CHeldRelease rel;
	EXPECT_FALSE(table.resolve(id, okResult("fr", "en", "hello"), rel));
}

TEST(ChatTranslationHold, UnknownJobIdIsIgnored)
{
	CChatHoldTable table;
	CHeldRelease rel;
	EXPECT_FALSE(table.resolve(0, okResult("fr", "en", "hello"), rel));
	EXPECT_FALSE(table.resolve(12345, okResult("fr", "en", "hello"), rel));
}

TEST(ChatTranslationHold, JobIdTravelsThroughTheTranslator)
{
	CTranslatorScope scope;
	CTranslationJob job("someone", "Hallo Welt", "en");
	job.JobId = 77;
	ASSERT_TRUE(CChatTranslator::enqueue(job));
	ASSERT_TRUE(scope.waitResults(1));
	EXPECT_EQ(g_Results[0].JobId, 77u);
}
