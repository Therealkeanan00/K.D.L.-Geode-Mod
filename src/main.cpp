#include <Geode/Geode.hpp>
#include <atomic>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

using namespace geode::prelude;

#include <Geode/modify/CreatorLayer.hpp>
#include <Geode/modify/LevelBrowserLayer.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/LevelCell.hpp>
#include <Geode/modify/MapPackCell.hpp>
#include "KDLListLayer.hpp"
#include "KDLLevelInfoPopup.hpp"
#include "KDLQuestsPopup.hpp"
#include "MapPacks.hpp"

class $modify(MyCreatorLayer, CreatorLayer) {
	bool init() {
		if (!CreatorLayer::init()) {
			return false;
		}
        
        // I think the codebase is good enough now :) -antic

		auto KDLButton = CCMenuItemSpriteExtra::create(
			CCSprite::create("icon.png"_spr),
			this,
			menu_selector(MyCreatorLayer::onKDLButton)
		);
		KDLButton->setID("kdl-Button"_spr);

		if (auto menu = this->getChildByID("bottom-left-menu")) {
			menu->addChild(KDLButton);
			menu->updateLayout();
		} else {
			auto listMenu = CCMenu::create();
			listMenu->addChild(KDLButton);
			listMenu->setPosition({30.0f, 60.0f});
			this->addChild(listMenu);
		}

		return true;
	}

	void onKDLButton(CCObject*) {
		CCDirector::get()->pushScene(CCTransitionFade::create(0.5f, KDLListLayer::scene()));
	}

	
};

class $modify(MyLevelBrowserLayer, LevelBrowserLayer) {
		bool init(GJSearchObject* object) {
			if (!LevelBrowserLayer::init(object)) return false;

			if (object->m_searchType != SearchType::MapPack) return true;

			auto winSize = CCDirector::get()->getWinSize();
			auto demonlistSprite = CCSprite::create("mp.png"_spr);
			auto demonlistButton = CCMenuItemSpriteExtra::create(demonlistSprite, this, menu_selector(MyLevelBrowserLayer::onKDLButton));
			demonlistButton->setID("demonlist-button"_spr);
			auto menu = CCMenu::create();
			menu->addChild(demonlistButton);
			menu->setPosition({winSize.width - demonlistSprite->getContentHeight() / 2.0f - 4.0f, demonlistSprite->getContentHeight() / 2.0f + 54.0f});
			menu->setID("demonlist-menu"_spr);
			addChild(menu, 2);

			return true;
    }

    void onKDLButton(CCObject* sender) {
		CCDirector::get()->pushScene(CCTransitionFade::create(0.5f, MapPacks::scene()));
    }
};


constexpr int KDL_PACK_ID_MIN = 1000;

class $modify(KDLMapPackCell, MapPackCell) {
    void onClick(CCObject* sender) {
        if (m_mapPack && m_mapPack->m_packID >= KDL_PACK_ID_MIN) {
            std::string ids;
            if (m_mapPack->m_levels) {
                for (auto* obj : CCArrayExt<CCString*>(m_mapPack->m_levels)) {
                    if (!obj) continue;
                    if (!ids.empty()) ids += ",";
                    ids += obj->getCString();
                }
            }

            auto search = GJSearchObject::create(SearchType::Type19, ids);
            auto scene = LevelBrowserLayer::scene(search);
            CCDirector::get()->pushScene(CCTransitionFade::create(0.5f, scene));
            return;
        }

        MapPackCell::onClick(sender);
    }
};

struct KdlEntry {
    int demonType;
    std::string rate;
    std::string name;
    std::vector<std::string> lists;
    KDLLevelInfoData info;
};

static std::unordered_map<int, KdlEntry> g_kdlLevels;
static std::unordered_map<int, std::string> g_kdlUsers;
static std::mutex g_kdlLevelsMutex;
static std::atomic<bool> g_kdlLevelsLoaded{false};
static std::atomic<bool> g_kdlLevelsLoading{false};
static std::vector<std::function<void()>> g_kdlReadyCallbacks;

static std::optional<KdlEntry> findKdlEntry(int levelId) {
    if (levelId <= 0) return std::nullopt;
    std::lock_guard<std::mutex> lock(g_kdlLevelsMutex);
    auto it = g_kdlLevels.find(levelId);
    if (it == g_kdlLevels.end()) return std::nullopt;
    return it->second;
}

static std::unordered_map<int, std::string> getCachedKdlUsers() {
    std::lock_guard<std::mutex> lock(g_kdlLevelsMutex);
    return g_kdlUsers;
}

