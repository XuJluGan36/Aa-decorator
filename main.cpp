#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include "Editor.hpp"
#include "Ui.hpp"

using namespace geode::prelude;

class $modify(AIDecoratorEditorUI, EditorUI) {
    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;
        deco::reset(); // undo history belongs to one editor session
        auto spr = ButtonSprite::create("AI Decorator");
        spr->setScale(.45f);
        auto btn = CCMenuItemExt::createSpriteExtra(spr, [](auto) { ui::openMain(); });
        btn->setID("open-button"_spr);
        auto menu = CCMenu::create();
        menu->setID("menu"_spr);
        auto win = CCDirector::get()->getWinSize();
        menu->setPosition({ 100.f, win.height - 60.f });
        menu->addChild(btn);
        this->addChild(menu, 100);
        return true;
    }
};
