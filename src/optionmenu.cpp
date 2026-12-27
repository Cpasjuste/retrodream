//
// Created by cpasjuste on 21/01/2020.
//

#include "cross2d/c2d.h"
#include "main.h"
#include "optionmenu.h"
#include "serialserver.h"

using namespace c2d;

OptionMenu::OptionMenu(RetroDream *rd, Skin::CustomShape *shape) : Menu(rd, shape) {
    retroDream = rd;

    title->setString("RETRODREAM OPTIONS");

    configBox->getListBoxLeft()->setSize(
            configBox->getListBoxLeft()->getSize().x + 32,
            configBox->getListBoxLeft()->getSize().y);
    configBox->getListBoxRight()->move(32, 0);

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
    config.addOption({"SERIAL SERVER", "GO", SerialFiles});
    config.addOption({"REBOOT", "GO", Reboot});
    config.addOption({"CREDITS", "GO", Credits});
    updateSkinOption();
    configBox->load(&config);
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
        configBox->load(&config);
        retroDream->getFiler()->setSelectionBack();
    }
}

bool OptionMenu::onInput(c2d::Input::Player *players) {
    unsigned int keys = players[0].buttons;

    if (keys & Input::Button::A) {
        auto option = configBox->getSelection();
        if (option != nullptr) {
            if (option->getId() == LaunchDs) {
                RetroDream::getConfig()->set(RetroConfig::FilerPath, retroDream->getFiler()->getPath());
                RetroUtility::exec(retroDream->getIo()->getDsBinPath());
            } else if (option->getId() == SystemConfig) {
                setVisibility(Visibility::Hidden, true);
                retroDream->getSystemMenu()->setVisibility(Visibility::Visible, true);
                retroDream->getFiler()->getBlur()->setVisibility(Visibility::Visible, true);
            } else if (option->getId() == RegionChanger) {
                setVisibility(Visibility::Hidden, true);
                retroDream->getRegionFreeMenu()->setVisibility(Visibility::Visible, true);
                retroDream->getFiler()->getBlur()->setVisibility(Visibility::Visible, true);
            } else if (option->getId() == ScreenConfig) {
                setVisibility(Visibility::Hidden, true);
                retroDream->getScreenMenu()->setVisibility(Visibility::Visible, true);
                retroDream->getFiler()->getBlur()->setVisibility(Visibility::Visible, true);
            } else if (option->getId() == SerialFiles) {
                setVisibility(Visibility::Hidden, true);
                SerialServer::run(retroDream);
            } else if (option->getId() == Reboot) {
#ifdef __DREAMCAST__
                retroDream->getConfig()->set(RetroConfig::FilerPath, retroDream->getFiler()->getPath());
                arch_reboot();
#endif
            } else if (option->getId() == SkinSelect) {
                int index = option->getArrayIndex();
                if (index >= 0 && index < (int) skins.size()
                    && skins[index] != RetroDream::getSkin()->getName()) {
                    retroDream->requestSkin(skins[index]);
                }
            } else if (option->getId() == Credits) {
                setVisibility(Visibility::Hidden, true);
                retroDream->getCredits()->setVisibility(Visibility::Visible, true);
                retroDream->getFiler()->getBlur()->setVisibility(Visibility::Visible, true);
            }
        }
    }

    return Menu::onInput(players);
}
