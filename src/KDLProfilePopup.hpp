#pragma once
#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/ui/Label.hpp>
#include <Geode/ui/Scrollbar.hpp>
#include <algorithm>
#include <future>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>

using namespace geode::prelude;

#define KDL_PROFILE_USER_URL "https://the-kdl.com/api/user/"
#define KDL_PROFILE_USERS_URL "https://the-kdl.com/api/users/all"
#define KDL_PROFILE_LB_URL "https://the-kdl.com/api/lleaderboard"
#define KDL_PROFILE_LIST_URL "https://the-kdl.com/api/list/all"
#define KDL_PROFILE_PACKS_URL "https://the-kdl.com/api/packs/completions"
#define KDL_PROFILE_PTS_URL "https://the-kdl.com/api/listpoints/"

struct KDLProfileData {
    int siteId = 0;
    std::string username;
    int rank = 0;
    int points = -1;
    int followers = 0;
    int following = 0;
    std::string country;
    std::string hardest;
    int verified = 0;
    int firstVictors = 0;
    int packs = 0;
    std::string bio;
    std::optional<ccColor3B> nameColor;
};

class KDLProfilePopup : public geode::Popup {
protected:
    static constexpr float POPUP_W = 420.0f;
    static constexpr float POPUP_H = 278.0f;
    static constexpr float PANEL_W = 388.0f;
    static constexpr float PANEL_H = 198.0f;

    KDLProfileData m_initial;
    CCNode* m_content = nullptr;
    CCLabelBMFont* m_nameLabel = nullptr;
    LoadingCircle* m_loading = nullptr;
    int m_requestId = 0;

    static std::optional<ccColor3B> parseHex(std::string const& hex) {
        if (hex.size() != 7 || hex[0] != '#') return std::nullopt;
        auto r = utils::numFromString<int>(hex.substr(1, 2), 16);
        auto g = utils::numFromString<int>(hex.substr(3, 2), 16);
        auto b = utils::numFromString<int>(hex.substr(5, 2), 16);
        if (!r || !g || !b) return std::nullopt;
        ccColor3B c{
            static_cast<GLubyte>(std::clamp(r.unwrap(), 0, 255)),
            static_cast<GLubyte>(std::clamp(g.unwrap(), 0, 255)),
            static_cast<GLubyte>(std::clamp(b.unwrap(), 0, 255))
        };
        if (0.299f * c.r + 0.587f * c.g + 0.114f * c.b < 65.0f) return std::nullopt;
        return c;
    }

    static std::string countryFromCode(std::string const& raw) {
        auto code = utils::string::toUpper(utils::string::trim(raw));
        if (code.empty()) return "";

        static const std::unordered_map<std::string, char const*> names = {
            {"US", "United States"}, {"GB", "United Kingdom"}, {"UK", "United Kingdom"},
            {"CA", "Canada"}, {"AU", "Australia"}, {"NZ", "New Zealand"},
            {"DE", "Germany"}, {"FR", "France"}, {"ES", "Spain"},
            {"IT", "Italy"}, {"PT", "Portugal"}, {"NL", "Netherlands"},
            {"BE", "Belgium"}, {"CH", "Switzerland"}, {"AT", "Austria"},
            {"SE", "Sweden"}, {"NO", "Norway"}, {"FI", "Finland"},
            {"DK", "Denmark"}, {"IE", "Ireland"}, {"PL", "Poland"},
            {"CZ", "Czechia"}, {"SK", "Slovakia"}, {"HU", "Hungary"},
            {"RO", "Romania"}, {"BG", "Bulgaria"}, {"GR", "Greece"},
            {"UA", "Ukraine"}, {"RU", "Russia"}, {"TR", "Turkey"},
            {"BR", "Brazil"}, {"MX", "Mexico"}, {"AR", "Argentina"},
            {"CL", "Chile"}, {"CO", "Colombia"}, {"PE", "Peru"},
            {"JP", "Japan"}, {"KR", "South Korea"}, {"CN", "China"},
            {"TW", "Taiwan"}, {"HK", "Hong Kong"}, {"PH", "Philippines"},
            {"ID", "Indonesia"}, {"MY", "Malaysia"}, {"SG", "Singapore"},
            {"TH", "Thailand"}, {"VN", "Vietnam"}, {"IN", "India"},
            {"IL", "Israel"}, {"SA", "Saudi Arabia"}, {"AE", "UAE"},
            {"ZA", "South Africa"}, {"EG", "Egypt"}, {"IS", "Iceland"},
            {"HR", "Croatia"}, {"RS", "Serbia"}, {"SI", "Slovenia"},
            {"LT", "Lithuania"}, {"LV", "Latvia"}, {"EE", "Estonia"}
        };
        if (auto it = names.find(code); it != names.end()) return it->second;
        return code;
    }

