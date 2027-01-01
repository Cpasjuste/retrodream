//
// Created by cpasjuste on 21/01/2020.
//

#include <algorithm>
#include "cross2d/c2d.h"
#include "main.h"
#include "presetmenu.h"
#include "helpbox.h"

using namespace c2d;

static const std::vector<std::string> offOn = {"OFF", "ON"};

#define PRESET_MENU_OPTIONS 13
#define PRESET_MENU_LINE_HEIGHT (FONT_SIZE + 9)
// more space for the values ("VIRTUAL GDROM")
#define PRESET_MENU_EXTRA_WIDTH 24
// preset file name, under the menu
#define PRESET_BAR_HEIGHT 34
#define PRESET_BAR_MARGIN 11

Skin::CustomShape PresetMenu::getShape(Skin::CustomShape shape, const Vector2f &screenSize) {
    // configbox height is the menu height - 32 (see Menu)
    float height = PRESET_MENU_OPTIONS * PRESET_MENU_LINE_HEIGHT + 32;
    shape.rect.height = std::max(shape.rect.height, height);
    shape.rect.left -= PRESET_MENU_EXTRA_WIDTH;
    shape.rect.width += PRESET_MENU_EXTRA_WIDTH;
    // move it up if needed, so it stays on screen with the preset file name
    float maxTop = screenSize.y - 8 - PRESET_BAR_HEIGHT - PRESET_BAR_MARGIN - shape.rect.height;
    if (shape.rect.top > maxTop) {
        shape.rect.top = std::max(maxTop, 24.0f);
    }
    return shape;
}

PresetMenu::PresetMenu(RetroDream *rd, Skin::CustomShape *shape)
        : Menu(rd, shape, PRESET_MENU_LINE_HEIGHT, (shape->rect.width - 28 - PRESET_MENU_EXTRA_WIDTH) / 2) {

    title->setString("GAME OPTIONS");

    // see getStartMode
    config.addOption({"START WITH:", {"VIRTUAL GDROM", "DREAMSHELL"}, 1, Start});
    // loaders list is populated when the menu is shown
    config.addOption({"LOADER:", {"AUTO"}, 0, Device});
    // same options as dreamshell iso loader (values are set from the game preset in setVisibility)
    config.addOption({"BOOT:", {"DIRECT", "IP.BIN", "IP.BIN (CUT)"}, 0, Mode});
    config.addOption({"MEMORY:", getAddresses(), 0, Memory});
    config.addOption({"DMA:", offOn, 0, Dma});
    config.addOption({"ASYNC:", {"TRUE", "1", "2", "3", "4", "5", "6", "7", "8", "16"}, 8, Async});
    config.addOption({"CDDA:", offOn, 0, Cdda});
    config.addOption({"IRQ:", offOn, 0, Irq});
    config.addOption({"VMU:", {"OFF", "SHARED", "PRIVATE", "PRIVATE 1MB"}, 0, Vmu});
    config.addOption({"SCREENSHOT:", offOn, 0, Screenshot});
    config.addOption({"REGION:", {"JAPAN", "USA", "EUROPE", "KOREA", "AUSTRALIA"}, 0, Region});
    config.addOption({"FAST BOOT:", offOn, 0, FastBoot});
    config.addOption({"OS:", {"AUTO", "HOMEBREW", "KATANA", "WINCE"}, 0, Type});
    // "(x) reset", on the title line, at the right of the screen (the menu goes past it)
    Skin *skin = RetroDream::getSkin();
    const float resetRight = rd->getSize().x - shape->rect.left - 20;
    resetText = new Text("RESET", FONT_SIZE);
    resetText->setFillColor(skin->getColor(Skin::ColorTitle));
    resetText->setOutlineColor(skin->getColor(Skin::ColorTitleOutline));
    resetText->setOutlineThickness(3);
    resetText->setOrigin(Origin::BottomRight);
    resetText->setPosition(resetRight, 0);
    Menu::add(resetText);
    resetButton = new Sprite(rd->getHelpBox()->getButtonsTexture(), {0, 0, 32, 32});
    resetButton->setScale(0.75f, 0.75f);
    resetButton->setOrigin(Origin::Right);
    resetButton->setPosition(resetRight - resetText->getLocalBounds().width - 4, -12);
    Menu::add(resetButton);
    showOptions();

    // the preset file name is too long for the menu: use the screen width.
    // not a child of the menu, which is rotated when it opens
    Skin::CustomShape barShape = *shape;
    const float margin = 9;
    barShape.origin = Origin::TopLeft;
    barShape.rect = {margin, shape->rect.top + shape->rect.height + PRESET_BAR_MARGIN,
                     rd->getSize().x - margin * 2, PRESET_BAR_HEIGHT};
    fileBar = new SkinRect(&barShape, false);
    fileLabel = new Text("PRESET:", FONT_SIZE);
    fileLabel->setFillColor(skin->getText(Skin::Id::MenuLeftText).color);
    fileName = new Text("", FONT_SIZE);
    fileName->setFillColor(skin->getText(Skin::Id::MenuRightText).color);
    for (Text *text: {fileLabel, fileName}) {
        text->setOutlineColor(skin->getColor(Skin::ColorTextOutline));
        text->setOutlineThickness(2);
        text->setOrigin(Origin::Left);
        text->setPosition(12, PRESET_BAR_HEIGHT / 2.0f);
        fileBar->add(text);
    }
    fileBar->add(new TweenPosition({barShape.rect.left, rd->getSize().y + 8},
                                   {barShape.rect.left, barShape.rect.top}, 0.2f));
    fileBar->setVisibility(Visibility::Hidden);
    rd->add(fileBar);
}

