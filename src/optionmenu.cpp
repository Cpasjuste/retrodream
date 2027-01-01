//
// Created by cpasjuste on 21/01/2020.
//

#include "cross2d/c2d.h"
#include "main.h"
#include "optionmenu.h"
#include "serialserver.h"
#include "flash/biosbackup.h"
#include "flash/biosboot.h"

using namespace c2d;

// seconds, 0 to disable (same order as the menu)
static const int attractDelays[] = {0, 30, 60, 120, 300};

// stock bios files, in the dreamshell directory
static std::string getBiosPath(RetroDream *rd) {
    return rd->getIo()->getDsPath() + "firmware/bios/sega/";
}

#define OPTION_MENU_EXTRA_WIDTH 56
// all the options must be visible without scrolling (and the skins, if there are several ones)
#define OPTION_MENU_OPTIONS 13
#define OPTION_MENU_MIN_LINE_HEIGHT (FONT_SIZE + 6)

// the lines use all the height of the menu
static float getLineHeight(RetroDream *rd, const Skin::CustomShape *shape) {
    const int count = OPTION_MENU_OPTIONS + (Skin::getList(rd->getIo()).size() > 1 ? 1 : 0);
    // rounded down, or the last line may be missing (see ListBox). configbox height is the menu height - 32 (see Menu)
    return std::floor((shape->rect.height - 32) / (float) count);
}

Skin::CustomShape OptionMenu::getShape(const Skin::CustomShape &shape, const Vector2f &screenSize) {
    Skin::CustomShape s = shape;
    // down to the bottom of the files list
    const FloatRect list = RetroDream::getSkin()->getShape(Skin::Id::FilerShape).rect;
    const float minHeight = (OPTION_MENU_OPTIONS + 1) * OPTION_MENU_MIN_LINE_HEIGHT + 32;
    s.rect.height = std::max(s.rect.height, std::max(minHeight, list.top + list.height - s.rect.top));
    s.rect.height = std::min(s.rect.height, screenSize.y - s.rect.top - 16);
    // more space for the values ("VIRTUAL GDROM")
    s.rect.left -= OPTION_MENU_EXTRA_WIDTH;
    s.rect.width += OPTION_MENU_EXTRA_WIDTH;
    return s;
}

OptionMenu::OptionMenu(RetroDream *rd, Skin::CustomShape *shape)
        : Menu(rd, shape, getLineHeight(rd, shape), (shape->rect.width - 28 - OPTION_MENU_EXTRA_WIDTH) / 2 + 32) {
    retroDream = rd;

    title->setString("RETRODREAM OPTIONS");

    config.addOption({"LAUNCH DS", "GO", LaunchDs});
    config.addOption({"SYSTEM OPTIONS", "GO", SystemConfig});
    config.addOption({"REGION CHANGER", "GO", RegionChanger});
    config.addOption({"SCREEN", "GO", ScreenConfig});
    // skins (left/right to select, a to apply)
    skins = Skin::getList(rd->getIo());
    std::vector<std::string> skinNames;
    for (const auto &skin: skins) {
        skinNames.push_back(Skin::getDisplayName(skin));
    }
    // only one skin: nothing to select
    if (skins.size() > 1) {
        config.addOption({"SKIN", skinNames, 0, SkinSelect});
    }
    config.addOption({"TIME OF DAY", std::vector<std::string>{"AUTO", "DAWN", "SUNSET", "NIGHT"}, 0, TimeOfDay});
    config.addOption({"ATTRACT MODE", std::vector<std::string>{"OFF", "30 SEC", "1 MIN", "2 MIN", "5 MIN"}, 0,
                      Attract});
    config.addOption({"SOUNDS", std::vector<std::string>{"OFF", "ON"}, 0, Sounds});
    config.addOption({"HDD GAMES", std::vector<std::string>{"VIRTUAL GDROM", "DREAMSHELL"}, 0, VirtualGdrom});
    config.addOption({"BACKUP BIOS", "GO", BiosFiles});
    // stock bios (left/right to select, a to start)
    bioses = BiosBoot::getList(rd->getIo(), getBiosPath(rd));
    if (!bioses.empty()) {
        std::vector<std::string> names;
        int index = 0;
        for (const auto &bios: bioses) {
            if (bios == RetroDream::getConfig()->get(RetroConfig::StockBios)) {
                index = (int) names.size();
            }
            names.push_back(Utility::toUpper(bios.substr(0, bios.find_last_of('.'))));
        }
        config.addOption({"STOCK BIOS", names, index, StockBios});
    }
    // left/right to change, a to start it now
    config.addOption({"SERIAL SERVER", std::vector<std::string>{"GO", "ALWAYS ON"}, 0, SerialFiles});
    config.addOption({"REBOOT", "GO", Reboot});
    config.addOption({"CREDITS", "GO", Credits});
    updateSkinOption();
    loadOptions();
    configBox->load(&config);
}

