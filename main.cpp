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
#include <vector>

using namespace geode::prelude;


// Storage + level building for the levels added to the main list.
namespace mlp {

struct Entry {
    int id = 0;
    int stars = 10;
    int difficulty = 5;   // 0 Easy, 1 Normal, 2 Hard, 3 Harder, 4 Insane, 5 Hard Demon
    int songID = 0;
    int audioTrack = 0;
    std::string name;
    std::string levelString;
};

constexpr int FIRST_ID = 91001;   // fake "main level" ids, far away from the real 1-22

inline const char* difficultyName(int idx) {
    static const char* names[] = {"Easy", "Normal", "Hard", "Harder", "Insane", "Hard Demon"};
    return names[std::clamp(idx, 0, 5)];
}

inline std::string sanitize(std::string s) {
    for (auto& c : s) {
        if (c == '|' || c == '\n' || c == '\r') c = ' ';
    }
    return s;
}

inline std::filesystem::path savePath() {
    return Mod::get()->getSaveDir() / "custom_main_levels.txt";
}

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
                e.difficulty = std::stoi(parts[2]);
                e.songID = std::stoi(parts[3]);
                e.audioTrack = std::stoi(parts[4]);
            } catch (...) {
                continue;
            }
            e.name = parts[5];
            e.levelString = parts[6];
            list.push_back(std::move(e));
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

inline int add(Entry e) {
    int next = FIRST_ID;
    for (auto const& old : entries()) next = std::max(next, old.id + 1);
    e.id = next;
    e.name = sanitize(e.name);
    entries().push_back(std::move(e));
    save();
    return next;
}

// If the level shows the wrong difficulty face, this is the function to adjust.
inline void applyDifficulty(GJGameLevel* level, int idx) {
    if (idx >= 5) {
        level->m_difficulty = static_cast<GJDifficulty>(6);  // Demon
        level->m_demon = 1;
        level->m_demonDifficulty = 0;                        // 0 = Hard Demon
    } else {
        level->m_difficulty = static_cast<GJDifficulty>(idx + 1);  // 1 Easy ... 5 Insane
        level->m_demon = 0;
    }
}

inline GJGameLevel* build(Entry const& e) {
    auto level = GJGameLevel::create();
    level->m_levelID = e.id;
    level->m_levelName = e.name;
    level->m_levelString = e.levelString;
    level->m_levelType = GJLevelType::Local;   // main levels are "local" levels
    level->m_stars = e.stars;
    level->m_audioTrack = e.audioTrack;
    level->m_songID = e.songID;
    applyDifficulty(level, e.difficulty);
    return level;
}

}  // namespace mlp


// The menu that opens when you press the plus button on a level.
class AddPopup : public geode::Popup {
protected:
    GJGameLevel* m_source = nullptr;
    TextInput* m_nameInput = nullptr;
    TextInput* m_starsInput = nullptr;
    CCLabelBMFont* m_diffLabel = nullptr;
    int m_diff = 5;  // starts on Hard Demon

    bool init(GJGameLevel* level) {
        if (!Popup::init(320.f, 240.f)) return false;
        m_source = level;
        this->setTitle("Add to Main Levels");

        // Name
        m_nameInput = TextInput::create(240.f, "Level name");
        m_nameInput->setMaxCharCount(30);
        m_nameInput->setString(std::string(level->m_levelName));
        m_mainLayer->addChildAtPosition(m_nameInput, Anchor::Center, {0.f, 50.f});

        // Stars
        auto starsLabel = CCLabelBMFont::create("Stars:", "bigFont.fnt");
        starsLabel->setScale(0.6f);
        m_mainLayer->addChildAtPosition(starsLabel, Anchor::Center, {-50.f, 5.f});

        m_starsInput = TextInput::create(70.f, "10");
        m_starsInput->setFilter("0123456789");
        m_starsInput->setMaxCharCount(2);
        m_starsInput->setString("10");
        m_mainLayer->addChildAtPosition(m_starsInput, Anchor::Center, {40.f, 5.f});

        // Difficulty selector (Easy ... Hard Demon)
        m_diffLabel = CCLabelBMFont::create(mlp::difficultyName(m_diff), "bigFont.fnt");
        m_diffLabel->setScale(0.6f);
        m_mainLayer->addChildAtPosition(m_diffLabel, Anchor::Center, {0.f, -35.f});

        auto prevSpr = ButtonSprite::create("<");
        prevSpr->setScale(0.7f);
        auto prevBtn = CCMenuItemSpriteExtra::create(prevSpr, this, menu_selector(AddPopup::onPrev));
        m_buttonMenu->addChildAtPosition(prevBtn, Anchor::Center, {-115.f, -35.f});

        auto nextSpr = ButtonSprite::create(">");
        nextSpr->setScale(0.7f);
        auto nextBtn = CCMenuItemSpriteExtra::create(nextSpr, this, menu_selector(AddPopup::onNext));
        m_buttonMenu->addChildAtPosition(nextBtn, Anchor::Center, {115.f, -35.f});

        // Confirm
        auto okBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Confirm"), this, menu_selector(AddPopup::onConfirm)
        );
        m_buttonMenu->addChildAtPosition(okBtn, Anchor::Center, {0.f, -85.f});

