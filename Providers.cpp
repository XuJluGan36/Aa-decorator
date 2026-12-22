#include "Providers.hpp"
#include <windows.h>
#include <wincrypt.h>

using namespace geode::prelude;

namespace ai {
namespace {
std::string protect(std::string const& s) {
    if (s.empty()) return "";
    DATA_BLOB in{ (DWORD)s.size(), (BYTE*)s.data() }, out{};
    if (!CryptProtectData(&in, nullptr, nullptr, nullptr, nullptr, 0, &out)) return "";
    std::string hex;
    for (DWORD i = 0; i < out.cbData; ++i) hex += fmt::format("{:02x}", out.pbData[i]);
    LocalFree(out.pbData);
    return hex;
}
std::string unprotect(std::string const& hex) {
    std::vector<BYTE> bytes;
    auto nib = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    for (size_t i = 0; i + 1 < hex.size(); i += 2) bytes.push_back((BYTE)(nib(hex[i]) * 16 + nib(hex[i + 1])));
    if (bytes.empty()) return "";
    DATA_BLOB in{ (DWORD)bytes.size(), bytes.data() }, out{};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, 0, &out)) return "";
    std::string s((char*)out.pbData, out.cbData);
    LocalFree(out.pbData);
    return s;
}
std::string slot(Provider p, char const* field) { return fmt::format("{}-{}", name(p), field); }
std::string defaultUrl(Provider p) {
    switch (p) {
        case Provider::OpenAI: return "https://api.openai.com/v1";
        case Provider::Anthropic: return "https://api.anthropic.com/v1";
        case Provider::Gemini: return "https://generativelanguage.googleapis.com/v1beta";
        default: return "";
    }
}
// Only the Custom provider honours a user URL, so a vendor key can't be sent elsewhere.
std::string base(Config const& c) {
    auto u = c.provider == Provider::Custom ? c.url : defaultUrl(c.provider);
    while (!u.empty() && u.back() == '/') u.pop_back();
    return u;
}
matjson::Value schema() {
    auto item = matjson::parse(R"({"type":"object","additionalProperties":false,
      "required":["id","x","y","rot","scale","flipX","flipY","color","layer","z","nx","dx","ny","dy"],
      "properties":{"id":{"type":"integer"},"x":{"type":"number"},"y":{"type":"number"},"rot":{"type":"number"},
      "scale":{"type":"number"},"flipX":{"type":"boolean"},"flipY":{"type":"boolean"},"color":{"type":"integer"},
      "layer":{"type":"integer"},"z":{"type":"integer"},"nx":{"type":"integer"},"dx":{"type":"number"},
      "ny":{"type":"integer"},"dy":{"type":"number"}}})").unwrap();
    auto root = matjson::parse(R"({"type":"object","additionalProperties":false,"required":["palette","ops"],
      "properties":{"palette":{"type":"array","items":{"type":"string"}},"ops":{"type":"array"}}})").unwrap();
    root["properties"]["ops"]["items"] = item;
    return root;
}
matjson::Value message(std::string const& role, std::string const& text) {
    return matjson::makeObject({ { "role", role }, { "content", text } });
}
}

char const* name(Provider p) {
    static char const* names[] = { "OpenAI", "Claude", "Gemini", "Custom" };
    return names[(int)p];
}
void setProvider(Provider p) { Mod::get()->setSavedValue<int>("provider", (int)p); }
Config load() {
    auto mod = Mod::get();
    auto p = (Provider)std::clamp(mod->getSavedValue<int>("provider", 0), 0, 3);
    return { p, unprotect(mod->getSavedValue<std::string>(slot(p, "key"))),
        mod->getSavedValue<std::string>(slot(p, "model")), mod->getSavedValue<std::string>(slot(p, "url")) };
}
void save(Config const& c) {
    auto mod = Mod::get();
    mod->setSavedValue<std::string>(slot(c.provider, "key"), protect(c.key));
    mod->setSavedValue<std::string>(slot(c.provider, "model"), c.model);
    mod->setSavedValue<std::string>(slot(c.provider, "url"), c.url);
}

