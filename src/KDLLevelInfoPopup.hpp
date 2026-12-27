#pragma once
#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/ui/Label.hpp>
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include "KDLBackground.hpp"

using namespace geode::prelude;

#define KDL_LIST_ALL_URL "https://the-kdl.com/api/list/all"
#define KDL_INFO_USERS_URL "https://the-kdl.com/api/users/all"

struct KDLLevelInfoData {
    int id = 0;
    std::string name;
    std::vector<std::string> lists;
    std::optional<int> placement;
    std::optional<int> ptsBeat;
    std::string og;
    std::string difftxt;
    std::optional<int> creatorId;
    std::string creatorName;
    std::optional<int> verifiedById;
    std::string verifiedByName;
    std::optional<int> victorId;
    std::string victorName;
    std::optional<int> att;
    std::string rate;
    std::optional<double> enjoyment;
    std::string vid;

    static void parseUserField(matjson::Value const& obj, char const* key, std::optional<int>& outId, std::string& outName) {
        outId.reset();
        outName.clear();
        if (!obj.contains(key) || obj[key].isNull()) return;
        auto const& v = obj[key];
        if (auto n = v.asInt(); n && n.unwrap() > 0) {
            outId = static_cast<int>(n.unwrap());
            return;
        }
        if (auto sRes = v.asString(); sRes) {
            auto s = utils::string::trim(sRes.unwrap());
            if (s.empty()) return;
            if (auto n = utils::numFromString<int>(s); n && n.unwrap() > 0) outId = n.unwrap();
            else outName = std::move(s);
        }
    }

    static KDLLevelInfoData fromJson(matjson::Value const& entry, int id) {
        auto optInt = [&](char const* k) -> std::optional<int> {
            if (auto v = entry.get<int>(k); v) return v.unwrap();
            return std::nullopt;
        };
        auto optDouble = [&](char const* k) -> std::optional<double> {
            if (auto v = entry.get<double>(k); v) return v.unwrap();
            return std::nullopt;
        };

        KDLLevelInfoData info;
        info.id = id;
        info.name = entry.get<std::string>("name").unwrapOr("");
        if (auto list = entry.get<std::string>("list").unwrapOr(""); !list.empty()) {
            info.lists.push_back(std::move(list));
        }
        info.placement = optInt("placement");
        info.ptsBeat = optInt("ptsBeat");
        info.og = entry.get<std::string>("og").unwrapOr("");
        info.difftxt = entry.get<std::string>("difftxt").unwrapOr("");
        parseUserField(entry, "creator", info.creatorId, info.creatorName);
        parseUserField(entry, "verifiedBy", info.verifiedById, info.verifiedByName);
        parseUserField(entry, "victor", info.victorId, info.victorName);
        info.att = optInt("att");
        info.rate = entry.get<std::string>("rate").unwrapOr("");
        info.enjoyment = optDouble("enjoyment");
        info.vid = entry.get<std::string>("vid").unwrapOr("");
        return info;
    }
};

class KDLLevelInfoPopup : public geode::Popup {
protected:
    static constexpr float POPUP_W = 420.0f;
    static constexpr float POPUP_H = 278.0f;
    static constexpr float PANEL_W = 388.0f;
    static constexpr float PANEL_H = 196.0f;

    KDLLevelInfoData m_data;
    CCNode* m_grid = nullptr;
    CCLabelBMFont* m_nameLabel = nullptr;
    CCLabelBMFont* m_badgeLabel = nullptr;
    LoadingCircle* m_loading = nullptr;
    int m_requestId = 0;

    static std::string formatBadge(std::vector<std::string> const& lists, std::optional<int> placement) {
        auto listName = lists.empty() ? std::string{} : formatKDLListName(lists.front());
        if (placement && *placement > 0) {
            return listName.empty() ? fmt::format("#{}", *placement) : fmt::format("{} #{}", listName, *placement);
        }
        return listName;
    }

