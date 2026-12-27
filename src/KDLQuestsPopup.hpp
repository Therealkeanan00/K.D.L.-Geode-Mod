#pragma once
#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/ui/Label.hpp>
#include <Geode/ui/Scrollbar.hpp>
#include <algorithm>
#include <cctype>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>
#include "KDLBackground.hpp"

using namespace geode::prelude;

#define KDL_QUESTS_API_BASE "https://the-kdl.com/api/quests/level"

struct KDLQuestItem {
    int id = 0;
    int slot = 0;
    std::string name;
    std::string description;
    int points = 0;
    int completions = 0;
};

class KDLQuestsPopup : public geode::Popup {
protected:
    static constexpr float POPUP_W = 400.0f;
    static constexpr float POPUP_H = 265.0f;
    static constexpr float LIST_W = 340.0f;
    static constexpr float LIST_H = 160.0f;
    static constexpr float CARD_PAD_X = 8.0f;
    static constexpr float CARD_GAP = 6.0f;

    int m_levelId = 0;
    std::string m_levelName;
    std::vector<std::string> m_lists;
    std::string m_levelRate;

    ScrollLayer* m_scroll = nullptr;
    LoadingCircle* m_loading = nullptr;
    CCLabelBMFont* m_summaryLabel = nullptr;
    int m_requestId = 0;

