#pragma once
#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>
#include <string>
#include <vector>

namespace ai {
enum class Provider { OpenAI, Anthropic, Gemini, Custom };
struct Config { Provider provider; std::string key, model, url; };

char const* name(Provider p);
Config load();                       // current provider with its key/model/url
void setProvider(Provider p);
void save(Config const& c);          // key is stored DPAPI-encrypted

geode::utils::web::WebRequest request(Config const& c);
std::string generateUrl(Config const& c);
std::string modelsUrl(Config const& c);
matjson::Value body(Config const& c, std::string const& system, std::string const& user, bool structured);
geode::Result<std::string> extractText(Config const& c, matjson::Value const& response);
std::vector<std::string> modelList(Config const& c, matjson::Value const& response);
std::string errorText(geode::utils::web::WebResponse const& r, std::string const& key);
}
