// ============================================================================
//  Main Levels Plus  v2.0.0
//  Add any online or editor level to the main levels list.
//  Targets: Geode 6.1.0  /  Geometry Dash 2.2091
// ============================================================================

#include <Geode/Geode.hpp>
#include <Geode/modify/EditLevelLayer.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/LevelSelectLayer.hpp>
#include <Geode/modify/LevelTools.hpp>
#include <Geode/modify/MenuLayer.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

using namespace geode::prelude;

// ============================================================================
//  1. DATA  -  the levels you added, saved to disk
// ============================================================================
namespace mlp {

constexpr int FIRST_ID = 91001;     // fake main-level ids, far away from the real 1-22
constexpr int DIFFICULTY_COUNT = 6; // Easy, Normal, Hard, Harder, Insane, Hard Demon

struct Entry {
    int id = 0;
    int stars = 10;
    int difficulty = 5;   // index: 0 Easy ... 4 Insane, 5 Hard Demon
    int songID = 0;
    int audioTrack = 0;
    std::string name;
    std::string levelString;
};

inline char const* difficultyName(int idx) {
    static char const* names[DIFFICULTY_COUNT] = {
        "Easy", "Normal", "Hard", "Harder", "Insane", "Hard Demon"
    };
    return names[std::clamp(idx, 0, DIFFICULTY_COUNT - 1)];
}

// The number GD uses for the difficulty face: 1 Easy ... 5 Insane, 6 Hard Demon.
inline int faceFor(int idx) {
    return std::clamp(idx, 0, DIFFICULTY_COUNT - 1) + 1;
}

inline int defaultStars(int idx) {
    static int const stars[DIFFICULTY_COUNT] = {2, 3, 4, 6, 8, 10};
    return stars[std::clamp(idx, 0, DIFFICULTY_COUNT - 1)];
}

inline std::string sanitize(std::string s) {
    for (auto& c : s) {
        if (c == '|' || c == '\n' || c == '\r' || c == '\t') c = ' ';
    }
    return s;
}

inline std::string trim(std::string const& s) {
    auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

inline std::filesystem::path savePath() {
    return Mod::get()->getSaveDir() / "custom_main_levels.txt";
}

// One line per level:  id|stars|difficulty|songID|audioTrack|name|levelString
inline std::vector<Entry>& entries() {
    static std::vector<Entry> list;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        std::ifstream in(savePath());
        std::string line;
        while (std::getline(in, line)) {
            std::vector<std::string> parts;
            std::stringstream ss(line);
            std::string part;
            while (std::getline(ss, part, '|')) parts.push_back(part);
            if (parts.size() < 7) continue;
            Entry e;
            try {
                e.id = std::stoi(parts[0]);
                e.stars = std::stoi(parts[1]);
                e.difficulty = std::clamp(std::stoi(parts[2]), 0, DIFFICULTY_COUNT - 1);
                e.songID = std::stoi(parts[3]);
                e.audioTrack = std::stoi(parts[4]);
            } catch (...) {
                continue;
            }
            e.name = parts[5];
            e.levelString = parts[6];
            if (!e.levelString.empty()) list.push_back(std::move(e));
        }
    }
    return list;
}

inline void save() {
    std::ofstream out(savePath(), std::ios::trunc);
    for (auto const& e : entries()) {
        out << e.id << '|' << e.stars << '|' << e.difficulty << '|' << e.songID << '|'
            << e.audioTrack << '|' << e.name << '|' << e.levelString << '\n';
    }
}

inline Entry* find(int id) {
    for (auto& e : entries()) {
        if (e.id == id) return &e;
    }
    return nullptr;
}

// Finds the entry that was made from this exact level data (so adding twice edits instead).
inline Entry* findBySource(std::string const& levelString) {
    if (levelString.empty()) return nullptr;
    for (auto& e : entries()) {
        if (e.levelString == levelString) return &e;
    }
    return nullptr;
}

inline int nextId() {
    int next = FIRST_ID;
    for (auto const& e : entries()) next = std::max(next, e.id + 1);
    return next;
}

inline int add(Entry e) {
    e.id = nextId();
    e.name = sanitize(e.name);
    int id = e.id;
    entries().push_back(std::move(e));
    save();
    return id;
}

inline bool update(int id, std::string const& name, int stars, int difficulty) {
    auto entry = find(id);
    if (!entry) return false;
    entry->name = sanitize(name);
    entry->stars = stars;
    entry->difficulty = difficulty;
    save();
    return true;
}

inline bool remove(int id) {
    auto& list = entries();
    auto it = std::remove_if(list.begin(), list.end(), [id](Entry const& e) { return e.id == id; });
    bool removed = it != list.end();
    list.erase(it, list.end());
    if (removed) save();
    return removed;
}

// ---------------------------------------------------------------------------
//  Building a GJGameLevel. The field helpers work whether a member is a plain
//  int, an enum, or one of GD's "seed value" wrappers.
// ---------------------------------------------------------------------------
template <class T, class V>
inline void setField(T& field, V value) {
    if constexpr (std::is_enum_v<T>) {
        field = static_cast<T>(value);
    } else if constexpr (requires { field = value; }) {
        field = value;
    } else {
        field.setValue(static_cast<int>(value));
    }
}

template <class T>
inline int readInt(T& field) {
    if constexpr (requires { field.value(); }) {
        return static_cast<int>(field.value());
    } else {
        return static_cast<int>(field);
    }
}

// If the level shows the wrong difficulty face, this is the function to adjust.
template <class L>
inline void applyDifficulty(L* level, int idx) {
    bool demon = idx >= 5;
    int face = faceFor(idx);   // 1..5 normal faces, 6 = Hard Demon

    if constexpr (requires { level->m_difficulty; }) setField(level->m_difficulty, face);
    if constexpr (requires { level->m_demon; }) setField(level->m_demon, demon ? 1 : 0);
    if constexpr (requires { level->m_demonDifficulty; }) setField(level->m_demonDifficulty, 0);  // 0 = Hard Demon
    if constexpr (requires { level->m_ratings; }) setField(level->m_ratings, 10);
    if constexpr (requires { level->m_ratingsSum; }) setField(level->m_ratingsSum, face * 10);
}

inline GJGameLevel* build(Entry const& e) {
    auto level = GJGameLevel::create();
    setField(level->m_levelID, e.id);
    level->m_levelName = e.name;
    level->m_levelString = e.levelString;
    setField(level->m_levelType, 1);          // GJLevelType::Local - main levels are "local" levels
    setField(level->m_stars, e.stars);
    setField(level->m_audioTrack, e.audioTrack);
    setField(level->m_songID, e.songID);
    applyDifficulty(level, e.difficulty);
    return level;
}

}  // namespace mlp