void PresetMenu::updateFileName() {
    // the game own preset, the one provided with retrodream ("RD/presets"), or the name it will have once saved
    const std::string name = Utility::baseName(preset.presetPath);
    RetroIo *io = retroDream->getIo();
    const bool saved = io->exist(preset.presetPath);
    if (!saved && getStartMode() != IsoLoader::StartDreamShell) {
        fileLabel->setString("NO PRESET NEEDED");
        fileName->setVisibility(Visibility::Hidden);
        return;
    }
    fileLabel->setString(saved ? "PRESET:" : io->exist(io->getPresetsPath() + name) ? "RD PRESET:" : "NOT SAVED:");
    fileName->setVisibility(Visibility::Visible);
    fileName->setString(name);
    const FloatRect bounds = fileLabel->getLocalBounds();
    const float left = fileLabel->getPosition().x + bounds.left + bounds.width + 10;
    fileName->setPosition(left, fileName->getPosition().y);
    fileName->setSizeMax(fileBar->getSize().x - left - 12, 0);
}

void PresetMenu::setOption(config::Option *option, std::vector<std::string> values, const std::string &value) {
    if (std::find(values.begin(), values.end(), value) == values.end()) {
        values.push_back(value);
    }
    option->setArray(values, 0);
    option->setArrayIndex(value);
}

std::string PresetMenu::getAsyncName(bool dma) const {
    // "async = 0": the loader uses true async transfers with dma, else none.
    // sd loaders have no true async transfers in this case
    return dma && preset.detectedDevice != "sd" ? "TRUE" : "NONE";
}

IsoLoader::StartMode PresetMenu::getStartMode() {
    return config.getOption(Start)->getArrayIndex() == 0 ? IsoLoader::StartVirtual : IsoLoader::StartDreamShell;
}

void PresetMenu::showOptions() {
    const bool dreamshell = getStartMode() == IsoLoader::StartDreamShell;
    // nothing to reset with the virtual gd-rom
    resetText->setVisibility(dreamshell ? Visibility::Visible : Visibility::Hidden);
    resetButton->setVisibility(dreamshell ? Visibility::Visible : Visibility::Hidden);
    shown.getOptions()->clear();
    for (const auto &option: *config.getOptions()) {
        const int id = option.getId();
        if (id == Start ? preset.virtualGdrom : dreamshell) {
            shown.addOption(option);
        }
    }
    configBox->load(&shown);
}

void PresetMenu::updateOption(int id, int index) {
    config::Option *option = config.getOption(id);
    option->setArrayIndex(index);
    std::vector<config::Option> *options = shown.getOptions();
    for (size_t i = 0; i < options->size(); i++) {
        if (options->at(i).getId() == id) {
            options->at(i) = *option;
            ListBox *listBox = configBox->getListBoxRight();
            listBox->getFiles().at(i)->name = option->getString();
            listBox->setSelection(listBox->getIndex());
            break;
        }
    }
}