    static std::string formatRating(std::string const& rate) {
        auto s = utils::string::trim(rate);
        if (s.empty()) return "—";
        auto lower = utils::string::toLower(s);
        if (lower == "godlike") return "Godlike";
        if (lower == "mythic") return "Mythic";
        if (lower == "legendary") return "Legendary";
        if (lower == "epic") return "Epic";
        if (lower == "featured") return "Featured";
        if (lower == "rated") return "Rated";
        return s;
    }

    static std::string formatEnjoyment(std::optional<double> val) {
        if (!val) return "—";
        double rounded = std::round(*val);
        if (std::abs(*val - rounded) < 0.005) {
            return fmt::format("{}/100", static_cast<long long>(rounded));
        }
        return fmt::format("{:.1f}/100", *val);
    }

    static std::string resolveUser(
        std::optional<int> id,
        std::string const& name,
        std::unordered_map<int, std::string> const& users
    ) {
        if (!name.empty()) return name;
        if (id && *id > 0) {
            if (auto it = users.find(*id); it != users.end() && !it->second.empty()) {
                return it->second;
            }
        }
        return "—";
    }

    bool init(KDLLevelInfoData data, std::unordered_map<int, std::string> cachedUsers) {
        if (!Popup::init(POPUP_W, POPUP_H)) return false;

        m_data = std::move(data);

        this->setID("kdl-level-info-popup"_spr);
        this->setTitle("K.D.L. Level Info");

        auto center = m_mainLayer->getContentSize() / 2.0f;
        float panelY = 114.0f;

        m_nameLabel = CCLabelBMFont::create(
            m_data.name.empty() ? "Unknown Level" : m_data.name.c_str(),
            "bigFont.fnt"
        );
        m_nameLabel->setAnchorPoint({0.0f, 0.5f});
        m_nameLabel->limitLabelWidth(PANEL_W - 140.0f, 0.44f, 0.16f);
        m_nameLabel->setPosition({center.width - PANEL_W / 2.0f, 226.0f});
        m_nameLabel->setID("level-title-label");
        m_mainLayer->addChild(m_nameLabel);

        auto badge = formatBadge(m_data.lists, m_data.placement);
        m_badgeLabel = CCLabelBMFont::create(badge.c_str(), "goldFont.fnt");
        m_badgeLabel->setAnchorPoint({1.0f, 0.5f});
        m_badgeLabel->limitLabelWidth(132.0f, 0.46f, 0.16f);
        m_badgeLabel->setPosition({center.width + PANEL_W / 2.0f, 226.0f});
        m_badgeLabel->setID("list-badge-label");
        m_mainLayer->addChild(m_badgeLabel);

        auto panelBg = CCScale9Sprite::create("square02b_001.png");
        panelBg->setContentSize({PANEL_W, PANEL_H});
        panelBg->setColor({0, 0, 0});
        panelBg->setOpacity(125);
        panelBg->setPosition({center.width, panelY});
        panelBg->setID("info-panel-bg");
        m_mainLayer->addChild(panelBg);

        m_grid = CCNode::create();
        m_grid->setContentSize({PANEL_W, PANEL_H});
        m_grid->setAnchorPoint({0.5f, 0.5f});
        m_grid->setPosition({center.width, panelY});
        m_grid->setID("info-grid-container");
        m_mainLayer->addChild(m_grid);

        auto refreshSpr = CCSprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
        refreshSpr->setScale(0.55f);
        auto refreshBtn = CCMenuItemSpriteExtra::create(
            refreshSpr, this, menu_selector(KDLLevelInfoPopup::onRefresh)
        );
        refreshBtn->setPosition({POPUP_W - 22.0f, POPUP_H - 22.0f});
        refreshBtn->setID("refresh-info-button");
        m_buttonMenu->addChild(refreshBtn);

        m_loading = LoadingCircle::create();
        m_loading->setParentLayer(m_mainLayer);
        m_loading->setPosition({center.width - m_mainLayer->getPositionX(), panelY - m_mainLayer->getPositionY()});
        m_loading->setID("info-loading-circle");
        m_loading->show();

        auto missingUser = [&](std::optional<int> uid) {
            return uid && cachedUsers.find(*uid) == cachedUsers.end();
        };
        if (missingUser(m_data.creatorId) || missingUser(m_data.verifiedById) || missingUser(m_data.victorId)) {
            refreshFromApi(false);
        } else {
            m_loading->setVisible(false);
            populateGrid(cachedUsers);
        }

        return true;
    }

