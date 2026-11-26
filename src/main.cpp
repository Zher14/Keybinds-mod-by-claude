#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>
#include <map>
#include <set>
#include <array>
#include <vector>

using namespace geode::prelude;

enum class Act { Jump1, Jump2, Left, Right, Restart, Pause, Practice, Checkpoint, RemoveCP };

struct ActDef {
    Act act;
    const char* id;
    const char* label;
    bool holdable;
    float dx, dy;
};

static const ActDef ACTS[] = {
    {Act::Jump1,      "jump1",      "J1", true,  0.90f, 0.22f},
    {Act::Jump2,      "jump2",      "J2", true,  0.90f, 0.48f},
    {Act::Left,       "left",       "<",  true,  0.07f, 0.22f},
    {Act::Right,      "right",      ">",  true,  0.19f, 0.22f},
    {Act::Restart,    "restart",    "R",  false, 0.50f, 0.92f},
    {Act::Pause,      "pause",      "II", false, 0.58f, 0.92f},
    {Act::Practice,   "practice",   "P",  false, 0.42f, 0.92f},
    {Act::Checkpoint, "checkpoint", "+",  false, 0.34f, 0.92f},
    {Act::RemoveCP,   "removecp",   "-",  false, 0.26f, 0.92f},
};
static constexpr size_t ACT_COUNT = sizeof(ACTS) / sizeof(ACTS[0]);

static void doAction(Act a, bool down) {
    auto pl = PlayLayer::get();
    if (!pl) return;
    switch (a) {
        case Act::Jump1: pl->handleButton(down, 1, true); break;
        case Act::Jump2: pl->handleButton(down, 1, false); break;
        case Act::Left:  pl->handleButton(down, 2, true); break;
        case Act::Right: pl->handleButton(down, 3, true); break;
        case Act::Restart:  if (down) pl->resetLevel(); break;
        case Act::Pause:    if (down) pl->pauseGame(false); break;
        case Act::Practice: if (down) pl->togglePracticeMode(!pl->m_isPracticeMode); break;
        case Act::Checkpoint:
            if (down && pl->m_isPracticeMode) pl->createCheckpoint();
            break;
        case Act::RemoveCP:
            if (down && pl->m_isPracticeMode) pl->removeLastCheckpoint();
            break;
    }
}

static enumKeyCodes parseKey(std::string s) {
    for (auto& c : s) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    if (s.empty()) return KEY_None;
    if (s.size() == 1) {
        char c = s[0];
        if (c >= 'A' && c <= 'Z') return static_cast<enumKeyCodes>(KEY_A + (c - 'A'));
        if (c >= '0' && c <= '9') return static_cast<enumKeyCodes>(KEY_Zero + (c - '0'));
    }
    if (s == "SPACE") return KEY_Space;
    if (s == "UP") return KEY_Up;
    if (s == "DOWN") return KEY_Down;
    if (s == "LEFT") return KEY_Left;
    if (s == "RIGHT") return KEY_Right;
    if (s == "ENTER") return KEY_Enter;
    if (s == "ESC" || s == "ESCAPE") return KEY_Escape;
    if (s == "TAB") return KEY_Tab;
    if (s == "SHIFT") return KEY_Shift;
    if (s == "CTRL" || s == "CONTROL") return KEY_Control;
    return KEY_None;
}

// Acepta varias teclas separadas por espacio, coma, punto y coma o +
static std::vector<enumKeyCodes> parseKeys(const std::string& str) {
    std::vector<enumKeyCodes> out;
    std::string cur;
    auto flush = [&] {
        if (!cur.empty()) {
            auto k = parseKey(cur);
            if (k != KEY_None) out.push_back(k);
            cur.clear();
        }
    };
    for (char c : str) {
        if (c == ' ' || c == ',' || c == ';' || c == '+') flush();
        else cur += c;
    }
    flush();
    return out;
}

// ---------- Overlay táctil (multitouch) ----------
class TouchOverlay : public CCLayer {
    struct Entry {
        size_t def;
        CCSprite* spr = nullptr;
        bool visible = false;
    };
    std::vector<Entry> m_entries;
    std::map<CCTouch*, size_t> m_touches;
    float m_radius = 30.f;

public:
    static TouchOverlay* create() {
        auto r = new TouchOverlay();
        if (r && r->init()) { r->autorelease(); return r; }
        CC_SAFE_DELETE(r);
        return nullptr;
    }