void PresetMenu::setVisibility(c2d::Visibility visibility, bool tweenPlay) {

    if (visibility == Visibility::Visible) {
        if (!loadOptions()) {
            return;
        }
        dirty = false;
    } else {
        save();
    }

    Menu::setVisibility(visibility, tweenPlay);
    fileBar->setVisibility(visibility, tweenPlay);
    // "reset" is drawn there
    retroDream->getHeader()->setRightVisibility(visibility == Visibility::Visible ? Visibility::Hidden : Visibility::Visible);
}

bool PresetMenu::loadOptions() {
    Filer::RetroFile file = retroDream->getFiler()->getSelection();
    if (file.isGame && IsoLoader::isChd(file.isoPath)) {
        loaded = false;
        retroDream->showStatus("GAME OPTIONS", "CHD GAMES DON'T HAVE ANY");
        return false;
    }
    loaded = file.isGame && IsoLoader::loadPreset(retroDream, file.isoPath, &preset);
    if (!loaded) {
        if (file.isGame) {
            retroDream->showStatus("PRESET ERROR", "COULD NOT READ GAME IMAGE OR PRESET");
        }
        return false;
    }

    char str[16];
    config.getOption(Start)->setArrayIndex(preset.start == IsoLoader::StartVirtual ? 0 : 1);
    config.getOption(Mode)->setArrayIndex(preset.boot);
    snprintf(str, sizeof(str), "0X%08lX", (unsigned long) preset.memory);
    setOption(config.getOption(Memory), getAddresses(), str);
    config.getOption(Dma)->setArrayIndex(preset.dma ? 1 : 0);
    const std::string async = getAsyncName(preset.dma != 0);
    setOption(config.getOption(Async), {async, "1", "2", "3", "4", "5", "6", "7", "8", "16"},
              preset.async < 1 ? async : Utility::toString(preset.async));
    config.getOption(Cdda)->setArrayIndex(preset.cdda ? 1 : 0);
    config.getOption(Irq)->setArrayIndex(preset.irq ? 1 : 0);
    config.getOption(Vmu)->setArrayIndex((int) preset.vmuMode);
    config.getOption(Screenshot)->setArrayIndex(preset.screenshot ? 1 : 0);
    config.getOption(Region)->setArrayIndex(preset.region - 1);
    config.getOption(FastBoot)->setArrayIndex(preset.fastboot ? 1 : 0);
    std::vector<std::string> types = {"AUTO", "HOMEBREW", "KATANA", "WINCE"};
    if (preset.type >= (int) types.size()) {
        types.emplace_back("NAOMI");
    }
    config.getOption(Type)->setArray(types, std::min(preset.type, (int) types.size() - 1));

    // loaders: "auto" (default) + loaders found in "DS/firmware/isoldr"
    std::vector<std::string> loaders = {"AUTO"};
    for (const auto &loader: IsoLoader::getLoaders(retroDream)) {
        loaders.push_back(Utility::toUpper(loader));
    }
    std::string device = Utility::toUpper(preset.device);
    if (device.empty()) {
        device = "AUTO";
    }
    // keep a preset loader which is not available (anymore), instead of silently changing it
    setOption(config.getOption(Device), loaders, device);

    showOptions();
    updateFileName();
    values = getValues();

    return true;
}

std::vector<std::string> PresetMenu::getValues() {
    std::vector<std::string> list;
    for (int id = Start; id <= FastBoot; id++) {
        list.push_back(config.getOption(id)->getString());
    }
    return list;
}

void PresetMenu::reset() {
    if (!loaded) {
        return;
    }

    const bool saved = retroDream->getIo()->exist(preset.presetPath);
    if (!saved && getValues() == values) {
        retroDream->showSuccess("RESET", "THIS GAME ALREADY USES THE DEFAULT SETTINGS");
        return;
    }

    int res = retroDream->getMessageBox()->show(
            "RESET GAME OPTIONS", "DELETE YOUR SETTINGS FOR THIS GAME AND USE THE DEFAULT ONES ?", "CANCEL", "CONFIRM");
    if (res != MessageBox::RIGHT) {
        return;
    }

    // only the user preset is deleted: retrodream and built-in presets are read only, and a private vmu contains game saves
    if (saved && !IsoLoader::deletePreset(retroDream, preset)) {
        retroDream->showStatus("PRESET ERROR", "COULD NOT DELETE " + Utility::toUpper(preset.presetPath));
        return;
    }

    // retrodream or built-in preset if any, or dreamshell defaults
    dirty = false;
    if (loadOptions()) {
        configBox->reset();
    } else {
        setVisibility(Visibility::Hidden, true);
    }
}