        return true;
    }

    void refreshDifficulty() {
        m_diffLabel->setString(mlp::difficultyName(m_diff));
    }

    void onPrev(CCObject*) {
        m_diff = (m_diff + 5) % 6;
        refreshDifficulty();
    }

    void onNext(CCObject*) {
        m_diff = (m_diff + 1) % 6;
        refreshDifficulty();
    }

    void onConfirm(CCObject*) {
        std::string levelString = m_source->m_levelString;
        if (levelString.empty()) {
            FLAlertLayer::create(
                "No level data",
                "This level has no data yet. Open it (or let it finish downloading) and try again.",
                "OK"
            )->show();
            return;
        }

        std::string name = m_nameInput->getString();
        if (name.find_first_not_of(' ') == std::string::npos) {
            name = std::string(m_source->m_levelName);
        }

        int stars = 10;
        try {
            stars = std::clamp(std::stoi(m_starsInput->getString()), 0, 99);
        } catch (...) {}

        mlp::Entry e;
        e.name = name;
        e.stars = stars;
        e.difficulty = m_diff;
        e.songID = m_source->m_songID;
        e.audioTrack = m_source->m_audioTrack;
        e.levelString = levelString;
        mlp::add(std::move(e));

        FLAlertLayer::create(
            "Added!",
            "The level is now in the main levels list. Restart the main levels screen to see it.",
            "OK"
        )->show();
        this->onClose(nullptr);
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




// Adds a big green "+ Main" button to the top right of a level screen.
static void addPlusButton(CCLayer* layer, CCObject* target, SEL_MenuHandler callback) {
    auto sprite = ButtonSprite::create("+ Main");
    sprite->setScale(0.8f);
    auto btn = CCMenuItemSpriteExtra::create(sprite, target, callback);
    btn->setID("add-main-level-button"_spr);

    auto menu = CCMenu::create();
    menu->setID("add-main-level-menu"_spr);
    menu->setPosition({0.f, 0.f});
    auto winSize = CCDirector::get()->getWinSize();
    btn->setPosition({winSize.width - 55.f, winSize.height - 25.f});
    menu->addChild(btn);
    layer->addChild(menu, 1000);
    log::info("Main Levels Plus: added + button");
    Notification::create("Main Levels Plus: button added", NotificationIcon::Success, 1.5f)->show();
}

// Proof the mod is running: a toast on the main menu.
class $modify(MLPMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        static bool shown = false;
        if (!shown) {
            shown = true;
            Notification::create("Main Levels Plus v1.0.2 loaded", NotificationIcon::Success, 3.f)->show();
        }
        return true;
    }
};

// Plus button on every online / saved level.
class $modify(MLPLevelInfoLayer, LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;
        addPlusButton(this, this, menu_selector(MLPLevelInfoLayer::onAddMain));
        return true;
    }

    void onAddMain(CCObject*) {
        AddPopup::create(m_level)->show();
    }
};

// Plus button on levels in your editor, so you can add them without publishing.
class $modify(MLPEditLevelLayer, EditLevelLayer) {
    bool init(GJGameLevel* level) {
        if (!EditLevelLayer::init(level)) return false;
        addPlusButton(this, this, menu_selector(MLPEditLevelLayer::onAddMain));
        return true;
    }

    void onAddMain(CCObject*) {
        AddPopup::create(m_level)->show();
    }
};

// Makes the game "know" our added levels and skip the main-level integrity check for them.
class $modify(LevelTools) {
    static GJGameLevel* getLevel(int levelID, bool loadFromSave) {
        if (auto entry = mlp::find(levelID)) {
            return mlp::build(*entry);
        }
        return LevelTools::getLevel(levelID, loadFromSave);
    }

    static bool verifyLevelIntegrity(gd::string levelString, int levelID) {
        if (mlp::find(levelID)) return true;
        return LevelTools::verifyLevelIntegrity(levelString, levelID);
    }
};

// Adds a page for each added level at the end of the main levels list.
class $modify(MLPLevelSelectLayer, LevelSelectLayer) {
    bool init(int page) {
        if (!LevelSelectLayer::init(page)) return false;

        auto const& list = mlp::entries();
        if (list.empty() || !m_scrollLayer) return true;

        // If the game ends the list with a "coming soon" page, insert before it instead.
        int insertAt = m_scrollLayer->getTotalPages();
        for (auto const& entry : list) {
            auto level = LevelTools::getLevel(entry.id, false);
            auto levelPage = LevelPage::create(level);
            m_scrollLayer->addPage(levelPage, insertAt);
            insertAt++;
        }
        return true;
    }
};

// Writes a line to Geode's log when the mod loads, so you can confirm the code is running.
$on_mod(Loaded) {
    log::info("Main Levels Plus v1.0.2 loaded (code is running)");
}