web::WebRequest request(Config const& c) {
    auto r = web::WebRequest();
    r.timeout(std::chrono::seconds(Mod::get()->getSettingValue<int64_t>("timeout")));
    r.header("Content-Type", "application/json");
    switch (c.provider) {
        case Provider::Anthropic:
            r.header("x-api-key", c.key);
            r.header("anthropic-version", "2023-06-01");
            break;
        case Provider::Gemini: r.header("x-goog-api-key", c.key); break;
        default: if (!c.key.empty()) r.header("Authorization", "Bearer " + c.key);
    }
    return r;
}
std::string generateUrl(Config const& c) {
    switch (c.provider) {
        case Provider::OpenAI: return base(c) + "/responses";
        case Provider::Anthropic: return base(c) + "/messages";
        case Provider::Gemini: return base(c) + "/models/" + c.model + ":generateContent";
        default: return base(c) + "/chat/completions";
    }
}
std::string modelsUrl(Config const& c) { return base(c) + "/models"; }

matjson::Value body(Config const& c, std::string const& system, std::string const& user, bool structured) {
    auto j = matjson::Value::object();
    auto messages = matjson::Value::array();
    if (c.provider == Provider::Gemini) {
        auto part = [](std::string const& t) {
            auto parts = matjson::Value::array();
            parts.push(matjson::makeObject({ { "text", t } }));
            return matjson::makeObject({ { "parts", parts } });
        };
        auto contents = matjson::Value::array();
        contents.push(part(user));
        j["systemInstruction"] = part(system);
        j["contents"] = contents;
        if (structured) j["generationConfig"] = matjson::makeObject({ { "responseMimeType", "application/json" } });
        return j;
    }
    j["model"] = c.model;
    messages.push(message("user", user));
    if (c.provider == Provider::OpenAI) {
        j["instructions"] = system;
        j["input"] = messages;
        if (structured) j["text"] = matjson::makeObject({ { "format", matjson::makeObject({
            { "type", "json_schema" }, { "name", "decoration" }, { "strict", true }, { "schema", schema() } }) } });
    }
    else if (c.provider == Provider::Anthropic) {
        j["max_tokens"] = 16000;
        j["system"] = system;
        j["messages"] = messages;
        if (structured) j["output_config"] = matjson::makeObject({ { "format", matjson::makeObject({
            { "type", "json_schema" }, { "schema", schema() } }) } });
    }
    else {
        auto all = matjson::Value::array();
        all.push(message("system", system));
        all.push(message("user", user));
        j["messages"] = all;
    }
    return j;
}

Result<std::string> extractText(Config const& c, matjson::Value const& r) {
    std::string out;
    auto add = [&](matjson::Value const& v) { out += v.asString().unwrapOr(""); };
    if (c.provider == Provider::OpenAI) {
        for (auto const& o : r["output"])
            for (auto const& part : o["content"])
                if (part["type"].asString().unwrapOr("") == "output_text") add(part["text"]);
    }
    else if (c.provider == Provider::Anthropic) {
        if (r["stop_reason"].asString().unwrapOr("") == "max_tokens") return Err("Answer was cut off. Select a smaller area.");
        for (auto const& part : r["content"])
            if (part["type"].asString().unwrapOr("") == "text") add(part["text"]);
    }
    else if (c.provider == Provider::Gemini) {
        for (auto const& cand : r["candidates"]) {
            for (auto const& part : cand["content"]["parts"]) add(part["text"]);
            break;
        }
    }
    else {
        for (auto const& choice : r["choices"]) { add(choice["message"]["content"]); break; }
    }
    if (out.empty()) return Err("The model returned no text (refusal or unexpected format).");
    return Ok(out);
}

std::vector<std::string> modelList(Config const& c, matjson::Value const& r) {
    std::vector<std::string> out;
    bool gemini = c.provider == Provider::Gemini;
    for (auto const& m : r[gemini ? "models" : "data"]) {
        auto id = m[gemini ? "name" : "id"].asString().unwrapOr("");
        if (id.starts_with("models/")) id = id.substr(7);
        if (!id.empty()) out.push_back(id);
    }
    return out;
}

std::string errorText(web::WebResponse const& r, std::string const& key) {
    if (r.code() <= 0) return "No connection or request timed out.";
    auto msg = r.string().unwrapOr("");
    if (auto j = r.json(); j.isOk()) msg = j.unwrap()["error"]["message"].asString().unwrapOr(msg);
    for (size_t at; !key.empty() && (at = msg.find(key)) != std::string::npos;) msg.replace(at, key.size(), "***");
    return fmt::format("HTTP {}: {}", r.code(), msg.substr(0, 200));
}
}