bool PresetMenu::onInput(c2d::Input::Player *players) {
    if (players[0].buttons & Input::Button::X) {
        if (getStartMode() == IsoLoader::StartDreamShell) {
            reset();
        }
        return true;
    }

    int cdda = config.getOption(Cdda)->getArrayIndex();

    bool ret = Menu::onInput(players);

    config::Option *selection = configBox->getSelection();
    if (selection && selection->getType() == config::Option::Type::Array) {
        config::Option *option = config.getOption(selection->getId());
        const bool changed = option->getArrayIndex() != selection->getArrayIndex();
        option->setArrayIndex(selection->getArrayIndex());
        if (changed && selection->getId() == Start) {
            // first line: the selection doesn't move
            showOptions();
            updateFileName();
            return ret;
        }
    }

    // enabling cdda also enables irq (as dreamshell defaults for games with cdda tracks)
    if (selection && selection->getId() == Cdda && cdda == 0 && selection->getArrayIndex() == 1
        && config.getOption(Irq)->getArrayIndex() == 0) {
        updateOption(Irq, 1);
    }

    // "async = 0" name depends on dma
    if (selection && selection->getId() == Dma) {
        config::Option *option = config.getOption(Async);
        std::vector<std::string> values = option->getArray();
        const std::string async = getAsyncName(selection->getArrayIndex() == 1);
        if (!values.empty() && values[0] != async) {
            const int index = option->getArrayIndex();
            values[0] = async;
            option->setArray(values, index);
            updateOption(Async, index);
        }
    }

    return ret;
}

void PresetMenu::save() {
    // the user preset hides the retrodream and built-in ones: don't create it if nothing was really changed
    if (!dirty || !loaded || getValues() == values) {
        return;
    }

    preset.start = getStartMode();
    preset.boot = config.getOption(Mode)->getArrayIndex();
    preset.memory = (uint32_t) strtoul(config.getOption(Memory)->getString().c_str(), nullptr, 16);
    preset.dma = config.getOption(Dma)->getArrayIndex();
    preset.async = config.getOption(Async)->getArrayIndex() == 0 ?
                   0 : Utility::parseInt(config.getOption(Async)->getString());
    if (config.getOption(Cdda)->getArrayIndex() == 0) {
        preset.cdda = 0;
    } else if (preset.cdda == 0) {
        // keep the preset cdda mode if any, else use dreamshell default mode
        preset.cdda = IsoLoader::getDefaultCddaMode();
    }
    preset.irq = config.getOption(Irq)->getArrayIndex();
    preset.vmuMode = (IsoLoader::VmuMode) config.getOption(Vmu)->getArrayIndex();
    preset.screenshot = config.getOption(Screenshot)->getArrayIndex();
    preset.region = config.getOption(Region)->getArrayIndex() + 1;
    preset.fastboot = config.getOption(FastBoot)->getArrayIndex();
    preset.type = config.getOption(Type)->getArrayIndex();
    preset.device = Utility::toLower(config.getOption(Device)->getString());

    if (!IsoLoader::savePreset(retroDream, preset)) {
        retroDream->showStatus("PRESET ERROR", "COULD NOT WRITE TO " + Utility::toUpper(preset.presetPath));
    }

    values = getValues();
    dirty = false;
}

std::vector<std::string> PresetMenu::getAddresses() {
    // same addresses as dreamshell iso loader
    return {
            "0X8C000100",
            "0X8C001100",
            "0X8C001200",
            "0X8C004000",
            "0X8C004800",
            "0X8C005000",
            "0X8C008000",
            "0X8CFC0000",
            "0X8CFD0000",
            "0X8CFE0000",
            "0X8CFE8000",
            "0X8CFF0000",
            "0X8CFF4800",
            "0X8DFC0000"
    };
}
