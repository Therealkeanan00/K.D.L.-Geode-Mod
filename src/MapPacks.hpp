#pragma once
#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/ui/Label.hpp>
#include <algorithm>
#include <string>
#include <thread>
#include <vector>
#include "KDLBackground.hpp"

using namespace geode::prelude;

#define KDL_PACKS_URL "https://the-kdl.com/api/packs"

struct KDLPackData {
    int id = 0;
    std::string name;
    std::vector<int> levels;
    int difficulty = 100;
    ccColor3B textColor = {255, 255, 255};
    ccColor3B barColor = {255, 255, 255};
};

class MapPacks : public CCLayer, public LevelManagerDelegate {
protected:
    static constexpr int KDL_PACK_ID_BASE = 1000;

    GJListLayer* m_listLayer = nullptr;
    CCMenu* m_tabMenu = nullptr;
    LoadingCircle* m_loadingCircle = nullptr;
    Label* m_statusLabel = nullptr;
    int m_requestId = 0;

    static GJDifficulty mapDifficulty(int score) {
        if (score >= 75) return GJDifficulty::DemonExtreme;
        if (score >= 50) return GJDifficulty::DemonInsane;
        if (score >= 30) return GJDifficulty::Demon;
        if (score >= 15) return GJDifficulty::DemonMedium;
        return GJDifficulty::DemonEasy;
    }

    static ccColor3B parseRgb(matjson::Value const& val) {
        auto vec = val.as<std::vector<int>>();
        if (!vec || vec.unwrap().size() < 3) return {255, 255, 255};
        auto const& c = vec.unwrap();
        return ccc3(
            static_cast<GLubyte>(std::clamp(c[0], 0, 255)),
            static_cast<GLubyte>(std::clamp(c[1], 0, 255)),
            static_cast<GLubyte>(std::clamp(c[2], 0, 255))
        );
    }

    bool init() override {
        if (!CCLayer::init()) return false;
        auto winSize = CCDirector::get()->getWinSize();
        this->setID("kdl-pack-layer");
        this->setKeyboardEnabled(true);
        this->setKeypadEnabled(true);

        // background
        addKDLBackground(this, {40, 0, 80});

        // back arrow
        auto backSprite = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        auto backButton = CCMenuItemSpriteExtra::create(
            backSprite, this, menu_selector(MapPacks::onBack)
        );
        backButton->setID("back-button");

        auto refreshSprite = CCSprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
        auto refreshButton = CCMenuItemSpriteExtra::create(
            refreshSprite, this, menu_selector(MapPacks::onRefresh)
        );
        refreshButton->setID("refresh-button");

        // top "stuff"
        auto topMenu = CCMenu::create();
        topMenu->setID("top-menu");
        topMenu->setPosition({0.0f, 0.0f});
        backButton->setPosition({25.0f, winSize.height - 25.0f});
        refreshButton->setPosition({winSize.width - 25.0f, winSize.height - 25.0f});
        topMenu->addChild(backButton);
        topMenu->addChild(refreshButton);
        this->addChild(topMenu, 2);

        // not so top "stuff"
        m_tabMenu = CCMenu::create();
        m_tabMenu->setID("tab-menu");
        m_tabMenu->setPosition({0.0f, 0.0f});
        m_tabMenu->setContentSize({winSize.width, 50.0f});

        m_listLayer = GJListLayer::create(nullptr, "K.D.L. Map Packs", {0, 0, 0, 180}, 356.0f, 220.0f, 0);
        m_listLayer->setID("list-layer");
        fitKDLListTitle(m_listLayer);
        m_listLayer->setPosition(winSize / 2 - m_listLayer->getScaledContentSize() / 2);
        this->addChild(m_listLayer, 1);
        this->addChild(m_tabMenu, 2);

        m_statusLabel = Label::create("", "chatFont.fnt");
        m_statusLabel->setScale(0.75f);
        m_statusLabel->setMaxWidth(310.0f / 0.75f);
        m_statusLabel->setBreakWords(true);
        m_statusLabel->setAlignment(Label::Alignment::Center);
        m_statusLabel->setPosition({178.0f, 110.0f});
        m_statusLabel->setVisible(false);
        m_statusLabel->setID("packs-status-label");
        m_listLayer->addChild(m_statusLabel, 10);

        m_loadingCircle = LoadingCircle::create();
        m_loadingCircle->setParentLayer(this);
        m_loadingCircle->setID("loading-circle");
        m_loadingCircle->show();

        loadPacks();
        return true;
    }

    void clearListView() {
        if (auto listView = m_listLayer ? m_listLayer->m_listView : nullptr) {
            listView->removeFromParent();
            listView->release();
            m_listLayer->m_listView = nullptr;
        }
    }