    bool init(KDLProfileData initial) {
        if (!Popup::init(POPUP_W, POPUP_H)) return false;

        m_initial = std::move(initial);

        this->setID("kdl-profile-popup"_spr);
        this->setTitle("K.D.L. Profile");

        auto center = m_mainLayer->getContentSize() / 2.0f;
        float panelY = 114.0f;

        m_nameLabel = CCLabelBMFont::create(
            m_initial.username.empty() ? "Unknown" : m_initial.username.c_str(),
            "bigFont.fnt"
        );
        m_nameLabel->limitLabelWidth(PANEL_W - 20.0f, 0.54f, 0.18f);
        m_nameLabel->setPosition({center.width, 227.0f});
        m_nameLabel->setID("profile-username-label");
        m_mainLayer->addChild(m_nameLabel);

        auto panelBg = CCScale9Sprite::create("square02b_001.png");
        panelBg->setContentSize({PANEL_W, PANEL_H});
        panelBg->setColor({0, 0, 0});
        panelBg->setOpacity(125);
        panelBg->setPosition({center.width, panelY});
        panelBg->setID("profile-panel-bg");
        m_mainLayer->addChild(panelBg);

        m_content = CCNode::create();
        m_content->setContentSize({PANEL_W, PANEL_H});
        m_content->setAnchorPoint({0.5f, 0.5f});
        m_content->setPosition({center.width, panelY});
        m_content->setID("profile-content");
        m_mainLayer->addChild(m_content);

        auto refreshSpr = CCSprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
        refreshSpr->setScale(0.55f);
        auto refreshBtn = CCMenuItemSpriteExtra::create(
            refreshSpr, this, menu_selector(KDLProfilePopup::onRefresh)
        );
        refreshBtn->setPosition({POPUP_W - 22.0f, POPUP_H - 22.0f});
        refreshBtn->setID("refresh-profile-button");
        m_buttonMenu->addChild(refreshBtn);

        m_loading = LoadingCircle::create();
        m_loading->setParentLayer(m_mainLayer);
        m_loading->setPosition({center.width - m_mainLayer->getPositionX(), panelY - m_mainLayer->getPositionY()});
        m_loading->setID("profile-loading-circle");
        m_loading->show();

        loadProfile();
        return true;
    }

    void onRefresh(CCObject*) {
        loadProfile();
    }