// ============================================================================
//  2. THE MENU  -  rename, stars, difficulty, confirm
// ============================================================================
class AddPopup : public geode::Popup {
protected:
    std::string m_levelString;
    int m_songID = 0;
    int m_audioTrack = 0;
    int m_existingId = 0;       // non-zero when this level is already in the main list
    int m_diff = 5;             // starts on Hard Demon
    bool m_starsEdited = false;

    TextInput* m_nameInput = nullptr;
    TextInput* m_starsInput = nullptr;
    CCLabelBMFont* m_diffLabel = nullptr;
    GJDifficultySprite* m_face = nullptr;

    bool init(GJGameLevel* level) {
        if (!Popup::init(340.f, 250.f)) return false;

        m_levelString = std::string(level->m_levelString);
        m_songID = mlp::readInt(level->m_songID);
        m_audioTrack = mlp::readInt(level->m_audioTrack);

        std::string startName = std::string(level->m_levelName);
        int startStars = mlp::defaultStars(m_diff);

        if (auto existing = mlp::findBySource(m_levelString)) {
            m_existingId = existing->id;
            startName = existing->name;
            startStars = existing->stars;
            m_diff = existing->difficulty;
            m_starsEdited = true;
        }

        this->setTitle(m_existingId ? "Edit Main Level" : "Add to Main Levels");

        // --- name ---
        m_nameInput = TextInput::create(260.f, "Level name");
        m_nameInput->setMaxCharCount(30);
        m_nameInput->setString(startName, false);
        m_mainLayer->addChildAtPosition(m_nameInput, Anchor::Center, {0.f, 70.f});

        // --- difficulty face (live preview) ---
        m_face = GJDifficultySprite::create(mlp::faceFor(m_diff), GJDifficultyName::Long);
        m_mainLayer->addChildAtPosition(m_face, Anchor::Center, {-112.f, -2.f});

        // --- stars ---
        auto starsLabel = CCLabelBMFont::create("Stars:", "bigFont.fnt");
        starsLabel->setScale(0.55f);
        m_mainLayer->addChildAtPosition(starsLabel, Anchor::Center, {-5.f, 22.f});

        m_starsInput = TextInput::create(70.f, "10");
        m_starsInput->setFilter("0123456789");
        m_starsInput->setMaxCharCount(2);
        m_starsInput->setString(std::to_string(startStars), false);
        m_starsInput->setCallback([this](std::string const&) { m_starsEdited = true; });
        m_mainLayer->addChildAtPosition(m_starsInput, Anchor::Center, {60.f, 22.f});

        auto starIcon = CCSprite::createWithSpriteFrameName("GJ_starsIcon_001.png");
        starIcon->setScale(0.8f);
        m_mainLayer->addChildAtPosition(starIcon, Anchor::Center, {112.f, 22.f});

        // --- difficulty selector ---
        m_diffLabel = CCLabelBMFont::create(mlp::difficultyName(m_diff), "bigFont.fnt");
        m_diffLabel->setScale(0.55f);
        m_mainLayer->addChildAtPosition(m_diffLabel, Anchor::Center, {45.f, -30.f});

        auto prevSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        prevSpr->setScale(0.6f);
        auto prevBtn = CCMenuItemSpriteExtra::create(prevSpr, this, menu_selector(AddPopup::onPrev));
        m_buttonMenu->addChildAtPosition(prevBtn, Anchor::Center, {-30.f, -30.f});

        auto nextSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        nextSpr->setScale(0.6f);
        nextSpr->setFlipX(true);
        auto nextBtn = CCMenuItemSpriteExtra::create(nextSpr, this, menu_selector(AddPopup::onNext));
        m_buttonMenu->addChildAtPosition(nextBtn, Anchor::Center, {120.f, -30.f});

        // --- buttons ---
        auto okSpr = ButtonSprite::create(
            m_existingId ? "Update" : "Add", 90, true, "goldFont.fnt", "GJ_button_01.png", 30.f, 0.8f
        );
        auto okBtn = CCMenuItemSpriteExtra::create(okSpr, this, menu_selector(AddPopup::onConfirm));

        if (m_existingId) {
            m_buttonMenu->addChildAtPosition(okBtn, Anchor::Center, {-55.f, -88.f});

            auto rmSpr = ButtonSprite::create(
                "Remove", 90, true, "goldFont.fnt", "GJ_button_06.png", 30.f, 0.8f
            );
            auto rmBtn = CCMenuItemSpriteExtra::create(rmSpr, this, menu_selector(AddPopup::onRemove));
            m_buttonMenu->addChildAtPosition(rmBtn, Anchor::Center, {55.f, -88.f});
        } else {
            m_buttonMenu->addChildAtPosition(okBtn, Anchor::Center, {0.f, -88.f});
        }

        return true;
    }

