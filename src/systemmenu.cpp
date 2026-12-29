//
// Created by cpasjuste on 21/01/2020.
//

#include "cross2d/c2d.h"
#include "main.h"
#include "systemmenu.h"

using namespace c2d;

SystemMenu::SystemMenu(RetroDream *rd, Skin::CustomShape *shape) : Menu(rd, shape) {

    io = rd->getRender()->getIo();

    title->setString("SYSTEM OPTIONS");

    config.addOption({"LANGUAGE",
                      {"JAPANESE", "ENGLISH", "GERMAN", "FRENCH", "SPANISH", "ITALIAN"}, 0, Language});
    config.addOption({"AUDIO", {"STEREO", "MONO"}, 0, Audio});
    config.addOption({"AUTO START", {"ON", "OFF"}, 0, AutoStart});
    config.addOption({"BACKUP", {"GO"}, 0, Backup});
}

void SystemMenu::setVisibility(c2d::Visibility visibility, bool tweenPlay) {

    Menu::setVisibility(visibility, tweenPlay);

    if (visibility == Visibility::Visible) {

        retroDream->getFiler()->setSelectionBack();

        // read flashrom partition
        if (!partition.read()) {
            Menu::setVisibility(Visibility::Hidden, true);
            retroDream->getOptionMenu()->setVisibility(Visibility::Visible, true);
            retroDream->showStatus("SYSTEM CONFIG ERROR", partition.getErrorString());
            return;
        }

        // verify flash values
        if (partition.getLanguage() == Block1Partition::Language::Unknown
            || partition.getAudio() == Block1Partition::Audio::Unknown
            || partition.getAutoStart() == Block1Partition::AutoStart::Unknown) {
            Menu::setVisibility(Visibility::Hidden, true);
            retroDream->getOptionMenu()->setVisibility(Visibility::Visible, true);
            retroDream->showStatus("SYSTEM CONFIG ERROR", "BLOCK1 PARTITION IS CORRUPTED");
            return;
        }

        // system options
        config.getOption(Language)->setArrayIndex((int) partition.getLanguage());
        config.getOption(Audio)->setArrayIndex((int) partition.getAudio());
        config.getOption(AutoStart)->setArrayIndex((int) partition.getAutoStart());

        configBox->load(&config);

    } else {
        if (dirty) {

            dirty = false;

            // system options
            partition.setLanguage((Block1Partition::Language) config.getOption(Language)->getArrayIndex());
            partition.setAudio((Block1Partition::Audio) config.getOption(Audio)->getArrayIndex());
            partition.setAutoStart((Block1Partition::AutoStart) config.getOption(AutoStart)->getArrayIndex());
#ifdef __DREAMCAST__
            if (!partition.write()) {
                retroDream->getOptionMenu()->setVisibility(Visibility::Visible, true);
                retroDream->showStatus("SYSTEM CONFIG ERROR", partition.getErrorString());
            } else {
                retroDream->showSuccess("SYSTEM CONFIG", "FLASHROM SUCCESSFULLY UPDATED");
            }
#endif
        }
    }
}

bool SystemMenu::onInput(c2d::Input::Player *players) {
    unsigned int keys = players[0].buttons;

    if (keys & Input::Button::A) {
        auto option = configBox->getSelection();
        if (option != nullptr && option->getId() == Backup) {
            const std::string backupPath = retroDream->getIo()->getSavePath(true) + "block1.rom";
            if (!retroDream->getIo()->canSave()) {
                retroDream->showStatus("SYSTEM CONFIG", "NO SD CARD OR HARD DRIVE TO SAVE TO");
            } else if (!partition.write(io, backupPath)) {
                retroDream->showStatus("SYSTEM CONFIG ERROR", partition.getErrorString());
            } else {
                retroDream->showSuccess("SYSTEM CONFIG", "BACKUP SUCCESS: " + backupPath);
            }
        }
    } else if (keys & Input::Button::B) {
        setVisibility(Visibility::Hidden, true);
        retroDream->getOptionMenu()->setVisibility(Visibility::Visible, true);
        return true;
    }

    return Menu::onInput(players);
}