    void loadProfile() {
        int reqId = ++m_requestId;
        m_loading->setVisible(true);
        m_content->removeAllChildren();

        KDLProfileData seed = m_initial;
        Ref<KDLProfilePopup> self = this;

        std::thread([self, reqId, seed = std::move(seed)]() mutable {
            int siteId = seed.siteId;

            if (siteId <= 0 && !seed.username.empty()) {
                if (auto res = web::WebRequest().getSync(KDL_PROFILE_USERS_URL); res.ok()) {
                    if (auto j = res.json(); j) {
                        if (auto arr = j.unwrap()["users"].asArray(); arr) {
                            auto target = utils::string::toLower(seed.username);
                            for (auto const& u : arr.unwrap()) {
                                auto uname = u.get<std::string>("username").unwrapOr("");
                                if (utils::string::toLower(uname) == target) {
                                    siteId = u.get<int>("id").unwrapOr(0);
                                    break;
                                }
                            }
                        }
                    }
                }
            }

            if (siteId <= 0) {
                Loader::get()->queueInMainThread([self, reqId] {
                    if (reqId != self->m_requestId) return;
                    self->m_loading->setVisible(false);
                    self->showMessage("Could not find this player's K.D.L. profile.", {255, 130, 130});
                });
                return;
            }

            bool needLeaderboard = (seed.rank <= 0 || seed.points < 0 || seed.hardest.empty());

            auto userFut = std::async(std::launch::async, [siteId] {
                return web::WebRequest().getSync(fmt::format("{}{}", KDL_PROFILE_USER_URL, siteId));
            });
            auto followFut = std::async(std::launch::async, [siteId] {
                return web::WebRequest().getSync(fmt::format("{}{}/follow", KDL_PROFILE_USER_URL, siteId));
            });
            auto listFut = std::async(std::launch::async, [] {
                return web::WebRequest().getSync(KDL_PROFILE_LIST_URL);
            });
            auto packsFut = std::async(std::launch::async, [] {
                return web::WebRequest().getSync(KDL_PROFILE_PACKS_URL);
            });
            std::future<web::WebResponse> lbFut;
            if (needLeaderboard) {
                lbFut = std::async(std::launch::async, [] {
                    return web::WebRequest().getSync(KDL_PROFILE_LB_URL);
                });
            }

            auto userRes = userFut.get();
            auto followRes = followFut.get();
            auto listRes = listFut.get();
            auto packsRes = packsFut.get();

            KDLProfileData data = seed;
            data.siteId = siteId;
            int errorCode = 0;

            if (!userRes.ok()) {
                errorCode = userRes.code();
            } else if (auto j = userRes.json(); !j || !j.unwrap().get<bool>("success").unwrapOr(false)) {
                errorCode = 500;
            } else {
                auto const& u = j.unwrap()["user"];
                if (auto uname = u.get<std::string>("username").unwrapOr(""); !uname.empty()) {
                    data.username = std::move(uname);
                }
                data.country = countryFromCode(u.get<std::string>("country").unwrapOr(""));
                data.bio = utils::string::trim(u.get<std::string>("bio").unwrapOr(""));
                data.nameColor = parseHex(u.get<std::string>("gradstart").unwrapOr(""));
                if (!data.nameColor) {
                    data.nameColor = parseHex(u.get<std::string>("gradend").unwrapOr(""));
                }
            }

            if (errorCode == 0) {
                if (followRes.ok()) {
                    if (auto j = followRes.json(); j && j.unwrap().get<bool>("success").unwrapOr(false)) {
                        data.followers = j.unwrap().get<int>("followers").unwrapOr(0);
                        data.following = j.unwrap().get<int>("following").unwrapOr(0);
                    }
                }

                if (listRes.ok()) {
                    if (auto j = listRes.json(); j) {
                        if (auto arr = j.unwrap()["levels"].asArray(); arr) {
                            for (auto const& lvl : arr.unwrap()) {
                                if (lvl.get<int>("verifiedBy").unwrapOr(-1) == siteId) ++data.verified;
                                if (lvl.get<int>("victor").unwrapOr(-1) == siteId) ++data.firstVictors;
                            }
                        }
                    }
                }

                if (packsRes.ok()) {
                    if (auto j = packsRes.json(); j && j.unwrap().get<bool>("success").unwrapOr(false)) {
                        auto const& comps = j.unwrap()["completions"];
                        if (comps.isObject()) {
                            for (auto const& val : comps) {
                                if (auto arr = val.asArray(); arr) {
                                    for (auto const& uid : arr.unwrap()) {
                                        if (uid.asInt().unwrapOr(-1) == siteId) {
                                            ++data.packs;
                                            break;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                if (needLeaderboard) {
                    auto lbRes = lbFut.get();
                    if (lbRes.ok()) {
                        if (auto j = lbRes.json(); j) {
                            if (auto arr = j.unwrap().asArray(); arr) {
                                int idx = 1;
                                for (auto const& row : arr.unwrap()) {
                                    if (row.get<int>("siteID").unwrapOr(0) == siteId) {
                                        data.rank = idx;
                                        data.points = row.get<int>("points").unwrapOr(0);
                                        data.hardest = row.get<std::string>("hardest").unwrapOr("");
                                        break;
                                    }
                                    ++idx;
                                }
                            }
                        }
                    }
                }

                if (data.points < 0) {
                    if (auto ptsRes = web::WebRequest().getSync(fmt::format("{}{}", KDL_PROFILE_PTS_URL, siteId)); ptsRes.ok()) {
                        if (auto j = ptsRes.json(); j) {
                            if (auto n = j.unwrap().asInt(); n) data.points = static_cast<int>(n.unwrap());
                        }
                    }
                    if (data.points < 0) data.points = 0;
                }
            }

            Loader::get()->queueInMainThread([self, reqId, errorCode, data = std::move(data)] {
                if (reqId != self->m_requestId) return;
                self->m_loading->setVisible(false);

                if (errorCode != 0) {
                    self->showMessage(
                        fmt::format("Failed to load profile ({}).\nTap refresh to try again.", errorCode),
                        {255, 130, 130}
                    );
                    return;
                }

                self->populate(data);
            });
        }).detach();
    }

    void showMessage(std::string const& text, ccColor3B color) {
        m_content->removeAllChildren();

        constexpr float scale = 0.72f;
        auto msg = Label::create(text, "chatFont.fnt");
        msg->setScale(scale);
        msg->setMaxWidth((PANEL_W - 36.0f) / scale);
        msg->setBreakWords(true);
        msg->setAlignment(Label::Alignment::Center);
        msg->setColor(color);
        msg->setPosition({PANEL_W / 2.0f, PANEL_H / 2.0f});
        msg->setID("profile-status-message");
        m_content->addChild(msg);
    }

    CCNode* makeBox(float w, float h) {
        auto box = CCNode::create();
        box->setContentSize({w, h});
        box->setAnchorPoint({0.0f, 0.0f});

        auto bg = CCScale9Sprite::create("square02b_001.png");
        bg->setContentSize({w, h});
        bg->setColor({0, 0, 0});
        bg->setOpacity(90);
        bg->setPosition({w / 2.0f, h / 2.0f});
        box->addChild(bg);

        return box;
    }

    void addStatBox(
        float x, float y, float w, float h,
        std::string const& title,
        std::string const& value,
        ccColor3B valueColor = {245, 245, 245}
    ) {
        auto box = makeBox(w, h);
        box->setPosition({x, y});

        auto titleLbl = Label::create(title, "chatFont.fnt");
        titleLbl->setScale(0.46f);
        titleLbl->setColor({195, 175, 215});
        titleLbl->setAnchorPoint({0.0f, 1.0f});
        titleLbl->setPosition({10.0f, h - 3.0f});
        box->addChild(titleLbl);

        bool missing = value.empty() || value == "—";
        auto valLbl = Label::create(missing ? "—" : value, "chatFont.fnt");
        valLbl->setColor(missing ? ccColor3B{150, 150, 150} : valueColor);
        valLbl->setAnchorPoint({0.0f, 0.5f});
        valLbl->setLimitLabelWidth(w - 18.0f, 0.64f, 0.30f);
        valLbl->setPosition({10.0f, 9.5f});
        box->addChild(valLbl);

        m_content->addChild(box);
    }

    void populate(KDLProfileData const& data) {
        m_content->removeAllChildren();

        if (!data.username.empty()) {
            m_nameLabel->setString(data.username.c_str());
            m_nameLabel->limitLabelWidth(PANEL_W - 20.0f, 0.54f, 0.18f);
        }
        m_nameLabel->setColor(data.nameColor.value_or(ccColor3B{255, 255, 255}));

        constexpr float padX = 8.0f;
        constexpr float padBottom = 6.0f;
        constexpr float colGap = 6.0f;
        constexpr float rowGap = 4.0f;
        constexpr float rowH = 26.0f;
        constexpr float summaryH = 22.0f;
        constexpr float descBoxH = 70.0f;

        float fullW = PANEL_W - padX * 2.0f;
        float colW = (fullW - colGap) / 2.0f;
        float xL = padX;
        float xR = padX + colW + colGap;

        float yDesc = padBottom;
        float ySummary = yDesc + descBoxH + rowGap;
        float yRow2 = ySummary + summaryH + rowGap;
        float yRow1 = yRow2 + rowH + rowGap;
        float yRow0 = yRow1 + rowH + rowGap;

        ccColor3B rankColor = {245, 245, 245};
        if (data.rank == 1) rankColor = {255, 200, 50};
        else if (data.rank == 2) rankColor = {215, 215, 215};
        else if (data.rank == 3) rankColor = {210, 140, 70};

        std::string rankText = data.rank > 0 ? fmt::format("#{}", data.rank) : "—";
        std::string ptsText = fmt::format("{} PTS", std::max(0, data.points));
        std::string followText = fmt::format("Followers: {} · Following: {}", data.followers, data.following);
        std::string countryText = data.country.empty() ? "—" : data.country;
        std::string hardestText = data.hardest.empty() ? "—" : data.hardest;

        addStatBox(xL, yRow0, colW, rowH, "Rank", rankText, rankColor);
        addStatBox(xR, yRow0, colW, rowH, "Points", ptsText, {255, 215, 90});
        addStatBox(xL, yRow1, colW, rowH, "Followers & Following", followText);
        addStatBox(xR, yRow1, colW, rowH, "Country", countryText);
        addStatBox(xL, yRow2, fullW, rowH, "Hardest", hardestText);

        auto summaryBox = makeBox(fullW, summaryH);
        summaryBox->setPosition({xL, ySummary});
        auto summaryLbl = Label::create(
            fmt::format("Verified: {}   ·   1st Victors: {}   ·   Packs: {}", data.verified, data.firstVictors, data.packs),
            "chatFont.fnt"
        );
        summaryLbl->setColor({235, 235, 245});
        summaryLbl->setLimitLabelWidth(fullW - 18.0f, 0.62f, 0.30f);
        summaryLbl->setPosition({fullW / 2.0f, summaryH / 2.0f});
        summaryBox->addChild(summaryLbl);
        m_content->addChild(summaryBox);

        auto descBox = makeBox(fullW, descBoxH);
        descBox->setPosition({xL, yDesc});

        auto descTitle = Label::create("Description", "chatFont.fnt");
        descTitle->setScale(0.46f);
        descTitle->setColor({195, 175, 215});
        descTitle->setAnchorPoint({0.0f, 1.0f});
        descTitle->setPosition({10.0f, descBoxH - 3.0f});
        descBox->addChild(descTitle);

        constexpr float scrollW = 342.0f;
        constexpr float scrollH = 51.0f;
        constexpr float bioScale = 0.60f;

        auto scroll = ScrollLayer::create({scrollW, scrollH});
        scroll->ignoreAnchorPointForPosition(false);
        scroll->setAnchorPoint({0.5f, 0.5f});
        scroll->setPosition({10.0f + scrollW / 2.0f, 5.0f + scrollH / 2.0f});
        scroll->m_contentLayer->setAnchorPoint({0.0f, 0.0f});
        scroll->setID("profile-bio-scroll");
        descBox->addChild(scroll);

        bool noBio = data.bio.empty();
        auto bioLbl = Label::create(noBio ? "—" : data.bio, "chatFont.fnt");
        bioLbl->setScale(bioScale);
        bioLbl->setMaxWidth((scrollW - 6.0f) / bioScale);
        bioLbl->setBreakWords(true);
        bioLbl->setAlignment(Label::Alignment::Left);
        bioLbl->setColor(noBio ? ccColor3B{150, 150, 150} : ccColor3B{235, 235, 235});
        bioLbl->validate();

        float textH = std::max(12.0f, bioLbl->getScaledContentSize().height);
        float contentH = std::max(scrollH, textH + 6.0f);
        scroll->m_contentLayer->setContentSize({scrollW, contentH});

        bioLbl->setAnchorPoint({0.0f, 1.0f});
        bioLbl->setPosition({2.0f, contentH - 2.0f});
        scroll->m_contentLayer->addChild(bioLbl);
        scroll->moveToTop();

        if (contentH > scrollH + 1.0f) {
            auto bar = Scrollbar::create(scroll);
            bar->setPosition({fullW - 9.0f, 5.0f + scrollH / 2.0f});
            bar->setID("profile-bio-scrollbar");
            descBox->addChild(bar);
        }

        m_content->addChild(descBox);
    }

public:
    static KDLProfilePopup* create(KDLProfileData initial) {
        auto ret = new KDLProfilePopup();
        if (ret->init(std::move(initial))) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};
