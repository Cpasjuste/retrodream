//
// Screen size and position, to fit any tv
//

#include <algorithm>
#include <cmath>
#include "cross2d/c2d.h"
#include "main.h"
#include "screenmenu.h"

#ifdef __DREAMCAST__

#include <dc/pvr.h>
#include <dc/video.h>

// kos private function: display the last rendered frame
extern "C" void pvr_sync_view(void);

#endif

using namespace c2d;

// percents
#define SCALE_MIN 80
#define SCALE_MAX 100
// pixels
#define POSITION_MAX 32
#define POSITION_STEP 2

static bool isVga() {
#ifdef __DREAMCAST__
    return vid_check_cable() == CT_VGA;
#else
    return false;
#endif
}

static int clampInt(int value, int min, int max) {
    return std::max(min, std::min(value, max));
}

ScreenMenu::ScreenMenu(RetroDream *rd, Skin::CustomShape *shape) : Menu(rd, shape) {
    title->setString("SCREEN");

    std::vector<std::string> scales, positions;
    for (int i = SCALE_MIN; i <= SCALE_MAX; i++) {
        scales.push_back(std::to_string(i) + "%");
    }
    for (int i = -POSITION_MAX; i <= POSITION_MAX; i += POSITION_STEP) {
        positions.push_back((i > 0 ? "+" : "") + std::to_string(i));
    }

    config.addOption({"SCALE X", scales, 0, ScaleX});
    config.addOption({"SCALE Y", scales, 0, ScaleY});
    config.addOption({"POSITION X", positions, 0, PositionX});
    config.addOption({"POSITION Y", positions, 0, PositionY});
    std::vector<std::string> rates = {"60HZ"};
    if (!isVga()) {
        rates.emplace_back("50HZ");
    }
    config.addOption({"REFRESH", rates, 0, Refresh});
    config.addOption({"RESET", "GO", Reset});

    frame = new RectangleShape(FloatRect{0, 0, rd->getSize().x, rd->getSize().y});
    frame->setFillColor(Color::Transparent);
    frame->setOutlineColor(Color::White);
    frame->setOutlineThickness(6);
    frame->setVisibility(Visibility::Hidden);
    rd->add(frame);

    // don't jump from the smallest to the largest size
    configBox->setLoopEnable(false);
    loadOptions();
}

void ScreenMenu::apply(Renderer *renderer, RetroConfig *cfg) {
    const Vector2f size = renderer->getSize();
    // the config file may have been edited by hand: be sure the menu can always be seen
    const int scaleX = clampInt(cfg->getInt(RetroConfig::ScreenScaleX), SCALE_MIN, SCALE_MAX);
    const int scaleY = clampInt(cfg->getInt(RetroConfig::ScreenScaleY), SCALE_MIN, SCALE_MAX);
    const int x = clampInt(cfg->getInt(RetroConfig::ScreenX), -POSITION_MAX, POSITION_MAX);
    const int y = clampInt(cfg->getInt(RetroConfig::ScreenY), -POSITION_MAX, POSITION_MAX);

    const float width = std::round(size.x * (float) scaleX / 100), height = std::round(size.y * (float) scaleY / 100);
    renderer->setScreenArea({std::floor((size.x - width) / 2) + (float) x,
                             std::floor((size.y - height) / 2) + (float) y, width, height});

    setRefreshRate(cfg->getInt(RetroConfig::ScreenRefresh));
}

void ScreenMenu::setRefreshRate(int hz) {
#ifdef __DREAMCAST__
    const bool pal = hz == 50;
    if (isVga() || pal == ((vid_mode->flags & VID_PAL) != 0)) {
        return;
    }

    // same size and pixel format, only the video signal changes: the renderer doesn't need to be restarted
    pvr_wait_render_done();
    vid_set_mode(pal ? DM_640x480_PAL_IL : DM_640x480_NTSC_IL, vid_mode->pm);
    // vid_set_mode displays the start of the video memory, which isn't a frame
    pvr_sync_view();
#else
    printf("ScreenMenu::setRefreshRate: %i\n", hz);
#endif
}