    static std::string urlEncode(std::string const& s) {
        std::string out;
        out.reserve(s.size() * 3);
        for (unsigned char c : s) {
            if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
                out.push_back(static_cast<char>(c));
            } else {
                out += fmt::format("%{:02X}", c);
            }
        }
        return out;
    }

    bool init(int levelId, std::string levelName, std::vector<std::string> lists, std::string levelRate) {
        if (!Popup::init(POPUP_W, POPUP_H)) return false;

        m_levelId = levelId;
        m_levelName = std::move(levelName);
        m_lists = std::move(lists);
        m_levelRate = std::move(levelRate);

        this->setID("kdl-quests-popup"_spr);
        this->setTitle("K.D.L. Quests");

        auto center = m_mainLayer->getContentSize() / 2.0f;
        float listX = center.width - 5.0f;
        float listY = 118.0f;

        auto levelLabel = CCLabelBMFont::create(m_levelName.c_str(), "bigFont.fnt");
        levelLabel->setAnchorPoint({0.0f, 0.5f});
        levelLabel->limitLabelWidth(LIST_W - 125.0f, 0.45f, 0.15f);
        levelLabel->setPosition({listX - LIST_W / 2.0f, 217.0f});
        levelLabel->setID("level-name-label");
        m_mainLayer->addChild(levelLabel);

        auto primaryList = m_lists.empty() ? std::string{} : formatKDLListName(m_lists.front());
        m_summaryLabel = CCLabelBMFont::create(primaryList.c_str(), "goldFont.fnt");
        m_summaryLabel->setAnchorPoint({1.0f, 0.5f});
        m_summaryLabel->limitLabelWidth(120.0f, 0.48f, 0.18f);
        m_summaryLabel->setPosition({listX + LIST_W / 2.0f, 217.0f});
        m_summaryLabel->setID("quests-summary-label");
        m_mainLayer->addChild(m_summaryLabel);

        auto listBg = CCScale9Sprite::create("square02b_001.png");
        listBg->setContentSize({LIST_W + 10.0f, LIST_H + 10.0f});
        listBg->setColor({0, 0, 0});
        listBg->setOpacity(120);
        listBg->setPosition({listX, listY});
        listBg->setID("quests-list-bg");
        m_mainLayer->addChild(listBg);

        m_scroll = ScrollLayer::create({LIST_W, LIST_H});
        m_scroll->ignoreAnchorPointForPosition(false);
        m_scroll->setAnchorPoint({0.5f, 0.5f});
        m_scroll->setPosition({listX, listY});
        m_scroll->m_contentLayer->setAnchorPoint({0.0f, 0.0f});
        m_scroll->setID("quests-scroll");
        m_mainLayer->addChild(m_scroll);

        auto scrollbar = Scrollbar::create(m_scroll);
        scrollbar->setPosition({listX + LIST_W / 2.0f + 12.0f, listY});
        scrollbar->setID("quests-scrollbar");
        m_mainLayer->addChild(scrollbar);

        auto refreshSpr = CCSprite::createWithSpriteFrameName("GJ_updateBtn_001.png");
        refreshSpr->setScale(0.55f);
        auto refreshBtn = CCMenuItemSpriteExtra::create(
            refreshSpr, this, menu_selector(KDLQuestsPopup::onRefresh)
        );
        refreshBtn->setPosition({POPUP_W - 22.0f, POPUP_H - 22.0f});
        refreshBtn->setID("refresh-quests-button");
        m_buttonMenu->addChild(refreshBtn);

        auto footer = Label::create(
            "Display only - Claim quests when submitting a record on the-kdl.com",
            "chatFont.fnt"
        );
        footer->setScale(0.56f);
        footer->setColor({205, 205, 205});
        footer->setPosition({center.width, 19.0f});
        footer->setID("quests-footer-label");
        m_mainLayer->addChild(footer);

        m_loading = LoadingCircle::create();
        m_loading->setParentLayer(m_mainLayer);
        m_loading->setPosition({listX - m_mainLayer->getPositionX(), listY - m_mainLayer->getPositionY()});
        m_loading->setID("quests-loading-circle");
        m_loading->show();

        loadQuests();
        return true;
    }

    void onRefresh(CCObject*) {
        loadQuests();
    }

    void loadQuests() {
        int reqId = ++m_requestId;
        m_loading->setVisible(true);
        m_scroll->m_contentLayer->removeAllChildren();

        int levelId = m_levelId;
        std::string levelName = m_levelName;
        std::vector<std::string> lists = m_lists;
        Ref<KDLQuestsPopup> self = this;

        std::thread([self, reqId, levelId, levelName = std::move(levelName), lists = std::move(lists)] {
            std::vector<std::string> queryLists;
            bool onlyUnverified = !lists.empty();
            for (auto const& l : lists) {
                if (l.find("unverif") == std::string::npos) {
                    onlyUnverified = false;
                    queryLists.push_back(l);
                }
            }

            std::vector<KDLQuestItem> quests;
            std::unordered_set<int> seenIds;
            int errorCode = 0;
            int totalSlots = 3;

            auto parseResponse = [&](web::WebResponse const& res) {
                if (!res.ok()) {
                    errorCode = res.code();
                    return;
                }
                auto jsonRes = res.json();
                if (!jsonRes || !jsonRes.unwrap().get<bool>("success").unwrapOr(false)) {
                    errorCode = 500;
                    return;
                }
                auto levelsArr = jsonRes.unwrap()["levels"].asArray();
                if (!levelsArr) return;

                for (auto const& lvl : levelsArr.unwrap()) {
                    totalSlots = lvl.get<int>("slots").unwrapOr(totalSlots);
                    auto questsArr = lvl["quests"].asArray();
                    if (!questsArr) continue;
                    for (auto const& q : questsArr.unwrap()) {
                        int qid = q.get<int>("id").unwrapOr(0);
                        if (qid > 0 && !seenIds.insert(qid).second) continue;

                        quests.push_back({
                            qid,
                            q.get<int>("slot").unwrapOr(0),
                            q.get<std::string>("name").unwrapOr("Unnamed Quest"),
                            q.get<std::string>("description").unwrapOr(""),
                            q.get<int>("points").unwrapOr(0),
                            q.get<int>("completions").unwrapOr(0)
                        });
                    }
                }
            };

            if (!onlyUnverified) {
                if (!queryLists.empty()) {
                    for (auto const& l : queryLists) {
                        auto url = fmt::format("{}?list={}&id={}", KDL_QUESTS_API_BASE, urlEncode(l), levelId);
                        parseResponse(web::WebRequest().getSync(url));
                    }
                } else if (!levelName.empty()) {
                    auto url = fmt::format("{}?name={}", KDL_QUESTS_API_BASE, urlEncode(levelName));
                    parseResponse(web::WebRequest().getSync(url));
                }
            }

            std::sort(quests.begin(), quests.end(), [](KDLQuestItem const& a, KDLQuestItem const& b) {
                return a.slot != b.slot ? a.slot < b.slot : a.id < b.id;
            });

            Loader::get()->queueInMainThread([self, reqId, errorCode, onlyUnverified, totalSlots, quests = std::move(quests)] {
                if (reqId != self->m_requestId) return;
                self->m_loading->setVisible(false);

                if (errorCode != 0 && quests.empty()) {
                    self->showMessage(
                        fmt::format("Failed to load quests ({}).\nPlease try again later.", errorCode),
                        {255, 130, 130}
                    );
                    return;
                }
                if (onlyUnverified) {
                    self->showMessage(
                        "No quests available.\nQuests are only available for verified K.D.L. levels.",
                        {210, 210, 210}
                    );
                    return;
                }
                if (quests.empty()) {
                    self->showMessage("No quests have been added for this level yet.", {210, 210, 210});
                    return;
                }

                self->populateQuests(quests, totalSlots);
            });
        }).detach();
    }

    void showMessage(std::string const& text, ccColor3B color) {
        auto content = m_scroll->m_contentLayer;
        content->removeAllChildren();
        content->setContentSize({LIST_W, LIST_H});

        constexpr float scale = 0.72f;
        auto msg = Label::create(text, "chatFont.fnt");
        msg->setScale(scale);
        msg->setMaxWidth((LIST_W - 36.0f) / scale);
        msg->setBreakWords(true);
        msg->setAlignment(Label::Alignment::Center);
        msg->setColor(color);
        msg->setPosition({LIST_W / 2.0f, LIST_H / 2.0f});
        msg->setID("quests-status-message");
        content->addChild(msg);

        m_scroll->moveToTop();
    }

    void populateQuests(std::vector<KDLQuestItem> const& quests, int totalSlots) {
        auto content = m_scroll->m_contentLayer;
        content->removeAllChildren();

        int totalPts = 0;
        for (auto const& q : quests) totalPts += q.points;

        auto summary = fmt::format("{} {} (+{} pts)", quests.size(), quests.size() == 1 ? "Quest" : "Quests", totalPts);
        m_summaryLabel->setString(summary.c_str());
        m_summaryLabel->limitLabelWidth(135.0f, 0.46f, 0.18f);

        float cardW = LIST_W - CARD_PAD_X * 2.0f;
        constexpr float descScale = 0.68f;
        constexpr float metaScale = 0.54f;
        constexpr float headerH = 22.0f;
        constexpr float footerH = 16.0f;
        constexpr float topPad = 7.0f;
        constexpr float bottomPad = 6.0f;
        constexpr float midGap = 4.0f;

        float iconH = 13.5f;
        if (auto frame = CCSpriteFrameCache::get()->spriteFrameByName("difficulty_10_btn_001.png")) {
            iconH = frame->getOriginalSize().height * 0.30f;
        }

        std::vector<std::pair<CCNode*, float>> cards;
        cards.reserve(quests.size());
        float totalH = CARD_GAP;
        bool godlike = isKDLGodlikeRate(m_levelRate);

        for (size_t i = 0; i < quests.size(); ++i) {
            auto const& q = quests[i];

            auto desc = Label::create(
                q.description.empty() ? "No additional description provided." : q.description,
                "chatFont.fnt"
            );
            desc->setScale(descScale);
            desc->setMaxWidth((cardW - 20.0f) / descScale);
            desc->setBreakWords(true);
            desc->setAlignment(Label::Alignment::Left);
            desc->setColor(q.description.empty() ? ccColor3B{165, 165, 165} : ccColor3B{235, 235, 235});
            desc->validate();
            float descH = std::max(12.0f, desc->getScaledContentSize().height);

            float cardH = topPad + headerH + midGap + descH + midGap + footerH + bottomPad;

            auto card = CCNode::create();
            card->setContentSize({cardW, cardH});
            card->setAnchorPoint({0.0f, 0.0f});
            card->setID(fmt::format("quest-card-{}", i + 1));

            auto cardBg = CCScale9Sprite::create("square02b_001.png");
            cardBg->setContentSize({cardW, cardH});
            cardBg->setColor({0, 0, 0});
            cardBg->setOpacity(i % 2 == 0 ? 95 : 65);
            cardBg->setPosition({cardW / 2.0f, cardH / 2.0f});
            cardBg->setID("card-bg");
            card->addChild(cardBg);

            float headerY = cardH - topPad - headerH / 2.0f;
            int slotNum = q.slot > 0 ? q.slot : static_cast<int>(i + 1);

            auto slotLbl = CCLabelBMFont::create(fmt::format("#{}", slotNum).c_str(), "bigFont.fnt");
            slotLbl->setColor({255, 200, 50});
            slotLbl->setAnchorPoint({0.0f, 0.5f});
            slotLbl->setScale(0.48f);
            slotLbl->setPosition({10.0f, headerY});
            slotLbl->setID("quest-slot");
            card->addChild(slotLbl);

            CCNode* ptsIcon = CCSprite::create("KDL_diffIcon_10_btn_001.png"_spr);
            if (!ptsIcon) ptsIcon = CCSprite::createWithSpriteFrameName("difficulty_10_btn_001.png");
            float ptsRight = cardW - 10.0f;
            if (ptsIcon) {
                ptsIcon->setScale(iconH / ptsIcon->getContentHeight());
                ptsIcon->setPosition({cardW - 16.0f, headerY});
                ptsIcon->setID("quest-points-icon");
                if (godlike) applyKDLGodlikeFire(ptsIcon);
                card->addChild(ptsIcon);
                ptsRight = godlike ? (cardW - 30.0f) : (cardW - 28.0f);
            }

            auto ptsLbl = CCLabelBMFont::create(fmt::format("+{} pts", q.points).c_str(), "goldFont.fnt");
            ptsLbl->setAnchorPoint({1.0f, 0.5f});
            ptsLbl->setScale(0.50f);
            ptsLbl->setPosition({ptsRight, headerY});
            ptsLbl->setID("quest-points");
            card->addChild(ptsLbl);

            float titleLeft = 34.0f;
            float titleMaxW = std::max(80.0f, ptsRight - ptsLbl->getScaledContentWidth() - 10.0f - titleLeft);
            auto nameLbl = CCLabelBMFont::create(q.name.c_str(), "bigFont.fnt");
            nameLbl->setAnchorPoint({0.0f, 0.5f});
            nameLbl->limitLabelWidth(titleMaxW, 0.48f, 0.18f);
            nameLbl->setPosition({titleLeft, headerY});
            nameLbl->setID("quest-name");
            card->addChild(nameLbl);

            auto divider = CCLayerColor::create(ccc4(255, 255, 255, 28), cardW - 20.0f, 1.0f);
            divider->setPosition({10.0f, cardH - topPad - headerH});
            card->addChild(divider);

            desc->setAnchorPoint({0.0f, 1.0f});
            desc->setPosition({10.0f, cardH - topPad - headerH - midGap});
            desc->setID("quest-description");
            card->addChild(desc);

            float footerY = bottomPad + footerH / 2.0f;
            auto compLbl = Label::create(
                fmt::format("{} {} completed this", q.completions, q.completions == 1 ? "player has" : "players have"),
                "chatFont.fnt"
            );
            compLbl->setScale(metaScale);
            compLbl->setColor({175, 175, 175});
            compLbl->setAnchorPoint({0.0f, 0.5f});
            compLbl->setPosition({10.0f, footerY});
            compLbl->setID("quest-completions");
            card->addChild(compLbl);

            auto slotMeta = totalSlots > 0
                ? fmt::format("Slot {}/{}", slotNum, totalSlots)
                : fmt::format("Slot {}", slotNum);
            auto slotMetaLbl = Label::create(slotMeta, "chatFont.fnt");
            slotMetaLbl->setScale(metaScale);
            slotMetaLbl->setColor({155, 155, 185});
            slotMetaLbl->setAnchorPoint({1.0f, 0.5f});
            slotMetaLbl->setPosition({cardW - 10.0f, footerY});
            slotMetaLbl->setID("quest-slot-meta");
            card->addChild(slotMetaLbl);

            cards.push_back({card, cardH});
            totalH += cardH + CARD_GAP;
        }

        float contentH = std::max(totalH, LIST_H);
        content->setContentSize({LIST_W, contentH});

        float y = contentH - CARD_GAP;
        for (auto& [node, h] : cards) {
            y -= h;
            node->setPosition({CARD_PAD_X, y});
            content->addChild(node);
            y -= CARD_GAP;
        }

        m_scroll->moveToTop();
    }

public:
    static KDLQuestsPopup* create(
        int levelId,
        std::string levelName,
        std::vector<std::string> lists,
        std::string levelRate = ""
    ) {
        auto ret = new KDLQuestsPopup();
        if (ret->init(levelId, std::move(levelName), std::move(lists), std::move(levelRate))) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};