static void fetchKdlLevelsAsync() {
    bool expected = false;
    if (!g_kdlLevelsLoading.compare_exchange_strong(expected, true)) return;

    std::thread([] {
        bool loadedOk = false;

        if (auto res = web::WebRequest().getSync("https://the-kdl.com/api/list/all"); res.ok()) {
            if (auto jsonRes = res.json(); jsonRes) {
                if (auto arr = jsonRes.unwrap()["levels"].asArray(); arr) {
                    std::unordered_map<int, KdlEntry> parsed;
                    for (auto& entry : arr.unwrap()) {
                        int id = entry.get<int>("id").unwrapOr(-1);
                        if (id <= 0) continue;

                        int apiType = entry.get<int>("demon_type").unwrapOr(0);
                        auto rate = entry.get<std::string>("rate").unwrapOr("");
                        auto name = entry.get<std::string>("name").unwrapOr("");
                        auto list = entry.get<std::string>("list").unwrapOr("");
                        auto info = KDLLevelInfoData::fromJson(entry, id);
                        int type = kdlDemonDifficulty(info.difftxt, apiType);

                        auto it = parsed.find(id);
                        if (it == parsed.end()) {
                            KdlEntry item{type, std::move(rate), std::move(name), {}, std::move(info)};
                            if (!list.empty()) item.lists.push_back(list);
                            parsed[id] = std::move(item);
                        } else if (!list.empty() &&
                            std::find(it->second.lists.begin(), it->second.lists.end(), list) == it->second.lists.end()) {
                            if (list.find("unverif") == std::string::npos) {
                                it->second.lists.insert(it->second.lists.begin(), list);
                                it->second.demonType = type;
                                it->second.rate = std::move(rate);
                                it->second.info = std::move(info);
                            } else {
                                it->second.lists.push_back(list);
                            }
                            it->second.info.lists = it->second.lists;
                        }
                    }

                    std::lock_guard<std::mutex> lock(g_kdlLevelsMutex);
                    g_kdlLevels = std::move(parsed);
                    loadedOk = true;
                }
            }
        }

        if (auto res = web::WebRequest().getSync("https://the-kdl.com/api/users/all"); res.ok()) {
            if (auto j = res.json(); j && j.unwrap().get<bool>("success").unwrapOr(false)) {
                if (auto arr = j.unwrap()["users"].asArray(); arr) {
                    std::unordered_map<int, std::string> parsedUsers;
                    for (auto const& u : arr.unwrap()) {
                        int uid = u.get<int>("id").unwrapOr(0);
                        auto uname = u.get<std::string>("username").unwrapOr("");
                        if (uid > 0 && !uname.empty()) parsedUsers[uid] = std::move(uname);
                    }
                    std::lock_guard<std::mutex> lock(g_kdlLevelsMutex);
                    g_kdlUsers = std::move(parsedUsers);
                }
            }
        }

        if (loadedOk) g_kdlLevelsLoaded.store(true);
        g_kdlLevelsLoading.store(false);

        std::vector<std::function<void()>> callbacks;
        {
            std::lock_guard<std::mutex> lock(g_kdlLevelsMutex);
            callbacks = std::move(g_kdlReadyCallbacks);
            g_kdlReadyCallbacks.clear();
        }
        if (loadedOk && !callbacks.empty()) {
            Loader::get()->queueInMainThread([callbacks = std::move(callbacks)] {
                for (auto const& cb : callbacks) {
                    if (cb) cb();
                }
            });
        }
    }).detach();
}

static void onKdlLevelsReady(std::function<void()> callback) {
    bool alreadyLoaded = false;
    {
        std::lock_guard<std::mutex> lock(g_kdlLevelsMutex);
        if (g_kdlLevelsLoaded.load()) {
            alreadyLoaded = true;
        } else {
            g_kdlReadyCallbacks.push_back(std::move(callback));
        }
    }
    if (alreadyLoaded) {
        callback();
        return;
    }
    fetchKdlLevelsAsync();
}

$on_mod(Loaded) {
    fetchKdlLevelsAsync();
}

static void rate(GJGameLevel* level) {
    if (!level) return;
    auto entryOpt = findKdlEntry(level->m_levelID);
    if (!entryOpt) return;
    auto const& entry = *entryOpt;

    level->m_difficulty = GJDifficulty::Demon;
    level->m_demon = 1;
    level->m_demonDifficulty = entry.demonType;

    auto lowerRate = geode::utils::string::toLower(entry.rate);
    if (lowerRate == "godlike") {
        level->m_featured = 0;
        level->m_isEpic = 0;
    } else if (lowerRate == "featured") {
        level->m_featured = 1;
        level->m_isEpic = 0;
    } else if (lowerRate == "epic") {
        level->m_isEpic = 1;
    } else if (lowerRate == "legendary") {
        level->m_isEpic = 2;
    } else if (lowerRate == "mythic") {
        level->m_isEpic = 3;
    }
}