    void onRefresh(CCObject*) {
        refreshFromApi(true);
    }

    void refreshFromApi(bool reloadLevel) {
        int reqId = ++m_requestId;
        m_loading->setVisible(true);
        m_grid->removeAllChildren();

        int levelId = m_data.id;
        KDLLevelInfoData data = m_data;
        Ref<KDLLevelInfoPopup> self = this;

        std::thread([self, reqId, levelId, reloadLevel, data = std::move(data)]() mutable {
            std::unordered_map<int, std::string> users;
            if (auto res = web::WebRequest().getSync(KDL_INFO_USERS_URL); res.ok()) {
                if (auto j = res.json(); j && j.unwrap().get<bool>("success").unwrapOr(false)) {
                    if (auto arr = j.unwrap()["users"].asArray(); arr) {
                        for (auto const& u : arr.unwrap()) {
                            int uid = u.get<int>("id").unwrapOr(0);
                            auto uname = u.get<std::string>("username").unwrapOr("");
                            if (uid > 0 && !uname.empty()) users[uid] = std::move(uname);
                        }
                    }
                }
            }

            if (reloadLevel) {
                if (auto res = web::WebRequest().getSync(KDL_LIST_ALL_URL); res.ok()) {
                    if (auto j = res.json(); j) {
                        if (auto arr = j.unwrap()["levels"].asArray(); arr) {
                            for (auto const& entry : arr.unwrap()) {
                                if (entry.get<int>("id").unwrapOr(-1) != levelId) continue;
                                auto updated = KDLLevelInfoData::fromJson(entry, levelId);
                                if (updated.name.empty()) updated.name = data.name;
                                if (updated.lists.empty()) updated.lists = data.lists;
                                data = std::move(updated);
                                break;
                            }
                        }
                    }
                }
            }

            Loader::get()->queueInMainThread([self, reqId, data = std::move(data), users = std::move(users)] {
                if (reqId != self->m_requestId) return;
                self->m_loading->setVisible(false);
                self->m_data = data;

                if (!self->m_data.name.empty()) {
                    self->m_nameLabel->setString(self->m_data.name.c_str());
                    self->m_nameLabel->limitLabelWidth(PANEL_W - 140.0f, 0.44f, 0.16f);
                }
                auto badge = formatBadge(self->m_data.lists, self->m_data.placement);
                self->m_badgeLabel->setString(badge.c_str());
                self->m_badgeLabel->limitLabelWidth(132.0f, 0.46f, 0.16f);

                self->populateGrid(users);
            });
        }).detach();
    }

    CCNode* makeCell(float w, float h) {
        auto cell = CCNode::create();
        cell->setContentSize({w, h});
        cell->setAnchorPoint({0.0f, 0.0f});

        auto bg = CCScale9Sprite::create("square02b_001.png");
        bg->setContentSize({w, h});
        bg->setColor({0, 0, 0});
        bg->setOpacity(90);
        bg->setPosition({w / 2.0f, h / 2.0f});
        cell->addChild(bg);

        return cell;
    }