    bool init() override {
        if (!CCLayer::init()) return false;
        auto mod = Mod::get();
        auto win = CCDirector::get()->getWinSize();
        float scale = static_cast<float>(mod->getSettingValue<double>("scale"));
        auto opacity = static_cast<GLubyte>(mod->getSettingValue<double>("opacity") * 255.0);

        for (size_t i = 0; i < ACT_COUNT; i++) {
            auto& d = ACTS[i];
            Entry e;
            e.def = i;
            e.visible = mod->getSettingValue<bool>(std::string("show-") + d.id);
            if (e.visible) {
                auto spr = CCSprite::createWithSpriteFrameName("GJ_button_01.png");
                float fx = mod->getSavedValue<float>(std::string("px-") + d.id, d.dx);
                float fy = mod->getSavedValue<float>(std::string("py-") + d.id, d.dy);
                spr->setPosition({win.width * fx, win.height * fy});
                spr->setScale(scale);
                spr->setOpacity(opacity);
                auto lbl = CCLabelBMFont::create(d.label, "bigFont.fnt");
                lbl->setScale(0.6f);
                lbl->setOpacity(opacity);
                lbl->setPosition(spr->getContentSize() / 2);
                spr->addChild(lbl);
                this->addChild(spr);
                e.spr = spr;
                m_radius = spr->getContentSize().width / 2;
            }
            m_entries.push_back(e);
        }
        this->setTouchEnabled(true);
        return true;
    }

    void registerWithTouchDispatcher() override {
        CCDirector::get()->getTouchDispatcher()->addTargetedDelegate(this, -300, true);
    }

    int hit(CCTouch* t) {
        auto p = this->convertToNodeSpace(t->getLocation());
        for (size_t i = 0; i < m_entries.size(); i++) {
            auto& e = m_entries[i];
            if (!e.visible || !e.spr) continue;
            float r = m_radius * e.spr->getScale();
            if (ccpDistance(p, e.spr->getPosition()) <= r) return static_cast<int>(i);
        }
        return -1;
    }

    bool ccTouchBegan(CCTouch* t, CCEvent*) override {
        int i = hit(t);
        if (i < 0) return false;
        m_touches[t] = static_cast<size_t>(i);
        auto& e = m_entries[i];
        e.spr->setColor({180, 180, 180});
        if (!Mod::get()->getSettingValue<bool>("edit-mode"))
            doAction(ACTS[e.def].act, true);
        return true;
    }

    void ccTouchMoved(CCTouch* t, CCEvent*) override {
        auto it = m_touches.find(t);
        if (it == m_touches.end()) return;
        if (Mod::get()->getSettingValue<bool>("edit-mode")) {
            auto p = this->convertToNodeSpace(t->getLocation());
            m_entries[it->second].spr->setPosition(p);
        }
    }

    void finish(CCTouch* t, bool save) {
        auto it = m_touches.find(t);
        if (it == m_touches.end()) return;
        auto& e = m_entries[it->second];
        auto& d = ACTS[e.def];
        e.spr->setColor({255, 255, 255});
        if (Mod::get()->getSettingValue<bool>("edit-mode")) {
            if (save) {
                auto win = CCDirector::get()->getWinSize();
                auto pos = e.spr->getPosition();
                Mod::get()->setSavedValue<float>(std::string("px-") + d.id, pos.x / win.width);
                Mod::get()->setSavedValue<float>(std::string("py-") + d.id, pos.y / win.height);
            }
        } else if (d.holdable) {
            doAction(d.act, false);
        }
        m_touches.erase(it);
    }

    void ccTouchEnded(CCTouch* t, CCEvent*) override { finish(t, true); }
    void ccTouchCancelled(CCTouch* t, CCEvent*) override { finish(t, false); }

    void onExit() override {
        if (!Mod::get()->getSettingValue<bool>("edit-mode")) {
            for (auto& [t, i] : m_touches) {
                auto& d = ACTS[m_entries[i].def];
                if (d.holdable) doAction(d.act, false);
            }
        }
        m_touches.clear();
        CCLayer::onExit();
    }
};