static GJDifficultySprite* findDifficultySpriteRecursive(CCNode* node) {
    if (!node) return nullptr;
    if (auto diff = typeinfo_cast<GJDifficultySprite*>(node)) return diff;
    for (auto child : CCArrayExt<CCNode*>(node->getChildren())) {
        if (auto found = findDifficultySpriteRecursive(child)) return found;
    }
    return nullptr;
}

static void updateDifficultyGodlikeAura(GJDifficultySprite* diffSprite, GJGameLevel* level) {
    if (!diffSprite) return;
    if (!level) {
        removeKDLGodlikeFire(diffSprite);
        return;
    }
    auto entryOpt = findKdlEntry(level->m_levelID);
    if (entryOpt && isKDLGodlikeRate(entryOpt->rate)) {
        applyKDLGodlikeFire(diffSprite);
    } else {
        removeKDLGodlikeFire(diffSprite);
    }
}

class $modify(MyLevelInfoLayer, LevelInfoLayer) {
    void addKDLQuestsButtonIfPresent() {
        if (!m_level) return;
        if (!findKdlEntry(m_level->m_levelID)) return;

        auto rightMenu = this->getChildByID("right-side-menu");
        if (!rightMenu) return;
        if (rightMenu->getChildByID("kdl-quests-button"_spr)) return;

        auto btnNode = CCNode::create();
        btnNode->setContentSize({34.0f, 34.0f});
        btnNode->setID("kdl-quests-node");

        auto btnBg = CCScale9Sprite::create("GJ_button_01.png");
        btnBg->setContentSize({34.0f, 34.0f});
        btnBg->setPosition({17.0f, 17.0f});
        btnBg->setID("button-bkg");
        btnNode->addChild(btnBg);

        CCNode* icon = CCSprite::create("KDL_diffIcon_10_btn_001.png"_spr);
        if (!icon) icon = CCSprite::createWithSpriteFrameName("difficulty_10_btn_001.png");
        if (icon) {
            icon->setScale(14.0f / icon->getContentHeight());
            icon->setPosition({17.0f, 22.5f});
            icon->setID("quests-icon");
            btnNode->addChild(icon);
        }

        auto label = CCLabelBMFont::create("Quests", "bigFont.fnt");
        label->limitLabelWidth(29.0f, 0.25f, 0.10f);
        label->setPosition({17.0f, 9.0f});
        label->setID("quests-label");
        btnNode->addChild(label);

        auto questsBtn = CCMenuItemSpriteExtra::create(
            btnNode,
            this,
            menu_selector(MyLevelInfoLayer::onKDLQuests)
        );
        questsBtn->setID("kdl-quests-button"_spr);

        rightMenu->addChild(questsBtn);

        auto winSize = CCDirector::get()->getWinSize();
        rightMenu->setContentSize({rightMenu->getContentWidth(), winSize.height - 8.0f});
        rightMenu->setPositionY(winSize.height / 2.0f + 1.0f);
        if (auto axisLayout = typeinfo_cast<AxisLayout*>(rightMenu->getLayout())) {
            axisLayout->setGap(1.5f);
            axisLayout->setAutoScale(true);
        }
        rightMenu->updateLayout();
    }

    void addKDLInfoButtonIfPresent() {
        if (!m_level || !findKdlEntry(m_level->m_levelID)) return;

        auto backMenu = this->getChildByID("back-menu");
        if (!backMenu || backMenu->getChildByID("kdl-info-button"_spr)) return;

        constexpr float btnSize = 30.0f;
        CCSprite* spr = CCSprite::create("KDL_infoBtn_001.png"_spr);
        if (!spr) {
            spr = CircleButtonSprite::createWithSpriteFrameName(
                "GJ_infoIcon_001.png", 0.72f, CircleBaseColor::Red, CircleBaseSize::Small
            );
        }
        if (!spr) return;
        spr->setScale(btnSize / std::max(spr->getContentWidth(), spr->getContentHeight()));

        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(MyLevelInfoLayer::onKDLInfo));
        btn->setID("kdl-info-button"_spr);
        backMenu->addChild(btn);