void ScreenMenu::loadOptions() {
    RetroConfig *cfg = RetroDream::getConfig();
    const int scaleX = clampInt(cfg->getInt(RetroConfig::ScreenScaleX), SCALE_MIN, SCALE_MAX);
    const int scaleY = clampInt(cfg->getInt(RetroConfig::ScreenScaleY), SCALE_MIN, SCALE_MAX);
    const int x = clampInt(cfg->getInt(RetroConfig::ScreenX), -POSITION_MAX, POSITION_MAX);
    const int y = clampInt(cfg->getInt(RetroConfig::ScreenY), -POSITION_MAX, POSITION_MAX);
    config.getOption(ScaleX)->setArrayIndex(scaleX - SCALE_MIN);
    config.getOption(ScaleY)->setArrayIndex(scaleY - SCALE_MIN);
    config.getOption(PositionX)->setArrayIndex((x + POSITION_MAX) / POSITION_STEP);
    config.getOption(PositionY)->setArrayIndex((y + POSITION_MAX) / POSITION_STEP);
    config::Option *refresh = config.getOption(Refresh);
    refresh->setArrayIndex(refresh->getArray().size() > 1 && cfg->getInt(RetroConfig::ScreenRefresh) == 50 ? 1 : 0);
    configBox->load(&config);
}

void ScreenMenu::storeOptions() {
    RetroConfig *cfg = RetroDream::getConfig();
    // written to the file when the menu is closed
    cfg->setInt(RetroConfig::ScreenScaleX, config.getOption(ScaleX)->getArrayIndex() + SCALE_MIN, false);
    cfg->setInt(RetroConfig::ScreenScaleY, config.getOption(ScaleY)->getArrayIndex() + SCALE_MIN, false);
    cfg->setInt(RetroConfig::ScreenX,
                config.getOption(PositionX)->getArrayIndex() * POSITION_STEP - POSITION_MAX, false);
    cfg->setInt(RetroConfig::ScreenY,
                config.getOption(PositionY)->getArrayIndex() * POSITION_STEP - POSITION_MAX, false);
    // keep the setting used without a vga cable
    if (config.getOption(Refresh)->getArray().size() > 1) {
        cfg->setInt(RetroConfig::ScreenRefresh, config.getOption(Refresh)->getArrayIndex() ? 50 : 60, false);
    }
}

void ScreenMenu::setVisibility(c2d::Visibility visibility, bool tweenPlay) {
    Menu::setVisibility(visibility, tweenPlay);

    // called by the parent constructor too
    if (frame != nullptr) {
        frame->setVisibility(visibility);
    }

    if (visibility == Visibility::Visible) {
        retroDream->getFiler()->setSelectionBack();
        loadOptions();
        dirty = false;
    } else if (dirty) {
        dirty = false;
        RetroDream::getConfig()->save();
    }
}

bool ScreenMenu::onInput(c2d::Input::Player *players) {
    unsigned int keys = players[0].buttons;

    if (keys & Input::Button::B) {
        setVisibility(Visibility::Hidden, true);
        retroDream->getOptionMenu()->setVisibility(Visibility::Visible, true);
        return true;
    }

    if (keys & Input::Button::A) {
        auto option = configBox->getSelection();
        if (option != nullptr && option->getId() == Reset) {
            RetroConfig *cfg = RetroDream::getConfig();
            cfg->setInt(RetroConfig::ScreenScaleX, SCALE_MAX, false);
            cfg->setInt(RetroConfig::ScreenScaleY, SCALE_MAX, false);
            cfg->setInt(RetroConfig::ScreenX, 0, false);
            cfg->setInt(RetroConfig::ScreenY, 0, false);
            cfg->setInt(RetroConfig::ScreenRefresh, 60, false);
            loadOptions();
            configBox->reset();
            apply(retroDream->getRender(), cfg);
            dirty = true;
        }
        return true;
    }

    Menu::onInput(players);

    // live preview
    if (keys & (Input::Button::Left | Input::Button::Right)) {
        storeOptions();
        apply(retroDream->getRender(), RetroDream::getConfig());
    }

    return true;
}
