#pragma once
#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/ui/Label.hpp>
#include <Geode/ui/Scrollbar.hpp>
#include <algorithm>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include "KDLBackground.hpp"

using namespace geode::prelude;

#define KDL_THANKS_URL "https://the-kdl.com/api/thanks"
#define KDL_USERS_URL "https://the-kdl.com/api/users/all"

struct KDLSiteUser {
    int id = 0;
    std::string username;
    bool unlocked = false;
    std::string gradStart;
    std::string gradEnd;
};

struct KDLCreditRow {
    int siteId = 0;
    std::string name;
    std::string desc;
    std::optional<ccColor3B> nameColor;
    bool unlocked = false;
};

struct KDLCreditSection {
    std::string title;
    bool isUnlocked = false;
    std::vector<KDLCreditRow> rows;
};

class KDLCreditsPopup : public geode::Popup {
protected:
    static constexpr float POPUP_W = 400.0f;
    static constexpr float POPUP_H = 265.0f;
    static constexpr float LIST_W = 340.0f;
    static constexpr float LIST_H = 178.0f;
    static constexpr float HEADER_H = 26.0f;

    ScrollLayer* m_scroll = nullptr;
    LoadingCircle* m_loading = nullptr;
    int m_requestId = 0;

    static std::optional<ccColor3B> parseHex(std::string const& hex) {
        if (hex.size() != 7 || hex[0] != '#') return std::nullopt;
        auto r = utils::numFromString<int>(hex.substr(1, 2), 16);
        auto g = utils::numFromString<int>(hex.substr(3, 2), 16);
        auto b = utils::numFromString<int>(hex.substr(5, 2), 16);
        if (!r || !g || !b) return std::nullopt;
        return ccColor3B{
            static_cast<GLubyte>(std::clamp(r.unwrap(), 0, 255)),
            static_cast<GLubyte>(std::clamp(g.unwrap(), 0, 255)),
            static_cast<GLubyte>(std::clamp(b.unwrap(), 0, 255))
        };
    }

    static std::optional<ccColor3B> userColor(KDLSiteUser const& u) {
        auto brightEnough = [](ccColor3B c) {
            return (0.299f * c.r + 0.587f * c.g + 0.114f * c.b) >= 65.0f;
        };
        if (auto c = parseHex(u.gradStart); c && brightEnough(*c)) return c;
        if (auto c = parseHex(u.gradEnd); c && brightEnough(*c)) return c;
        return std::nullopt;
    }

    static std::optional<int> parseUserTag(std::string const& text) {
        auto s = utils::string::trim(text);
        if (s.size() < 6 || !s.starts_with("<id:") || s.back() != '>') return std::nullopt;
        auto num = utils::numFromString<int>(s.substr(4, s.size() - 5));
        if (!num || num.unwrap() <= 0) return std::nullopt;
        return num.unwrap();
    }

    static std::string resolveTags(std::string const& text, std::unordered_map<int, KDLSiteUser> const& users) {
        std::string out;
        out.reserve(text.size());
        size_t pos = 0;
        while (pos < text.size()) {
            auto start = text.find("<id:", pos);
            if (start == std::string::npos) {
                out.append(text, pos, std::string::npos);
                break;
            }
            out.append(text, pos, start - pos);
            auto end = text.find('>', start + 4);
            if (end == std::string::npos) {
                out.append(text, start, std::string::npos);
                break;
            }
            auto idRes = utils::numFromString<int>(text.substr(start + 4, end - start - 4));
            if (idRes) {
                if (auto it = users.find(idRes.unwrap()); it != users.end() && !it->second.username.empty()) {
                    out += it->second.username;
                    pos = end + 1;
                    continue;
                }
            }
            out.append(text, start, end - start + 1);
            pos = end + 1;
        }
        return out;
    }