        if (auto layout = typeinfo_cast<AxisLayout*>(backMenu->getLayout())) {
            float gap = std::max(layout->getGap(), 6.0f);
            layout->setGap(gap);

            float neededW = 0.0f;
            int count = 0;
            for (auto child : CCArrayExt<CCNode*>(backMenu->getChildren())) {
                if (!child->isVisible()) continue;
                neededW += child->getScaledContentSize().width;
                ++count;
            }
            if (count > 1) neededW += gap * (count - 1);

            if (neededW > backMenu->getContentWidth()) {
                float delta = neededW - backMenu->getContentWidth();
                backMenu->setContentSize({neededW, backMenu->getContentHeight()});
                if (!backMenu->isIgnoreAnchorPointForPosition()) {
                    backMenu->setPositionX(backMenu->getPositionX() + delta * backMenu->getAnchorPoint().x);
                }
            }
            backMenu->updateLayout();
        } else if (auto backBtn = backMenu->getChildByID("back-button")) {
            float rightEdge = backBtn->getPositionX() +
                backBtn->getScaledContentSize().width * (1.0f - backBtn->getAnchorPoint().x);
            btn->setPosition({rightEdge + 6.0f + btnSize / 2.0f, backBtn->getPositionY()});
        }
    }

    void onKDLInfo(CCObject*) {
        if (!m_level) return;
        auto entryOpt = findKdlEntry(m_level->m_levelID);
        if (!entryOpt) return;

        KDLLevelInfoData data = entryOpt->info;
        if (data.id <= 0) data.id = m_level->m_levelID;
        if (data.name.empty()) data.name = std::string(m_level->m_levelName);
        if (data.lists.empty()) data.lists = entryOpt->lists;
        if (data.rate.empty()) data.rate = entryOpt->rate;

        if (auto popup = KDLLevelInfoPopup::create(std::move(data), getCachedKdlUsers())) {
            popup->show();
        }
    }

    void applyKdlRatingVisuals() {
        if (m_level && findKdlEntry(m_level->m_levelID)) {
            rate(m_level);
            if (m_difficultySprite) {
                m_difficultySprite->updateDifficultyFrame(
                    GJGameLevel::demonIconForDifficulty(static_cast<DemonDifficultyType>(m_level->m_demonDifficulty)),
                    GJDifficultyName::Long
                );
                m_difficultySprite->updateFeatureStateFromLevel(m_level);
            }
        }
        updateDifficultyGodlikeAura(m_difficultySprite, m_level);
    }

    void onKDLQuests(CCObject*) {
        if (!m_level) return;
        auto entryOpt = findKdlEntry(m_level->m_levelID);
        if (!entryOpt) return;

        std::string levelName = entryOpt->name.empty() ? std::string(m_level->m_levelName) : entryOpt->name;
        if (auto popup = KDLQuestsPopup::create(m_level->m_levelID, std::move(levelName), entryOpt->lists, entryOpt->rate)) {
            popup->show();
        }
    }

    bool init(GJGameLevel* level, bool challenge) {
        rate(level);
        if (!LevelInfoLayer::init(level, challenge)) return false;

        if (g_kdlLevelsLoaded.load()) {
            this->applyKdlRatingVisuals();
            this->addKDLQuestsButtonIfPresent();
            this->addKDLInfoButtonIfPresent();
        } else {
            WeakRef<LevelInfoLayer> weakSelf = this;
            onKdlLevelsReady([weakSelf] {
                if (auto locked = weakSelf.lock()) {
                    auto self = static_cast<MyLevelInfoLayer*>(locked.data());
                    self->applyKdlRatingVisuals();
                    self->addKDLQuestsButtonIfPresent();
                    self->addKDLInfoButtonIfPresent();
                }
            });
        }

        return true;
    }

    void levelDownloadFinished(GJGameLevel* level) {
        rate(level);
        LevelInfoLayer::levelDownloadFinished(level);
        this->applyKdlRatingVisuals();
        this->addKDLQuestsButtonIfPresent();
        this->addKDLInfoButtonIfPresent();
    }

    void levelUpdateFinished(GJGameLevel* level, UpdateResponse response) {
        rate(level);
        LevelInfoLayer::levelUpdateFinished(level, response);
        this->applyKdlRatingVisuals();
        this->addKDLQuestsButtonIfPresent();
        this->addKDLInfoButtonIfPresent();
    }
};

class $modify(MyLevelCell, LevelCell) {
    void loadFromLevel(GJGameLevel* level) {
        rate(level);
        LevelCell::loadFromLevel(level);

        GJDifficultySprite* diffSprite = nullptr;
        if (m_mainLayer) {
            if (auto container = m_mainLayer->getChildByID("difficulty-container")) {
                diffSprite = typeinfo_cast<GJDifficultySprite*>(container->getChildByID("difficulty-sprite"));
            }
            if (!diffSprite) {
                diffSprite = findDifficultySpriteRecursive(m_mainLayer);
            }
        }
        updateDifficultyGodlikeAura(diffSprite, level);
    }
};