    void refreshDifficulty() {
        m_diffLabel->setString(mlp::difficultyName(m_diff));
        m_face->updateDifficultyFrame(mlp::faceFor(m_diff), GJDifficultyName::Long);
        if (!m_starsEdited) {
            m_starsInput->setString(std::to_string(mlp::defaultStars(m_diff)), false);
        }
    }

    void onPrev(CCObject*) {
        m_diff = (m_diff + mlp::DIFFICULTY_COUNT - 1) % mlp::DIFFICULTY_COUNT;
        this->refreshDifficulty();
    }

    void onNext(CCObject*) {
        m_diff = (m_diff + 1) % mlp::DIFFICULTY_COUNT;
        this->refreshDifficulty();
    }

    void onConfirm(CCObject*) {
        if (m_levelString.empty()) {
            FLAlertLayer::create(
                "No level data",
                "This level has no data yet. Let it finish downloading (or save it in the editor) and try again.",
                "OK"
            )->show();
            return;
        }

        std::string name = mlp::trim(m_nameInput->getString());
        if (name.empty()) name = "Unnamed";

        int stars = mlp::defaultStars(m_diff);
        try {
            stars = std::clamp(std::stoi(m_starsInput->getString()), 0, 99);
        } catch (...) {}

        if (m_existingId) {
            mlp::update(m_existingId, name, stars, m_diff);
            Notification::create("Main level updated!", NotificationIcon::Success)->show();
        } else {
            mlp::Entry e;
            e.name = name;
            e.stars = stars;
            e.difficulty = m_diff;
            e.songID = m_songID;
            e.audioTrack = m_audioTrack;
            e.levelString = m_levelString;
            mlp::add(std::move(e));
            Notification::create("Added to the main levels!", NotificationIcon::Success)->show();
        }
        this->onClose(nullptr);
    }