    bool init() {
        if (!Popup::init(POPUP_W, POPUP_H)) return false;

        this->setID("kdl-credits-popup"_spr);
        this->setTitle("K.D.L. Credits");

        auto center = m_mainLayer->getContentSize() / 2.0f;
        float listX = center.width - 5.0f;
        float listY = center.height - 10.0f;

        auto listBg = CCScale9Sprite::create("square02b_001.png");
        listBg->setContentSize({LIST_W + 10.0f, LIST_H + 10.0f});
        listBg->setColor({0, 0, 0});
        listBg->setOpacity(120);
        listBg->setPosition({listX, listY});
        listBg->setID("credits-list-bg");
        m_mainLayer->addChild(listBg);

        m_scroll = ScrollLayer::create({LIST_W, LIST_H});
        m_scroll->ignoreAnchorPointForPosition(false);
        m_scroll->setAnchorPoint({0.5f, 0.5f});
        m_scroll->setPosition({listX, listY});
        m_scroll->m_contentLayer->setAnchorPoint({0.0f, 0.0f});
        m_scroll->setID("credits-scroll");
        m_mainLayer->addChild(m_scroll);

        auto scrollbar = Scrollbar::create(m_scroll);
        scrollbar->setPosition({listX + LIST_W / 2.0f + 12.0f, listY});
        scrollbar->setID("credits-scrollbar");
        m_mainLayer->addChild(scrollbar);

        auto refreshSpr = CCSprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
        refreshSpr->setScale(0.55f);
        auto refreshBtn = CCMenuItemSpriteExtra::create(
            refreshSpr, this, menu_selector(KDLCreditsPopup::onRefresh)
        );
        refreshBtn->setPosition({POPUP_W - 22.0f, POPUP_H - 22.0f});
        refreshBtn->setID("refresh-credits-button");
        m_buttonMenu->addChild(refreshBtn);

        auto footer = Label::create(
            "Synced live from the-kdl.com/thanks.html - Tap a name to open profile",
            "chatFont.fnt"
        );
        footer->setScale(0.54f);
        footer->setColor({200, 200, 200});
        footer->setPosition({center.width, 16.0f});
        footer->setID("credits-footer-label");
        m_mainLayer->addChild(footer);

        m_loading = LoadingCircle::create();
        m_loading->setParentLayer(m_mainLayer);
        m_loading->setPosition({listX - m_mainLayer->getPositionX(), listY - m_mainLayer->getPositionY()});
        m_loading->setID("credits-loading-circle");
        m_loading->show();

        loadCredits();
        return true;
    }

    void onRefresh(CCObject*) {
        loadCredits();
    }

    void loadCredits() {
        int reqId = ++m_requestId;
        m_loading->setVisible(true);
        m_scroll->m_contentLayer->removeAllChildren();

        Ref<KDLCreditsPopup> self = this;

        std::thread([self, reqId] {
            auto thanksRes = web::WebRequest().getSync(KDL_THANKS_URL);
            auto usersRes = web::WebRequest().getSync(KDL_USERS_URL);

            std::unordered_map<int, KDLSiteUser> users;
            std::vector<KDLSiteUser> unlocked;

            if (usersRes.ok()) {
                if (auto jsonRes = usersRes.json(); jsonRes && jsonRes.unwrap().get<bool>("success").unwrapOr(false)) {
                    if (auto arr = jsonRes.unwrap()["users"].asArray(); arr) {
                        for (auto const& u : arr.unwrap()) {
                            KDLSiteUser user{
                                u.get<int>("id").unwrapOr(0),
                                u.get<std::string>("username").unwrapOr(""),
                                u.get<int>("unlocked").unwrapOr(0) == 1 || u.get<bool>("unlocked").unwrapOr(false),
                                u.get<std::string>("gradstart").unwrapOr(""),
                                u.get<std::string>("gradend").unwrapOr("")
                            };
                            if (user.id <= 0 || user.username.empty()) continue;
                            users[user.id] = user;
                            if (user.unlocked) unlocked.push_back(std::move(user));
                        }
                    }
                }
            }

            std::vector<KDLCreditSection> sections;
            bool thanksOk = false;
            bool hasUnlockedTab = false;

            if (thanksRes.ok()) {
                if (auto jsonRes = thanksRes.json(); jsonRes && jsonRes.unwrap().get<bool>("success").unwrapOr(false)) {
                    if (auto tabs = jsonRes.unwrap()["tabs"].asArray(); tabs) {
                        thanksOk = true;
                        for (auto const& tab : tabs.unwrap()) {
                            KDLCreditSection sec;
                            sec.title = tab.get<std::string>("name").unwrapOr("Credits");
                            if (utils::string::toLower(sec.title).find("unlocked") != std::string::npos) {
                                hasUnlockedTab = true;
                                sec.isUnlocked = true;
                            }

                            if (auto rows = tab["rows"].asArray(); rows) {
                                for (auto const& r : rows.unwrap()) {
                                    auto rawName = r.get<std::string>("name").unwrapOr("");
                                    auto rawDesc = r.get<std::string>("desc").unwrapOr("");
                                    if (utils::string::trim(rawName).empty() && utils::string::trim(rawDesc).empty()) {
                                        continue;
                                    }

                                    KDLCreditRow row;
                                    if (auto tagId = parseUserTag(rawName)) {
                                        if (auto it = users.find(*tagId); it != users.end()) {
                                            row.siteId = it->second.id;
                                            row.name = it->second.username;
                                            row.nameColor = userColor(it->second);
                                            row.unlocked = it->second.unlocked;
                                        }
                                    }
                                    if (row.name.empty()) {
                                        row.name = resolveTags(rawName, users);
                                    }
                                    row.desc = resolveTags(rawDesc, users);

                                    if (!row.name.empty()) {
                                        sec.rows.push_back(std::move(row));
                                    }
                                }
                            }

                            if (!sec.rows.empty()) {
                                sections.push_back(std::move(sec));
                            }
                        }
                    }
                }
            }

            if (!hasUnlockedTab && !unlocked.empty()) {
                std::sort(unlocked.begin(), unlocked.end(), [](KDLSiteUser const& a, KDLSiteUser const& b) {
                    return a.id < b.id;
                });

                KDLCreditSection sec;
                sec.title = "K.D.L. Unlocked";
                sec.isUnlocked = true;
                for (auto const& u : unlocked) {
                    sec.rows.push_back({u.id, u.username, "", userColor(u), true});
                }
                sections.push_back(std::move(sec));
            }

            bool ok = thanksOk || !sections.empty();

            Loader::get()->queueInMainThread([self, reqId, ok, sections = std::move(sections)] {
                if (reqId != self->m_requestId) return;
                self->m_loading->setVisible(false);

                if (!ok) {
                    self->showMessage(
                        "Failed to load credits from the-kdl.com.\nTap refresh to try again.",
                        {255, 130, 130}
                    );
                    Notification::create(
                        "Failed to load credits! Please try again later.",
                        NotificationIcon::Error
                    )->show();
                    return;
                }
                if (sections.empty()) {
                    self->showMessage("No credits found.", {210, 210, 210});
                    return;
                }

                self->populate(sections);
            });
        }).detach();
    }