    void addStatCell(
        float x, float y, float w, float h,
        std::string const& title,
        std::string const& value,
        ccColor3B valueColor = {245, 245, 245}
    ) {
        auto cell = makeCell(w, h);
        cell->setPosition({x, y});

        auto titleLbl = Label::create(title, "chatFont.fnt");
        titleLbl->setScale(0.48f);
        titleLbl->setColor({195, 175, 215});
        titleLbl->setAnchorPoint({0.0f, 1.0f});
        titleLbl->setPosition({10.0f, h - 3.0f});
        cell->addChild(titleLbl);

        bool missing = value.empty() || value == "—";
        auto valLbl = Label::create(missing ? "—" : value, "chatFont.fnt");
        valLbl->setColor(missing ? ccColor3B{150, 150, 150} : valueColor);
        valLbl->setAnchorPoint({0.0f, 0.5f});
        valLbl->setLimitLabelWidth(w - 16.0f, 0.66f, 0.30f);
        valLbl->setPosition({10.0f, 10.0f});
        cell->addChild(valLbl);

        m_grid->addChild(cell);
    }

    void addCopyableIdCell(float x, float y, float w, float h, int levelId) {
        auto cell = makeCell(w, h);
        cell->setPosition({x, y});

        auto titleLbl = Label::create("Level ID (tap to copy)", "chatFont.fnt");
        titleLbl->setScale(0.48f);
        titleLbl->setColor({195, 175, 215});
        titleLbl->setAnchorPoint({0.0f, 1.0f});
        titleLbl->setPosition({10.0f, h - 3.0f});
        cell->addChild(titleLbl);

        if (levelId > 0) {
            auto valLbl = Label::create(std::to_string(levelId), "chatFont.fnt");
            valLbl->setColor({130, 220, 255});
            valLbl->setAnchorPoint({0.0f, 0.5f});
            valLbl->setLimitLabelWidth(w - 16.0f, 0.66f, 0.32f);

            auto menu = CCMenu::create();
            menu->setContentSize({w, h});
            menu->setAnchorPoint({0.0f, 0.0f});
            menu->setPosition({0.0f, 0.0f});

            auto btn = CCMenuItemSpriteExtra::create(
                valLbl, this, menu_selector(KDLLevelInfoPopup::onCopyId)
            );
            btn->setAnchorPoint({0.0f, 0.5f});
            btn->setPosition({10.0f, 10.0f});
            btn->setID("copy-level-id-button");
            menu->addChild(btn);
            cell->addChild(menu);
        } else {
            auto valLbl = Label::create("—", "chatFont.fnt");
            valLbl->setScale(0.66f);
            valLbl->setColor({150, 150, 150});
            valLbl->setAnchorPoint({0.0f, 0.5f});
            valLbl->setPosition({10.0f, 10.0f});
            cell->addChild(valLbl);
        }

        m_grid->addChild(cell);
    }

    void addVideoCell(float x, float y, float w, float h, std::string const& videoUrl) {
        auto cell = makeCell(w, h);
        cell->setPosition({x, y});

        auto titleLbl = Label::create("Video", "chatFont.fnt");
        titleLbl->setScale(0.48f);
        titleLbl->setColor({195, 175, 215});
        titleLbl->setAnchorPoint({0.0f, 0.5f});
        titleLbl->setPosition({10.0f, h / 2.0f});
        cell->addChild(titleLbl);

        if (!utils::string::trim(videoUrl).empty()) {
            auto pill = CCNode::create();
            pill->setContentSize({96.0f, 19.0f});

            auto pillBg = CCScale9Sprite::create("GJ_button_06.png");
            pillBg->setContentSize({96.0f, 19.0f});
            pillBg->setPosition({48.0f, 9.5f});
            pill->addChild(pillBg);

            auto pillLbl = CCLabelBMFont::create("Verifier ->", "bigFont.fnt");
            pillLbl->limitLabelWidth(84.0f, 0.34f, 0.14f);
            pillLbl->setPosition({48.0f, 10.0f});
            pill->addChild(pillLbl);

            auto menu = CCMenu::create();
            menu->setContentSize({w, h});
            menu->setAnchorPoint({0.0f, 0.0f});
            menu->setPosition({0.0f, 0.0f});

            auto btn = CCMenuItemSpriteExtra::create(
                pill, this, menu_selector(KDLLevelInfoPopup::onOpenVideo)
            );
            btn->setAnchorPoint({1.0f, 0.5f});
            btn->setPosition({w - 8.0f, h / 2.0f});
            btn->setID("open-verifier-video-button");
            menu->addChild(btn);
            cell->addChild(menu);
        } else {
            auto valLbl = Label::create("—", "chatFont.fnt");
            valLbl->setScale(0.66f);
            valLbl->setColor({150, 150, 150});
            valLbl->setAnchorPoint({1.0f, 0.5f});
            valLbl->setPosition({w - 10.0f, h / 2.0f});
            cell->addChild(valLbl);
        }

        m_grid->addChild(cell);
    }