    void onRemove(CCObject*) {
        int id = m_existingId;
        Ref<AddPopup> self = this;
        createQuickPopup(
            "Remove level",
            "Remove this level from the main levels list?",
            "Cancel", "Remove",
            [self, id](FLAlertLayer*, bool confirmed) {
                if (!confirmed) return;
                mlp::remove(id);
                Notification::create("Removed from the main levels", NotificationIcon::Success)->show();
                self->onClose(nullptr);
            }
        );
    }

public:
    static AddPopup* create(GJGameLevel* level) {
        auto ret = new AddPopup();
        if (ret->init(level)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

// ============================================================================
//  3. THE PLUS BUTTON  -  shown on online levels and on your editor levels
// ============================================================================
static void addPlusButton(CCLayer* layer, CCObject* target, SEL_MenuHandler callback) {
    auto sprite = CircleButtonSprite::createWithSpriteFrameName(
        "GJ_plusBtn_001.png", 1.1f, CircleBaseColor::Green, CircleBaseSize::Medium
    );

    auto label = CCLabelBMFont::create("Main", "bigFont.fnt");
    label->setScale(0.35f);
    label->setPosition({sprite->getContentSize().width / 2.f, -6.f});
    sprite->addChild(label);

    auto btn = CCMenuItemSpriteExtra::create(sprite, target, callback);
    btn->setID("add-to-main-levels-button"_spr);

    // Top left, under the back arrow, in line with the side buttons.
    auto winSize = CCDirector::get()->getWinSize();
    btn->setPosition({winSize.width * 0.059f, winSize.height * 0.81f});

    auto menu = CCMenu::create();
    menu->setID("add-to-main-levels-menu"_spr);
    menu->setPosition({0.f, 0.f});
    menu->addChild(btn);
    layer->addChild(menu, 1000);
}

class $modify(MLPLevelInfoLayer, LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;
        addPlusButton(this, this, menu_selector(MLPLevelInfoLayer::onAddMain));
        return true;
    }

    void onAddMain(CCObject*) {
        if (auto popup = AddPopup::create(m_level)) popup->show();
    }
};

class $modify(MLPEditLevelLayer, EditLevelLayer) {
    bool init(GJGameLevel* level) {
        if (!EditLevelLayer::init(level)) return false;
        addPlusButton(this, this, menu_selector(MLPEditLevelLayer::onAddMain));
        return true;
    }

    void onAddMain(CCObject*) {
        if (auto popup = AddPopup::create(m_level)) popup->show();
    }
};

// ============================================================================
//  4. THE MAIN LEVELS  -  make the game know our levels and show them as pages
// ============================================================================
class $modify(LevelTools) {
    static GJGameLevel* getLevel(int levelID, bool loadFromSave) {
        if (auto entry = mlp::find(levelID)) {
            return mlp::build(*entry);
        }
        return LevelTools::getLevel(levelID, loadFromSave);
    }

    // Main levels are checksum-protected; skip the check for the ones you added.
    static bool verifyLevelIntegrity(gd::string levelString, int levelID) {
        if (mlp::find(levelID)) return true;
        return LevelTools::verifyLevelIntegrity(levelString, levelID);
    }
};

// These two helpers adapt to whichever page API this GD / Geode version has.
template <class S>
static int pageCount(S* scroll) {
    if constexpr (requires { scroll->getTotalPages(); }) {
        return static_cast<int>(scroll->getTotalPages());
    } else {
        return -1;
    }
}

template <class S, class P>
static bool insertPage(S* scroll, P* page, int index) {
    if constexpr (requires { scroll->addPage(page, index); }) {
        scroll->addPage(page, index);
        return true;
    } else if constexpr (requires { scroll->addPage(page); }) {
        scroll->addPage(page);
        return true;
    } else {
        return false;
    }
}

class $modify(MLPLevelSelectLayer, LevelSelectLayer) {
    bool init(int page) {
        if (!LevelSelectLayer::init(page)) return false;

        auto const& list = mlp::entries();
        if (list.empty()) return true;

        if (!m_scrollLayer) {
            log::warn("Main Levels Plus: the main levels screen has no scroll layer, cannot add pages");
            return true;
        }

        int total = pageCount(m_scrollLayer);
        if (total < 0) {
            log::warn("Main Levels Plus: cannot read the page count on this version");
            return true;
        }

        bool beforeLast = Mod::get()->getSettingValue<bool>("insert-before-last-page");
        int insertAt = beforeLast ? std::max(total - 1, 0) : total;
        int added = 0;

        for (auto const& entry : list) {
            auto level = LevelTools::getLevel(entry.id, false);
            if (!level) continue;
            auto levelPage = LevelPage::create(level);
            if (!levelPage) continue;
            if (insertPage(m_scrollLayer, levelPage, insertAt)) {
                insertAt++;
                added++;
            }
        }

        log::info("Main Levels Plus: pages {} -> {} ({} added)", total, pageCount(m_scrollLayer), added);
        return true;
    }
};

// ============================================================================
//  5. STARTUP  -  a short message so you know the mod is running
// ============================================================================
class $modify(MLPMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        static bool shown = false;
        if (!shown) {
            shown = true;
            if (Mod::get()->getSettingValue<bool>("show-loaded-toast")) {
                Notification::create(
                    "Main Levels Plus loaded (" + std::to_string(mlp::entries().size()) + " added)",
                    NotificationIcon::Success, 2.5f
                )->show();
            }
        }
        return true;
    }
};

$on_mod(Loaded) {
    log::info("Main Levels Plus v2.0.0 loaded - {} added level(s)", mlp::entries().size());
}
