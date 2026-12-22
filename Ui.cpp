#include "Ui.hpp"
#include "Editor.hpp"
#include "Providers.hpp"
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/general.hpp>

using namespace geode::prelude;

namespace {
char const* STYLES[] = { "Auto", "Modern glow", "Red-black hell", "Space", "Nine Circles", "Minimal" };
char const* INTENSITY[] = { "Low", "Medium", "High" };

class Base : public geode::Popup {
protected:
    CCMenuItemSpriteExtra* button(std::string const& text, float x, float y, Function<void()> fn) {
        auto spr = ButtonSprite::create(text.c_str());
        spr->setScale(.6f);
        auto item = CCMenuItemExt::createSpriteExtra(spr, [fn = std::move(fn)](auto) mutable { fn(); });
        item->setPosition({ x, y });
        m_buttonMenu->addChild(item);
        return item;
    }
    static void relabel(CCMenuItemSpriteExtra* b, std::string const& text) {
        static_cast<ButtonSprite*>(b->getNormalImage())->setString(text.c_str());
    }
    TextInput* input(char const* hint, float width, float x, float y, std::string const& value) {
        auto in = TextInput::create(width, hint, "chatFont.fnt");
        in->setCommonFilter(CommonFilter::Text);
        in->setMaxCharCount(600);
        in->setString(value);
        in->setPosition({ x, y });
        m_mainLayer->addChild(in);
        return in;
    }
    CCLabelBMFont* status(float y) {
        auto l = CCLabelBMFont::create("", "bigFont.fnt");
        l->setPosition({ m_size.width / 2, y });
        m_mainLayer->addChild(l);
        return l;
    }
    static void say(CCLabelBMFont* l, std::string const& text) {
        l->setString(text.c_str());
        l->limitLabelWidth(330.f, .4f, .15f);
    }
};

class Settings : public Base {
    ai::Config m_cfg;
    TextInput *m_key, *m_model, *m_url;
    CCLabelBMFont* m_status;
    CCMenuItemSpriteExtra* m_provider;
    async::TaskHolder<web::WebResponse> m_task;
    std::vector<std::string> m_models;
    size_t m_next = 0;

    void store() {
        m_cfg.key = m_key->getString();
        m_cfg.model = m_model->getString();
        m_cfg.url = m_url->getString();
        ai::save(m_cfg);
    }
    void reload() {
        m_cfg = ai::load();
        m_key->setString(m_cfg.key);
        m_model->setString(m_cfg.model);
        m_url->setString(m_cfg.url);
        relabel(m_provider, ai::name(m_cfg.provider));
        m_models.clear();
        m_task.cancel();
        say(m_status, "");
    }
    void test() {
        store();
        say(m_status, "Connecting...");
        m_task.spawn(ai::request(m_cfg).get(ai::modelsUrl(m_cfg)), [this](web::WebResponse r) {
            if (!r.ok()) return say(m_status, ai::errorText(r, m_cfg.key));
            auto j = r.json();
            if (j.isErr()) return say(m_status, "Server did not return JSON.");
            m_models = ai::modelList(m_cfg, j.unwrap());
            say(m_status, fmt::format("Connected. {} models, press Next model.", m_models.size()));
        });
    }
    bool init() {
        if (!Popup::init(380.f, 270.f)) return false;
        this->setTitle("AI provider");
        m_provider = this->button("Provider", 190, 222, [this] {
            store();
            ai::setProvider((ai::Provider)(((int)m_cfg.provider + 1) % 4));
            reload();
        });
        m_key = input("API key", 300, 190, 188, "");
        m_key->setPasswordMode(true);
        m_model = input("Model ID", 300, 190, 152, "");
        m_url = input("Base URL (Custom only)", 300, 190, 116, "");
        this->button("Paste key", 70, 80, [this] { m_key->setString(clipboard::read()); });
        this->button("Test", 160, 80, [this] { test(); });
        this->button("Next model", 270, 80, [this] {
            if (m_models.empty()) return say(m_status, "Press Test first.");
            m_model->setString(m_models[m_next++ % m_models.size()]);
        });
        this->button("Limits", 120, 46, [] { openSettingsPopup(Mod::get()); });
        this->button("Save", 260, 46, [this] { store(); say(m_status, "Saved."); });
        m_status = status(18);
        reload();
        return true;
    }
public:
    static Settings* create() {
        auto p = new Settings;
        if (p->init()) { p->autorelease(); return p; }
        delete p;
        return nullptr;
    }
};

class Main : public Base {
    TextInput *m_prompt, *m_colors[3];
    CCLabelBMFont* m_status;
    CCMenuItemSpriteExtra *m_style, *m_intensity, *m_generate;
    async::TaskHolder<web::WebResponse> m_task;
    int m_styleIx = 0, m_level = 1;