void OptionMenu::loadOptions() {
    RetroConfig *cfg = RetroDream::getConfig();
    config.getOption(TimeOfDay)->setArrayIndex(std::max(0, std::min(cfg->getInt(RetroConfig::TimeOfDay), 3)));
    config.getOption(Sounds)->setArrayIndex(cfg->getInt(RetroConfig::Sounds) ? 1 : 0);
    config.getOption(VirtualGdrom)->setArrayIndex(cfg->getInt(RetroConfig::VirtualGdrom) ? 0 : 1);
    config.getOption(SerialFiles)->setArrayIndex(cfg->getInt(RetroConfig::SerialAlwaysOn) ? 1 : 0);
    // the config file may have been edited by hand: use the closest delay
    const int delay = cfg->getInt(RetroConfig::AttractDelay);
    int index = 0;
    for (int i = 1; i < 5 && delay > 0; i++) {
        if (index == 0 || std::abs(attractDelays[i] - delay) < std::abs(attractDelays[index] - delay)) {
            index = i;
        }
    }
    config.getOption(Attract)->setArrayIndex(index);
}

void OptionMenu::storeOptions() {
    RetroConfig *cfg = RetroDream::getConfig();
    // written to the file when the menu is closed
    cfg->setInt(RetroConfig::TimeOfDay, config.getOption(TimeOfDay)->getArrayIndex(), false);
    cfg->setInt(RetroConfig::Sounds, config.getOption(Sounds)->getArrayIndex(), false);
    cfg->setInt(RetroConfig::VirtualGdrom, config.getOption(VirtualGdrom)->getArrayIndex() == 0 ? 1 : 0, false);
    cfg->setInt(RetroConfig::SerialAlwaysOn, config.getOption(SerialFiles)->getArrayIndex(), false);
    cfg->setInt(RetroConfig::AttractDelay, attractDelays[config.getOption(Attract)->getArrayIndex()], false);
}

void OptionMenu::backupBios() {
    RetroDream *rd = retroDream;
    MessageBox *box = rd->getMessageBox();
    const std::string path = rd->getIo()->getSavePath(true);

    if (!rd->getIo()->canSave()) {
        rd->showStatus("BACKUP BIOS", "NO SD CARD OR HARD DRIVE TO SAVE TO");
        return;
    }

    // the video player reads the hard drive, on the same bus
    rd->getPreviewImage()->unload();
    rd->getPreviewVideo()->unload();
    rd->getFiler()->getBlur()->setVisibility(Visibility::Visible, true);

    if ((!rd->getIo()->exist(path + BiosBackup::BiosName) && !rd->getIo()->exist(path + BiosBackup::FlashName))
        || box->show("BACKUP BIOS", "\nTHERE IS ALREADY A BACKUP, DO YOU WANT TO REPLACE IT ?",
                     "CANCEL", "REPLACE") == MessageBox::RIGHT) {
        rd->getProgressBox()->setTitle("BIOS BACKUP IN PROGRESS");
        rd->getProgressBox()->setMessage("\nSAVING BIOS AND FLASH...");
        rd->getProgressBox()->setProgress("PLEASE WAIT...\n", 0.0f);
        rd->getProgressBox()->setVisibility(Visibility::Visible);
        BiosBackup::run(path, [rd, box](const std::string &msg, float progress) {
            if (progress < 0) {
                rd->getProgressBox()->setVisibility(Visibility::Hidden);
                box->show("BACKUP BIOS - ERROR", "\n" + msg, "OK");
            } else if (progress > 1) {
                rd->getProgressBox()->setVisibility(Visibility::Hidden);
                box->getTitleText()->setFillColor(RetroDream::getSkin()->getColor(Skin::ColorSuccess));
                box->show("BACKUP BIOS - SUCCESS", msg, "OK");
                box->getTitleText()->setFillColor(RetroDream::getSkin()->getColor(Skin::ColorError));
            } else {
                rd->getProgressBox()->setProgress(msg, progress);
                rd->getRender()->flip(true, false);
            }
        });
        // the files may be in the current directory
        rd->getFiler()->refresh();
    }

    rd->getFiler()->getBlur()->setVisibility(Visibility::Hidden, true);
}