class $modify(TKPlayLayer, PlayLayer) {
    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        auto mod = Mod::get();
        if (!mod->getSettingValue<bool>("enabled")) return;
        if (auto ov = TouchOve#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>
#include <map>
#include <set>
#include <array>
#include <vector>

using namespace geode::prelude;

enum class Act { Jump1, Jump2, Left, Right, Restart, Pause, Practice, Checkpoint, RemoveCP };

struct ActDef {
    Act act;
    const char* id;
    const char* label;
    bool holdable;
    float dx, dy;
};

static const ActDef ACTS[] = {
    {Act::Jump1,      "jump1",      "J1", true,  0.90f, 0.22f},
    {Act::Jump2,      "jump2",      "J2", true,  0.90f, 0.48f},
    {Act::Left,       "left",       "<",  true,  0.07f, 0.22f},
    {Act::Right,      "right",      ">",  true,  0.19f, 0.22f},
    {Act::Restart,    "restart",    "R",  false, 0.50f, 0.92f},
    {Act::Pause,      "pause",      "II", false, 0.58f, 0.92f},
    {Act::Practice,   "practice",   "P",  false, 0.42f, 0.92f},
    {Act::Checkpoint, "checkpoint", "+",  false, 0.34f, 0.92f},
    {Act::RemoveCP,   "removecp",   "-",  false, 0.26f, 0.92f},
};
static constexpr size_t ACT_COUNT = sizeof(ACTS) / sizeof(ACTS[0]);

static void doAction(Act a, bool down) {
    auto pl = PlayLayer::get();
    if (!pl) return;
    switch (a) {
        case Act::Jump1: pl->handleButton(down, 1, true); break;
        case Act::Jump2: pl->handleButton(down, 1, false); break;
        case Act::Left:  pl->handleButton(down, 2, true); break;
        case Act::Right: pl->handleButton(down, 3, true); break;
        case Act::Restart:  if (down) pl->resetLevel(); break;
        case Act::Pause:    if (down) pl->pauseGame(false); break;
        case Act::Practice: if (down) pl->togglePracticeMode(!pl->m_isPracticeMode); break;
        case Act::Checkpoint:
            if (down && pl->m_isPracticeMode) pl->createCheckpoint();
            break;
        case Act::RemoveCP:
            if (down && pl->m_isPracticeMode) pl->removeLastCheckpoint();
            break;
    }
}

static enumKeyCodes parseKey(std::string s) {
    for (auto& c : s) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    if (s.empty()) return KEY_None;
    if (s.size() == 1) {
        char c = s[0];
        if (c >= 'A' && c <= 'Z') return static_cast<enumKeyCodes>(KEY_A + (c - 'A'));
        if (c >= '0' && c <= '9') return static_cast<enumKeyCodes>(KEY_Zero + (c - '0'));
    }
    if (s == "SPACE") return KEY_Space;
    if (s == "UP") return KEY_Up;
    if (s == "DOWN") return KEY_Down;
    if (s == "LEFT") return KEY_Left;
    if (s == "RIGHT") return KEY_Right;
    if (s == "ENTER") return KEY_Enter;
    if (s == "ESC" || s == "ESCAPE") return KEY_Escape;
    if (s == "TAB") return KEY_Tab;
    if (s == "SHIFT") return KEY_Shift;
    if (s == "CTRL" || s == "CONTROL") return KEY_Control;
    return KEY_None;
}

// Acepta varias teclas separadas por espacio, coma, punto y coma o +
static std::vector<enumKeyCodes> parseKeys(const std::string& str) {
    std::vector<enumKeyCodes> out;
    std::string cur;
    auto flush = [&] {
        if (!cur.empty()) {
            auto k = parseKey(cur);
            if (k != KEY_None) out.push_back(k);
            cur.clear();
        }
    };
    for (char c : str) {
        if (c == ' ' || c == ',' || c == ';' || c == '+') flush();
        else cur += c;
    }
    flush();
    return out;
}

// ---------- Overlay táctil (multitouch) ----------
class TouchOverlay : public CCLayer {
    struct Entry {
        size_t def;
        CCSprite* spr = nullptr;
        bool visible = false;
    };
    std::vector<Entry> m_entries;
    std::map<CCTouch*, size_t> m_touches;
    float m_radius = 30.f;

public:
    static TouchOverlay* create() {
        auto r = new TouchOverlay();
        if (r && r->init()) { r->autorelease(); return r; }
        CC_SAFE_DELETE(r);
        return nullptr;
    }

    bool init() override {
        if (!CCLayer::init()) return false;
        auto mod = Mod::get();
        auto win = CCDirector::get()->getWinSize();
        float scale = static_cast<float>(mod->getSettingValue<double>("scale"));
        auto opacity = static_cast<GLubyte>(mod->getSettingValue<double>("opacity") * 255.0);

        for (size_t i = 0; i < ACT_COUNT; i++) {
            auto& d = ACTS[i];
            Entry e;
            e.def = i;
            e.visible = mod->getSettingValue<bool>(std::string("show-") + d.id);
            if (e.visible) {
                auto spr = CCSprite::createWithSpriteFrameName("GJ_button_01.png");
                float fx = mod->getSavedValue<float>(std::string("px-") + d.id, d.dx);
                float fy = mod->getSavedValue<float>(std::string("py-") + d.id, d.dy);
                spr->setPosition({win.width * fx, win.height * fy});
                spr->setScale(scale);
                spr->setOpacity(opacity);
                auto lbl = CCLabelBMFont::create(d.label, "bigFont.fnt");
                lbl->setScale(0.6f);
                lbl->setOpacity(opacity);
                lbl->setPosition(spr->getContentSize() / 2);
                spr->addChild(lbl);
                this->addChild(spr);
                e.spr = spr;
                m_radius = spr->getContentSize().width / 2;
            }
            m_entries.push_back(e);
        }
        this->setTouchEnabled(true);
        return true;
    }

    void registerWithTouchDispatcher() override {
        CCDirector::get()->getTouchDispatcher()->addTargetedDelegate(this, -300, true);
    }

    int hit(CCTouch* t) {
        auto p = this->convertToNodeSpace(t->getLocation());
        for (size_t i = 0; i < m_entries.size(); i++) {
            auto& e = m_entries[i];
            if (!e.visible || !e.spr) continue;
            float r = m_radius * e.spr->getScale();
            if (ccpDistance(p, e.spr->getPosition()) <= r) return static_cast<int>(i);
        }
        return -1;
    }

    bool ccTouchBegan(CCTouch* t, CCEvent*) override {
        int i = hit(t);
        if (i < 0) return false;
        m_touches[t] = static_cast<size_t>(i);
        auto& e = m_entries[i];
        e.spr->setColor({180, 180, 180});
        if (!Mod::get()->getSettingValue<bool>("edit-mode"))
            doAction(ACTS[e.def].act, true);
        return true;
    }

    void ccTouchMoved(CCTouch* t, CCEvent*) override {
        auto it = m_touches.find(t);
        if (it == m_touches.end()) return;
        if (Mod::get()->getSettingValue<bool>("edit-mode")) {
            auto p = this->convertToNodeSpace(t->getLocation());
            m_entries[it->second].spr->setPosition(p);
        }
    }

    void finish(CCTouch* t, bool save) {
        auto it = m_touches.find(t);
        if (it == m_touches.end()) return;
        auto& e = m_entries[it->second];
        auto& d = ACTS[e.def];
        e.spr->setColor({255, 255, 255});
        if (Mod::get()->getSettingValue<bool>("edit-mode")) {
            if (save) {
                auto win = CCDirector::get()->getWinSize();
                auto pos = e.spr->getPosition();
                Mod::get()->setSavedValue<float>(std::string("px-") + d.id, pos.x / win.width);
                Mod::get()->setSavedValue<float>(std::string("py-") + d.id, pos.y / win.height);
            }
        } else if (d.holdable) {
            doAction(d.act, false);
        }
        m_touches.erase(it);
    }

    void ccTouchEnded(CCTouch* t, CCEvent*) override { finish(t, true); }
    void ccTouchCancelled(CCTouch* t, CCEvent*) override { finish(t, false); }

    void onExit() override {
        if (!Mod::get()->getSettingValue<bool>("edit-mode")) {
            for (auto& [t, i] : m_touches) {
                auto& d = ACTS[m_entries[i].def];
                if (d.holdable) doAction(d.act, false);
            }
        }
        m_touches.clear();
        CCLayer::onExit();
    }
};

class $modify(TKPlayLayer, PlayLayer) {
    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        auto mod = Mod::get();
        if (!mod->getSettingValue<bool>("enabled")) return;
        if (auto ov = TouchOve