    void send(std::shared_ptr<deco::Job> job, ai::Config cfg, bool structured) {
        auto req = ai::request(cfg);
        req.bodyJSON(ai::body(cfg, job->system, job->user, structured));
        m_task.spawn(req.post(ai::generateUrl(cfg)), [this, job, cfg, structured](web::WebResponse r) {
            // Some models reject the structured-output field: retry once without it.
            if (r.code() == 400 && structured) return send(job, cfg, false);
            relabel(m_generate, "Generate");
            if (!r.ok()) return say(m_status, ai::errorText(r, cfg.key));
            auto j = r.json();
            if (j.isErr()) return say(m_status, "Server did not return JSON.");
            auto text = ai::extractText(cfg, j.unwrap());
            if (text.isErr()) return say(m_status, text.unwrapErr());
            auto done = deco::apply(*job, text.unwrap());
            if (done.isErr()) return say(m_status, done.unwrapErr());
            say(m_status, fmt::format("Preview: {} objects. Keep or Discard.", done.unwrap()));
            m_generate->setVisible(false);
            this->button("Keep", 130, 48, [this] { this->onClose(nullptr); });
            this->button("Discard", 250, 48, [this] { deco::undoLast(); this->onClose(nullptr); });
            // Fade the window so the preview is visible behind it.
            m_bgSprite->setOpacity(60);
            this->setOpacity(0);
        });
    }
    void generate() {
        if (m_task.isPending()) return;
        auto cfg = ai::load();
        if (cfg.model.empty() || (cfg.key.empty() && cfg.provider != ai::Provider::Custom))
            return say(m_status, "Set API key and model in AI settings.");
        std::vector<std::string> palette;
        for (auto c : m_colors) if (!c->getString().empty()) palette.push_back(c->getString());
        if (!palette.empty() && palette.size() < 3) return say(m_status, "Fill all 3 colours or none (auto).");
        auto prompt = m_prompt->getString();
        if (prompt.empty()) return say(m_status, "Type a prompt first.");
        Mod::get()->setSavedValue<std::string>("prompt", prompt);
        auto job = deco::prepare(prompt, STYLES[m_styleIx], m_level, palette);
        if (job.isErr()) return say(m_status, job.unwrapErr());
        relabel(m_generate, "Working...");
        say(m_status, fmt::format("Waiting for {}...", ai::name(cfg.provider)));
        send(std::make_shared<deco::Job>(std::move(job).unwrap()), cfg, true);
    }
    bool init() {
        if (!Popup::init(380.f, 270.f)) return false;
        this->setTitle("AI Decorator");
        m_prompt = input("Describe the decoration", 260, 160, 222, Mod::get()->getSavedValue<std::string>("prompt"));
        this->button("Paste", 330, 222, [this] { m_prompt->setString(clipboard::read()); });
        m_style = this->button("Auto", 130, 185, [this] {
            m_styleIx = (m_styleIx + 1) % 6;
            relabel(m_style, STYLES[m_styleIx]);
        });
        m_intensity = this->button("Medium", 270, 185, [this] {
            m_level = (m_level + 1) % 3;
            relabel(m_intensity, INTENSITY[m_level]);
        });
        char const* hints[] = { "Main hex", "Accent hex", "Glow hex" };
        for (int i = 0; i < 3; ++i) m_colors[i] = input(hints[i], 100, 80.f + i * 110, 150, "");
        this->button("Undo last", 75, 112, [this] { say(m_status, fmt::format("Removed {}.", deco::undoLast())); });
        this->button("Remove all AI", 190, 112, [this] { say(m_status, fmt::format("Removed {}.", deco::removeAll())); });
        this->button("AI settings", 310, 112, [] { Settings::create()->show(); });
        m_status = status(82);
        m_generate = this->button("Generate", 130, 48, [this] { generate(); });
        this->button("Cancel", 250, 48, [this] {
            if (m_task.isPending()) {
                m_task.cancel();
                relabel(m_generate, "Generate");
                say(m_status, "Cancelled.");
            }
            else this->onClose(nullptr);
        });
        return true;
    }
public:
    static Main* create() {
        auto p = new Main;
        if (p->init()) { p->autorelease(); return p; }
        delete p;
        return nullptr;
    }
};
}

void ui::openMain() { Main::create()->show(); }