    void populateGrid(std::unordered_map<int, std::string> const& users) {
        m_grid->removeAllChildren();

        constexpr float padX = 8.0f;
        constexpr float padTop = 8.0f;
        constexpr float padBottom = 6.0f;
        constexpr float colGap = 6.0f;
        constexpr float rowGap = 4.0f;
        constexpr float rowH = 27.5f;
        constexpr float videoH = 25.0f;

        float colW = (PANEL_W - padX * 2.0f - colGap) / 2.0f;
        float fullW = PANEL_W - padX * 2.0f;
        float xL = padX;
        float xR = padX + colW + colGap;
        float topY = PANEL_H - padTop;
        auto rowY = [&](int r) { return topY - (r + 1) * rowH - r * rowGap; };

        auto strOrDash = [](std::string const& s) {
            return utils::string::trim(s).empty() ? std::string("—") : s;
        };

        addStatCell(xL, rowY(0), colW, rowH, "List Points", m_data.ptsBeat ? std::to_string(*m_data.ptsBeat) : "—", {255, 215, 90});
        addCopyableIdCell(xR, rowY(0), colW, rowH, m_data.id);

        addStatCell(xL, rowY(1), colW, rowH, "Original Level", strOrDash(m_data.og));
        addStatCell(xR, rowY(1), colW, rowH, "Difficulty", strOrDash(m_data.difftxt));

        addStatCell(xL, rowY(2), colW, rowH, "Creator", resolveUser(m_data.creatorId, m_data.creatorName, users));
        addStatCell(xR, rowY(2), colW, rowH, "Verified By", resolveUser(m_data.verifiedById, m_data.verifiedByName, users));

        addStatCell(xL, rowY(3), colW, rowH, "First Victor", resolveUser(m_data.victorId, m_data.victorName, users));
        addStatCell(xR, rowY(3), colW, rowH, "Attempts (Verifier)", m_data.att ? std::to_string(*m_data.att) : "—");

        addStatCell(xL, rowY(4), colW, rowH, "Rating", formatRating(m_data.rate));
        addStatCell(xR, rowY(4), colW, rowH, "Enjoyment", formatEnjoyment(m_data.enjoyment));

        float videoY = std::max(padBottom, rowY(4) - rowGap - videoH);
        addVideoCell(xL, videoY, fullW, videoH, m_data.vid);
    }

    void onCopyId(CCObject*) {
        if (m_data.id <= 0) return;
        utils::clipboard::write(std::to_string(m_data.id));
        Notification::create("Copied Level ID to clipboard!", NotificationIcon::Success)->show();
    }

    void onOpenVideo(CCObject*) {
        auto url = utils::string::trim(m_data.vid);
        if (!url.empty()) web::openLinkInBrowser(url);
    }

public:
    static KDLLevelInfoPopup* create(
        KDLLevelInfoData data,
        std::unordered_map<int, std::string> cachedUsers = {}
    ) {
        auto ret = new KDLLevelInfoPopup();
        if (ret->init(std::move(data), std::move(cachedUsers))) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};