void OptionMenu::startBios() {
    const int index = config.getOption(StockBios)->getArrayIndex();
    if (index < 0 || index >= (int) bioses.size()) {
        return;
    }

    // the video player reads the hard drive
    retroDream->getPreviewImage()->unload();
    retroDream->getPreviewVideo()->unload();
    size_t returnSize = 0;
    uint8_t *bios = BiosBoot::load(getBiosPath(retroDream) + bioses[index],
                                   retroDream->getIo()->getDataPath() + "retrodream.bin", &returnSize);
    if (bios == nullptr) {
        retroDream->getMessageBox()->show("STOCK BIOS - ERROR", "\nCOULD NOT LOAD THIS BIOS FILE !", "OK");
        return;
    }

    RetroDream::getConfig()->set(RetroConfig::StockBios, bioses[index]);
    retroDream->getFiler()->savePosition();
    retroDream->warp();
    BiosBoot::start(bios, returnSize);
    // only on other platforms
    retroDream->unwarp();
}

void OptionMenu::updateSkinOption() {
    config::Option *option = config.getOption(SkinSelect);
    if (!option) {
        return;
    }

    std::string current = RetroDream::getSkin()->getName();
    for (size_t i = 0; i < skins.size(); i++) {
        if (skins[i] == current) {
            option->setArrayIndex((int) i);
            break;
        }
    }
}

void OptionMenu::selectSkin() {
    std::vector<config::Option> *options = config.getOptions();
    for (size_t i = 0; i < options->size(); i++) {
        if (options->at(i).getId() == SkinSelect) {
            break;
        }
        configBox->navigate(ConfigBox::Navigation::Down);
    }
}

void OptionMenu::setVisibility(c2d::Visibility visibility, bool tweenPlay) {
    Menu::setVisibility(visibility, tweenPlay);

    if (visibility == Visibility::Visible) {
        // discard a skin selected but not applied
        updateSkinOption();
        loadOptions();
        configBox->load(&config);
        for (; lastIndex > 0; lastIndex--) {
            configBox->navigate(ConfigBox::Navigation::Down);
        }
        retroDream->getFiler()->setSelectionBack();
        dirty = false;
    } else if (dirty) {
        dirty = false;
        RetroDream::getConfig()->save();
    }
}

void OptionMenu::enterSubMenu() {
    lastIndex = configBox->getListBoxLeft()->getIndex();
    setVisibility(Visibility::Hidden, true);
}

bool OptionMenu::onInput(c2d::Input::Player *players) {
    unsigned int keys = players[0].buttons;

    if (keys & Input::Button::A) {
        auto option = configBox->getSelection();
        if (option != nullptr) {
            if (option->getId() == LaunchDs) {
                retroDream->getFiler()->savePosition();
                setVisibility(Visibility::Hidden, true);
                retroDream->warp();
                RetroUtility::exec(retroDream->getIo()->getDsBinPath());
                retroDream->unwarp();
                return true;
            } else if (option->getId() == SystemConfig) {
                enterSubMenu();
                retroDream->getSystemMenu()->setVisibility(Visibility::Visible, true);
                retroDream->getFiler()->getBlur()->setVisibility(Visibility::Visible, true);
            } else if (option->getId() == RegionChanger) {
                enterSubMenu();
                retroDream->getRegionFreeMenu()->setVisibility(Visibility::Visible, true);
                retroDream->getFiler()->getBlur()->setVisibility(Visibility::Visible, true);
            } else if (option->getId() == ScreenConfig) {
                enterSubMenu();
                retroDream->getScreenMenu()->setVisibility(Visibility::Visible, true);
                retroDream->getFiler()->getBlur()->setVisibility(Visibility::Visible, true);
            } else if (option->getId() == SerialFiles) {
                setVisibility(Visibility::Hidden, true);
                SerialServer::run(retroDream);
            } else if (option->getId() == BiosFiles) {
                setVisibility(Visibility::Hidden, true);
                backupBios();
                return true;
            } else if (option->getId() == StockBios) {
                setVisibility(Visibility::Hidden, true);
                startBios();
                return true;
            } else if (option->getId() == Reboot) {
#ifdef __DREAMCAST__
                retroDream->getFiler()->savePosition();
                RetroUtility::reboot(retroDream);
#endif
            } else if (option->getId() == SkinSelect) {
                int index = option->getArrayIndex();
                if (index >= 0 && index < (int) skins.size()
                    && skins[index] != RetroDream::getSkin()->getName()) {
                    retroDream->requestSkin(skins[index]);
                }
            } else if (option->getId() == Credits) {
                enterSubMenu();
                retroDream->getCredits()->setVisibility(Visibility::Visible, true);
                retroDream->getFiler()->getBlur()->setVisibility(Visibility::Visible, true);
            }
        }
    }

    Menu::onInput(players);

    if (keys & (Input::Button::Left | Input::Button::Right)) {
        auto option = configBox->getSelection();
        if (option && (option->getId() == TimeOfDay || option->getId() == Attract || option->getId() == Sounds
                       || option->getId() == VirtualGdrom || option->getId() == SerialFiles)) {
            storeOptions();
            retroDream->applyOptions();
        } else {
            dirty = false;
        }
    }

    return true;
}