    void showMessage(std::string const& text, ccColor3B color) {
        auto content = m_scroll->m_contentLayer;
        content->removeAllChildren();
        content->setContentSize({LIST_W, LIST_H});

        constexpr float scale = 0.70f;
        auto msg = Label::create(text, "chatFont.fnt");
        msg->setScale(scale);
        msg->setMaxWidth((LIST_W - 32.0f) / scale);
        msg->setBreakWords(true);
        msg->setAlignment(Label::Alignment::Center);
        msg->setColor(color);
        msg->setPosition({LIST_W / 2.0f, LIST_H / 2.0f});
        msg->setID("credits-status-message");
        content->addChild(msg);

        m_scroll->moveToTop();
    }

    void populate(std::vector<KDLCreditSection> const& sections) {
        auto content = m_scroll->m_contentLayer;
        content->removeAllChildren();

        constexpr float descScale = 0.62f;
        constexpr float padX = 12.0f;
        constexpr float padY = 6.0f;
        constexpr float nameRowH = 18.0f;
        constexpr float descGap = 3.0f;

        std::vector<std::pair<CCNode*, float>> rows;
        float totalH = 0.0f;
        int rowIdx = 0;

        for (auto const& sec : sections) {
            auto headerRow = CCNode::create();
            headerRow->setContentSize({LIST_W, HEADER_H});
            headerRow->setAnchorPoint({0.0f, 0.0f});

            auto headerBg = CCLayerColor::create(
                sec.isUnlocked ? ccc4(78, 28, 128, 155) : ccc4(0, 0, 0, 125),
                LIST_W, HEADER_H
            );
            headerRow->addChild(headerBg);

            auto header = CCLabelBMFont::create(sec.title.c_str(), "bigFont.fnt");
            header->limitLabelWidth(LIST_W - 95.0f, 0.46f, 0.16f);
            header->setPosition({LIST_W / 2.0f, HEADER_H / 2.0f});
            if (sec.isUnlocked) header->setColor({235, 200, 255});
            headerRow->addChild(header);

            if (sec.isUnlocked) {
                auto count = CCLabelBMFont::create(fmt::format("{}", sec.rows.size()).c_str(), "goldFont.fnt");
                count->setAnchorPoint({1.0f, 0.5f});
                count->setScale(0.45f);
                count->setPosition({LIST_W - 10.0f, HEADER_H / 2.0f});
                headerRow->addChild(count);
            }

            rows.push_back({headerRow, HEADER_H});
            totalH += HEADER_H;

            for (auto const& entry : sec.rows) {
                Label* descLbl = nullptr;
                float descH = 0.0f;
                if (!entry.desc.empty()) {
                    descLbl = Label::create(entry.desc, "chatFont.fnt");
                    descLbl->setScale(descScale);
                    descLbl->setMaxWidth((LIST_W - padX * 2.0f) / descScale);
                    descLbl->setBreakWords(true);
                    descLbl->setAlignment(Label::Alignment::Left);
                    descLbl->setColor({220, 220, 220});
                    descLbl->validate();
                    descH = std::max(10.0f, descLbl->getScaledContentSize().height);
                }

                float rowH = descLbl ? (padY * 2.0f + nameRowH + descGap + descH) : 30.0f;

                auto row = CCNode::create();
                row->setContentSize({LIST_W, rowH});
                row->setAnchorPoint({0.0f, 0.0f});

                ccColor4B bgCol = sec.isUnlocked
                    ? ccc4(52, 20, 82, rowIdx % 2 == 0 ? 75 : 45)
                    : ccc4(0, 0, 0, rowIdx % 2 == 0 ? 65 : 35);
                rowIdx++;

                row->addChild(CCLayerColor::create(bgCol, LIST_W, rowH));

                float nameY = descLbl ? (rowH - padY - nameRowH / 2.0f) : (rowH / 2.0f);
                bool showBadge = entry.unlocked && !sec.isUnlocked;
                float maxNameW = LIST_W - padX * 2.0f - (showBadge ? 62.0f : 0.0f);

                CCLabelBMFont* nameLbl = nullptr;
                if (entry.nameColor) {
                    nameLbl = CCLabelBMFont::create(entry.name.c_str(), "bigFont.fnt");
                    nameLbl->setColor(*entry.nameColor);
                    nameLbl->limitLabelWidth(maxNameW, 0.48f, 0.16f);
                } else {
                    nameLbl = CCLabelBMFont::create(entry.name.c_str(), "goldFont.fnt");
                    nameLbl->limitLabelWidth(maxNameW, 0.62f, 0.18f);
                }
                nameLbl->setAnchorPoint({0.0f, 0.5f});

                if (entry.siteId > 0) {
                    auto menu = CCMenu::create();
                    menu->setContentSize({LIST_W, rowH});
                    menu->setAnchorPoint({0.0f, 0.0f});
                    menu->setPosition({0.0f, 0.0f});

                    auto btn = CCMenuItemSpriteExtra::create(
                        nameLbl, this, menu_selector(KDLCreditsPopup::onOpenSiteProfile)
                    );
                    btn->setTag(entry.siteId);
                    btn->setAnchorPoint({0.0f, 0.5f});
                    btn->setPosition({padX, nameY});
                    menu->addChild(btn);
                    row->addChild(menu);
                } else {
                    nameLbl->setPosition({padX, nameY});
                    row->addChild(nameLbl);
                }

                if (showBadge) {
                    auto badge = Label::create("Unlocked", "chatFont.fnt");
                    badge->setScale(0.52f);
                    badge->setColor({210, 155, 255});
                    badge->setAnchorPoint({1.0f, 0.5f});
                    badge->setPosition({LIST_W - padX, nameY});
                    row->addChild(badge);
                }

                if (descLbl) {
                    descLbl->setAnchorPoint({0.0f, 1.0f});
                    descLbl->setPosition({padX, rowH - padY - nameRowH - descGap});
                    row->addChild(descLbl);
                }

                rows.push_back({row, rowH});
                totalH += rowH;
            }
        }

        float contentH = std::max(totalH, LIST_H);
        content->setContentSize({LIST_W, contentH});

        float y = contentH;
        for (auto& [node, h] : rows) {
            y -= h;
            node->setPosition({0.0f, y});
            content->addChild(node);
        }

        m_scroll->moveToTop();
    }

// btw keanan REALLY likes femboys ( expecially Glownick :3 )

    void onOpenSiteProfile(CCObject* sender) {
        int siteId = static_cast<CCNode*>(sender)->getTag();
        if (siteId > 0) {
            web::openLinkInBrowser(fmt::format("https://the-kdl.com/user/{}", siteId));
        }
    }

public:
    static KDLCreditsPopup* create() {
        auto ret = new KDLCreditsPopup();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};