    void setStatusMessage(std::string const& text, ccColor3B color = {220, 220, 220}) {
        if (!m_statusLabel) return;
        if (text.empty()) {
            m_statusLabel->setVisible(false);
            return;
        }
        m_statusLabel->setText(text);
        m_statusLabel->setColor(color);
        m_statusLabel->setVisible(true);
    }

    void loadPacks() {
        int reqId = ++m_requestId;
        clearListView();
        setStatusMessage("");
        m_loadingCircle->setVisible(true);

        Ref<MapPacks> self = this;

        std::thread([self, reqId] {
            auto res = web::WebRequest().getSync(KDL_PACKS_URL);
            std::vector<KDLPackData> packs;
            int err = 0;

            if (!res.ok()) {
                err = res.code();
            } else if (auto jsonRes = res.json(); !jsonRes) {
                err = 500;
            } else {
                auto root = jsonRes.unwrap();
                auto arr = root.asArray();
                if (!arr && root.isObject() && root.contains("packs")) {
                    arr = root["packs"].asArray();
                }
                if (!arr) {
                    err = 500;
                } else {
                    for (auto const& entry : arr.unwrap()) {
                        KDLPackData pack;
                        pack.id = entry.get<int>("id").unwrapOr(0);
                        pack.name = entry.get<std::string>("name").unwrapOr("Unknown");
                        pack.difficulty = entry.get<int>("difficulty").unwrapOr(100);
                        pack.levels = entry.get<std::vector<int>>("lvls")
                            .unwrapOr(entry.get<std::vector<int>>("levels").unwrapOr(std::vector<int>{}));
                        if (entry.contains("tc")) pack.textColor = parseRgb(entry["tc"]);
                        if (entry.contains("bc")) pack.barColor = parseRgb(entry["bc"]);
                        packs.push_back(std::move(pack));
                    }

                    std::stable_sort(packs.begin(), packs.end(), [](KDLPackData const& a, KDLPackData const& b) {
                        return a.difficulty > b.difficulty;
                    });
                }
            }

            Loader::get()->queueInMainThread([self, reqId, err, packs = std::move(packs)] {
                if (reqId != self->m_requestId) return;
                self->m_loadingCircle->setVisible(false);

                if (err != 0) {
                    self->setStatusMessage(
                        fmt::format("Failed to load K.D.L. Map Packs ({}).\nTap refresh to try again.", err),
                        {255, 130, 130}
                    );
                    return;
                }
                if (packs.empty()) {
                    self->setStatusMessage("No K.D.L. Map Packs available yet.");
                    return;
                }

                self->populatePacks(packs);
            });
        }).detach();
    }

    void populatePacks(std::vector<KDLPackData> const& packs) {
        clearListView();
        setStatusMessage("");

        auto packsArr = CCArray::create();
        int fallbackId = 0;

        for (auto const& entry : packs) {
            auto pack = GJMapPack::create();
            pack->m_packID = KDL_PACK_ID_BASE + (entry.id > 0 ? entry.id : ++fallbackId);
            pack->m_packName = entry.name;

            auto levelIds = CCArray::create();
            for (int lvlId : entry.levels) {
                levelIds->addObject(CCString::create(std::to_string(lvlId)));
            }
            levelIds->retain();
            pack->m_levels = levelIds;

            pack->m_difficulty = mapDifficulty(entry.difficulty);
            pack->m_stars = -10;
            pack->m_coins = -10;
            pack->m_textColour = entry.textColor;
            pack->m_barColour = entry.barColor;
            packsArr->addObject(pack);
        }

        auto listView = CustomListView::create(packsArr, BoomListType::MapPack, 220.0f, 356.0f);
        listView->retain();
        m_listLayer->addChild(listView, 6, 9);
        m_listLayer->m_listView = listView;
    }

public:
    static MapPacks* create() {
        auto ret = new MapPacks();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }

        delete ret;
        return nullptr;
    }

    static CCScene* scene() {
        auto s = CCScene::create();
        s->addChild(MapPacks::create());
        return s;
    }

    void loadLevelsFinished(CCArray* levels, const char*) override {}

    void loadLevelsFailed(const char*) override {}

    void onExit() override {
        auto glm = GameLevelManager::sharedState();
        if (glm->m_levelManagerDelegate == this)
            glm->m_levelManagerDelegate = nullptr;
        CCLayer::onExit();
    }

    void onEnter() override {
        CCLayer::onEnter();
        GameLevelManager::sharedState()->m_levelManagerDelegate = this;
    }

    void onRefresh(CCObject*) {
        loadPacks();
    }

    void onBack(CCObject*) {
        CCDirector::get()->popSceneWithTransition(0.5f, PopTransition::kPopTransitionFade);
    }

    void keyBackClicked() override {
        CCDirector::get()->popSceneWithTransition(0.5f, PopTransition::kPopTransitionFade);
    }
};
