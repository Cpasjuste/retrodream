//
// Created by cpasjuste on 15/01/2020.
//

#include <algorithm>
#include <cmath>
#include "cross2d/c2d.h"
#include "main.h"
#include "utility.h"
#include "isoloader.h"
#include "retroio.h"
#include "systemmenu.h"
#include "screenmenu.h"
#include "skintex.h"
#include "gdplay.h"
#include "flash/bioscalls.h"
#include "backgroundtex.h"
#include "debugstats.h"
#include "vmu.h"
#include "effects.h"
#include "serialport.h"
#include "serialserver.h"

#ifdef __DREAMCAST__
extern "C" {
#include "ds/include/fs.h"
#include "ds/include/isoldr.h"
#ifndef NDEBUG
#include <arch/gdb.h>
#include <dc/fs_dcload.h>
#include <dc/scif.h>
#endif
}
#endif

using namespace c2d;

#ifdef __DREAMCAST__
// old boot loaders (dreamboot, built with a kos from 2020) leave the hard drive selected on the g1 bus. since november 2023,
// kos doesn't select the gd-rom drive before using the bios functions: "cdrom_init" waits forever, before "main".
// same fix as dreamshell ("Fix booting from old bootloaders"). called before the bss is cleared: only use registers
static void earlyInit() {
    // retail consoles only (not naomi)
    if (((*(volatile uint32_t *) 0xa05f74b0 >> 4) & 0x0f) != 0) {
        return;
    }
    // wait for the end of the last transfer (BSY | DRQ), with a limit
    for (int i = 0; i < 0x100000 && (*(volatile uint8_t *) 0xa05f7018 & 0x88); i++) {}
    // clear the drive interrupt, then select the master
    (void) *(volatile uint8_t *) 0xa05f709c;
    *(volatile uint8_t *) 0xa05f7098 = 0;
    for (int i = 0; i < 5; i++) {
        // 400ns
        (void) *(volatile uint8_t *) 0xa05f7018;
    }
}

KOS_INIT_EARLY(earlyInit);
#endif

static Renderer *render = nullptr;
static RetroDream *retroDream = nullptr;
static RetroConfig *retroConfig = nullptr;
static Skin *skin = nullptr;
// created once, persist across skin changes
static c2d::Text *debugText = nullptr;
static NeonScene *neonScene = nullptr;

// position of the sun when the ui is hidden
#define CENTER_ALONE 320.0f
// startup animation: when the ui appears (seconds)
#define INTRO_UI_TIME 1.8f
#define WARP_DURATION 1.25f

// startup: the grid is lit line by line while loading
class LoadingScreen : public Rectangle {

public:

    // number of "retroDebug" calls during the startup, more or less
    static const int STEPS = 16;

    LoadingScreen(NeonScene *s, const Vector2f &size) : Rectangle(size), scene(s) {}

    void next() {
        step++;
    }

    void onDraw(Transform &transform, bool draw) override {
        progress += (fx::clamp01((float) step / STEPS) * 0.8f - progress) * 0.35f;
        if (draw) {
            scene->setCenter(CENTER_ALONE);
            scene->setIntro(progress, 0, 0);
            scene->draw();
        }
        Rectangle::onDraw(transform, draw);
    }

    float progress = 0;

private:

    NeonScene *scene;
    int step = 0;
};

static LoadingScreen *loadingScreen = nullptr;

RetroDream::RetroDream(c2d::Renderer *r, Skin::CustomShape *_shape, NeonScene *neon, bool intro)
        : SkinRect(_shape), whiteVertices(PrimitiveType::TriangleStrip) {
    render = r;
    Vector2f size = SkinRect::getSize();

    debugText->setFillColor(skin->getColor(Skin::ColorDebugText));
    debugText->setPosition(16, size.y - 16);
    debugText->setVisibility(Visibility::Visible);

    // the renderer clear color is the background color (see createRetroDream):
    // don't fill the whole screen a second time, only the outline is needed
    SkinRect::setFillColor(Color::Transparent);

    /// background image (optional, drawn inside the background shape)
    std::string bgPath = skin->getImagePath(Skin::Id::BackgroundShape, "image");
    if (!bgPath.empty()) {
        auto bgTex = new BackgroundTex(bgPath);
        if (bgTex->available) {
            bgTex->setFilter(skin->getInt(Skin::Id::BackgroundShape, "image_filter") == 1 ?
                             Texture::Filter::Point : Texture::Filter::Linear);
            bgTex->setSize(size);
            bgTex->setCornersRadius(getCornersRadius());
            bgTex->setCornerPointCount(CORNER_POINTS);
            Shape::add(bgTex);
        } else {
            printf("RetroDream: could not load background image (%s)\n", bgPath.c_str());
            delete (bgTex);
        }
    } else if (skin->getInt(Skin::Id::BackgroundShape, "scene") == 1) {
        /// 3d background (drawn before us, see onDraw)
        scene = neon;
        artCards = new ArtCards(scene, render->getIo(), getIo()->getDataPath() + "medias/"
                                                        + retroConfig->get(RetroConfig::PreviewImagePath) + "/");
    }

    /// header text
    retroDebug("LOADING HEADER BOX...");
    Skin::CustomShape shape = skin->getShape(Skin::Id::FilerPathShape);
    header = new Header(&shape);
    Shape::add(header);

    /// logo texture
    shape = skin->getShape(Skin::Id::LogoShape);
    std::string logoPath = skin->getImagePath(Skin::Id::LogoShape, "image");
    if (logoPath == render->getIo()->getRomFsPath() + "skin/neon_logo.png") {
        // built-in logo: animated
        logo = neonLogo = new NeonLogo(shape.rect, logoPath);
        logo->setOrigin(shape.origin);
        logoPosition = logo->getPosition();
        Shape::add(logo);
    } else {
        auto logoTex = new C2DTexture(logoPath.empty() ? render->getIo()->getRomFsPath() + "skin/splash.png" : logoPath);
        logoTex->setOrigin(shape.origin);
        logoTex->setPosition(shape.rect.left, shape.rect.top);
        logoTex->setSize(shape.rect.width, shape.rect.height);
        logoTex->setFillColor(shape.color);
        logoTex->setOutlineColor(shape.outlineColor);
        logoTex->setOutlineThickness(shape.outlineSize);
        Shape::add(logoTex);
        logo = logoTex;
    }

    retroDebug("LOADING HELP BOX...");
    shape = skin->getShape(Skin::Id::HelpShape);
    helpBox = new HelpBox(this, &shape);
    Shape::add(helpBox);

    /// preview box
    retroDebug("LOADING PREVIEW IMAGE BOX...");
    shape = skin->getShape(Skin::Id::PreviewImageShape);
    preview = new Preview(&shape, getIo());
    Shape::add(preview);

    /// preview box (video)
    retroDebug("LOADING PREVIEW VIDEO BOX...");
    UiSound::init();
    shape = skin->getShape(Skin::Id::PreviewVideoShape);
    previewVideo = new PreviewVideo(this, &shape);
    Shape::add(previewVideo);

    /// filers
    retroDebug("LOADING GAMES...");
    shape = skin->getShape(Skin::Id::FilerShape);
    filer = new Filer(this, &shape);
    filer->restorePosition();
    Shape::add(filer);

    retroDebug("LOADING GAME MENU...");
    shape = skin->getShape(Skin::Id::MenuShape);
    Skin::CustomShape presetShape = PresetMenu::getShape(shape, render->getSize());
    presetMenu = new PresetMenu(this, &presetShape);
    Shape::add(presetMenu);

    retroDebug("LOADING FILE MENU...");
    fileMenu = new FileMenu(this, &shape);
    Shape::add(fileMenu);

    retroDebug("LOADING SYSTEM MENU...");
    systemMenu = new SystemMenu(this, &shape);
    Shape::add(systemMenu);

    retroDebug("LOADING REGION FREE MENU...");
    regionFreeMenu = new RegionFreeMenu(this, &shape);
    Shape::add(regionFreeMenu);

    retroDebug("LOADING SCREEN MENU...");
    screenMenu = new ScreenMenu(this, &shape);
    Shape::add(screenMenu);

    retroDebug("LOADING OPTIONS MENU...");
    Skin::CustomShape optionShape = OptionMenu::getShape(shape, render->getSize());
    optionMenu = new OptionMenu(this, &optionShape);
    Shape::add(optionMenu);

    retroDebug("LOADING CREDITS...");
    FloatRect CreditsRect = {
            size.x / 2, size.y / 2,
            PERCENT(size.x, 75), PERCENT(size.y, 75)
    };
    credits = new Credits(this, CreditsRect);
    credits->setOrigin(Origin::Center);
    credits->setFillColor(skin->getColor(Skin::ColorCredits));
    credits->setOutlineColor(skin->getColor(Skin::ColorCreditsOutline));
    credits->setOutlineThickness(3);
    Shape::add(credits);

    progressBox = new ProgressBox(this, skin->getColor(Skin::ColorDialog),
                                  skin->getColor(Skin::ColorDialogOutline),
                                  skin->getColor(Skin::ColorDialogText));
    progressBox->getTitle()->setFillColor(skin->getColor(Skin::ColorDialogTitle));
    Shape::add(progressBox);

    messageBox = new MessageBox(progressBox->getLocalBounds(), render->getInput(), render->getFont(), FONT_SIZE);
    messageBox->setPosition(progressBox->getPosition());
    messageBox->setOrigin(Origin::Center);
    messageBox->setFillColor(progressBox->getFillColor());
    messageBox->setOutlineColor(progressBox->getOutlineColor());
    messageBox->setOutlineThickness(progressBox->getOutlineThickness());
    messageBox->setSelectedColor(skin->getColor(Skin::ColorButton),
                                 skin->getColor(Skin::ColorButtonSelectedOutline));
    messageBox->setNotSelectedColor(skin->getColor(Skin::ColorButton),
                                    skin->getColor(Skin::ColorButtonOutline));
    // the default maximum height is too small: the title is not drawn
    messageBox->getTitleText()->setSizeMax(messageBox->getSize().x - FONT_SIZE * 2, 0);
    messageBox->getTitleText()->setFillColor(skin->getColor(Skin::ColorDialogTitle));
    messageBox->getMessageText()->setFillColor(skin->getColor(Skin::ColorDialogText));
    Shape::add(messageBox);

    statusBox = new StatusBox({9, size.y - 2, size.x - 16, FONT_SIZE * 3 + 2},
                              skin->getColor(Skin::ColorError), skin->getColor(Skin::ColorTextOutline));
    statusBox->setOrigin(Origin::BottomLeft);
    Shape::add(statusBox);

    fpsText = new Text("60", FONT_SIZE);
    fpsText->setFillColor(Color::Red);
    fpsText->setOrigin(Origin::BottomRight);
    fpsText->setPosition(RectangleShape::getSize().x - 8, RectangleShape::getSize().y - 8);
    fpsText->setVisibility(showFps ? Visibility::Visible : Visibility::Hidden);
    Shape::add(fpsText);

    inputDelay = retroConfig->getInt(RetroConfig::InputDelay);
    render->getInput()->setRepeatDelay(inputDelay);
    // only what is used to scroll: the other buttons must not do their action twice when they are held
    render->getInput()->setRepeatButtons(Input::Button::Up | Input::Button::Down | Input::Button::Left
                                         | Input::Button::Right | Input::Button::LT | Input::Button::RT);
    timer.restart();

    // the preview boxes are not needed there: they are hidden when the panels are moving
    frameColor = getOutlineColor();
    addPanel(header, nullptr, {0, -90});
    addPanel(filer, filer, {-size.x * 0.75f, 0});
    addPanel(helpBox, helpBox, {size.x * 0.5f, 60});
    sceneCenter = scene ? CENTER_ALONE : NeonScene::SUN_CENTER_X;
    applyOptions();
    mode = intro && scene && neonLogo ? Mode::Intro : Mode::Ui;
    updatePanels();

    retroDebug("ALMOST DONE...");
    // the debug text is drawn behind us, hide it so it doesn't show through translucent skins
    debugText->setVisibility(Visibility::Hidden);
}

void RetroDream::addPanel(C2DObject *rect, SkinRect *skinRect, const Vector2f &direction) {
    Vector2f center;
    if (skinRect) {
        const Vector2f size = skinRect->getSize();
        center = skinRect->getTransform().transformPoint(size.x / 2, size.y / 2);
    }
    panels.push_back({rect, skinRect, rect->getPosition(), center, direction});
}

// 3d rotation while they are flying, one after the other
void RetroDream::updatePanels() {
    const float delay = 0.18f, count = (float) panels.size();
    // screen border
    Color border = frameColor;
    border.a = (uint8_t) ((float) frameColor.a * fx::smooth(panelsRatio));
    setOutlineColor(border);
    for (size_t i = 0; i < panels.size(); i++) {
        const Panel &panel = panels[i];
        const float away = 1 - fx::easeOut(panelsRatio * (1 + delay * (count - 1)) - delay * (float) i);
        panel.rect->setPosition(panel.position.x + panel.direction.x * away,
                                panel.position.y + panel.direction.y * away);
        if (panel.skinRect) {
            panel.skinRect->setRotation3d(away * (panel.direction.x < 0 ? 0.9f : -0.9f), panel.center);
        }
    }
}

bool RetroDream::isUiReady() const {
    return mode == Mode::Ui && panelsRatio >= 1;
}

void RetroDream::applyOptions() {
    UiSound::setEnabled(retroConfig->getInt(RetroConfig::Sounds) != 0);
    attractDelay = retroConfig->getInt(RetroConfig::AttractDelay);
    const std::string error = SerialServer::setAlwaysOn(retroConfig->getInt(RetroConfig::SerialAlwaysOn) != 0);
    if (!error.empty()) {
        // not disabled in the configuration: the sd card may be removed
        printf("SerialServer: %s\n", error.c_str());
    }
    if (scene) {
        const int time = retroConfig->getInt(RetroConfig::TimeOfDay);
        scene->setTimeOfDay(time >= NeonScene::Auto && time <= NeonScene::Night ?
                            (NeonScene::TimeOfDay) time : NeonScene::Auto);
    }
}

void RetroDream::setMode(Mode value) {
    mode = value;
    modeTime = 0;
    idleClock.restart();
    if (mode == Mode::Attract || mode == Mode::Warp) {
        preview->unload();
        previewVideo->unload();
    }
    if (artCards) {
        artCards->setActive(mode == Mode::Attract);
    }
    if (scene) {
        scene->setAlone(mode == Mode::Attract);
    }
}

void RetroDream::updateMode(unsigned int keys) {
    const float delta = std::min(modeClock.restart().asSeconds(), 0.1f);
    modeTime += delta;

    if (keys == 0) {
        ignoreInput = false;
    } else if (keys != Input::Button::Delay) {
        idleClock.restart();
    }

    // attract mode: only from the list
    const bool dialog = progressBox->isVisible() || messageBox->isVisible();
    if (dialog && mode == Mode::Attract) {
        // opened without any input (serial client)
        setMode(Mode::Ui);
    }
    if (dialog || optionMenu->isVisible() || presetMenu->isVisible() || fileMenu->isVisible()
        || systemMenu->isVisible() || regionFreeMenu->isVisible() || screenMenu->isVisible()
        || credits->isVisible() || !isUiReady()) {
        idleClock.restart();
    } else if (scene && attractDelay > 0 && idleClock.getElapsedTime().asSeconds() > (float) attractDelay) {
        setMode(Mode::Attract);
    }

    float white = 0;
    if (mode == Mode::Intro) {
        // the first rows are already lit (see LoadingScreen)
        scene->setIntro(0.8f + modeTime * 0.6f, fx::easeOut((modeTime - 0.1f) / 1.3f), fx::smooth(modeTime / 1.1f));
        neonLogo->setReveal((modeTime - 0.65f) / 0.95f, (modeTime - 1.15f) / 0.75f);
        if (modeTime > INTRO_UI_TIME) {
            scene->setIntro(1, 1, 1);
            neonLogo->setReveal(1, 1);
            setMode(Mode::Ui);
        }
    } else if (mode == Mode::Warp) {
        const float t = fx::clamp01(modeTime / (WARP_DURATION - 0.15f));
        if (scene) {
            scene->setWarp(t * t);
        }
        if (neonLogo) {
            neonLogo->setZoom(1 + 5 * t * t * t, 1.35f - t * 1.6f);
        }
        white = fx::smooth((t - 0.55f) / 0.45f);
    }
    whiteRatio = white;

    // panels
    const float ratio = fx::approach(panelsRatio, mode == Mode::Ui ? 1 : 0, delta / (mode == Mode::Warp ? 0.5f : 0.75f));
    if (ratio != panelsRatio) {
        panelsRatio = ratio;
        updatePanels();
    }

    // the sun goes to the middle of the screen, then from one side to the other
    if (scene) {
        const float target = mode == Mode::Ui ? NeonScene::SUN_CENTER_X :
                             mode == Mode::Attract ? CENTER_ALONE + 70 * std::sin(modeTime * 0.13f) : CENTER_ALONE;
        sceneCenter += (target - sceneCenter) * (1 - std::exp(-delta * 4));
        if (std::fabs(target - sceneCenter) < 0.4f) {
            sceneCenter = target;
        }
        scene->setCenter(sceneCenter);
        if (neonLogo) {
            logo->setPosition(logoPosition.x + sceneCenter - NeonScene::SUN_CENTER_X, logoPosition.y);
        }
        artCards->update(delta);

        // follow the list
        const int index = filer->getIndex();
        if (filerPath != filer->getPath()) {
            filerPath = filer->getPath();
        } else if (index != filerIndex && isUiReady()) {
            scene->push(index - filerIndex);
        }
        filerIndex = index;
    }

    // controller screen, not when the memory card may be in use
    if (!dialog) {
        Filer::RetroFile *file = isUiReady() ? filer->getSelectionPtr() : nullptr;
        vmu_update(file && file->isGame ? file->data.name : "", previewVideo->isVisible());
    }
}

void RetroDream::stopLoading() {
    preview->stop();
    previewVideo->unload();
    if (artCards) {
        artCards->stop();
    }
}

void RetroDream::warp() {
    setMode(Mode::Warp);
    // nothing must be running when the game is started
    stopLoading();
    UiSound::play(UiSound::Warp);
    while (modeTime < WARP_DURATION) {
        render->flip(true, false);
    }
    // start games and programs in the console's default mode, they set their own after
    ScreenMenu::setRefreshRate(60);
}

void RetroDream::unwarp() {
    ScreenMenu::apply(render, retroConfig);
    if (scene) {
        scene->setWarp(0);
    }
    if (neonLogo) {
        neonLogo->setZoom(1, 1);
    }
    setMode(Mode::Ui);
    ignoreInput = true;
}

void RetroDream::playSound(unsigned int keys) {
    if (keys & (Input::Button::A | Input::Button::X | Input::Button::Y | Input::Button::Start)) {
        UiSound::play(UiSound::Confirm);
    } else if (keys & Input::Button::B) {
        UiSound::play(UiSound::Back);
    } else if (keys & (Input::Button::Up | Input::Button::Down | Input::Button::Left | Input::Button::Right
                       | Input::Button::LT | Input::Button::RT)) {
        // not for each line when scrolling quickly
        if (moveSoundClock.getElapsedTime().asMilliseconds() > 70) {
            moveSoundClock.restart();
            UiSound::play(UiSound::Move);
        }
    }
}

bool RetroDream::onInput(c2d::Input::Player *players) {
    unsigned int keys = players[0].buttons;

    if (keys & Input::Button::Quit) {
        quit = true;
        return true;
    }

    // any button skips the startup, or leaves the attract mode
    if (mode != Mode::Ui) {
        if (mode == Mode::Intro) {
            modeTime = INTRO_UI_TIME;
        } else if (mode == Mode::Attract) {
            setMode(Mode::Ui);
        }
        ignoreInput = true;
        return true;
    }
    if (ignoreInput) {
        return true;
    }

    playSound(keys);

    if (systemMenu->isVisible() || regionFreeMenu->isVisible() || screenMenu->isVisible() || credits->isVisible()
        || progressBox->isVisible() || messageBox->isVisible()) {
        return C2DObject::onInput(players);
    }

    // the buttons may be pressed one after the other
    const unsigned int held = render->getInput()->getHeldButtons();
    if ((held & Input::Button::Y) && (held & Input::Button::LT) && (held & Input::Button::RT)) {
        RetroUtility::screenshot(this, getIo()->getScreenshotPath());
        // only one, even if the buttons are held
        ignoreInput = true;
        return true;
    } else if (keys & Input::Button::X && !optionMenu->isVisible() && !presetMenu->isVisible()) {
        preview->unload();
        previewVideo->unload();
        optionMenu->setVisibility(Visibility::Hidden, true);
        presetMenu->setVisibility(Visibility::Hidden, true);
        fileMenu->setVisibility(fileMenu->isVisible() ?
                                Visibility::Hidden : Visibility::Visible, true);
    } else if (keys & Input::Button::Y && !optionMenu->isVisible()) {
        Filer::RetroFile file = filer->getSelection();
        if (file.isGame) {
            preview->unload();
            previewVideo->unload();
            optionMenu->setVisibility(Visibility::Hidden, true);
            fileMenu->setVisibility(Visibility::Hidden, true);
            presetMenu->setVisibility(presetMenu->isVisible() ?
                                      Visibility::Hidden : Visibility::Visible, true);
        }
    } else if (keys & Input::Button::Start) {
        preview->unload();
        previewVideo->unload();
        fileMenu->setVisibility(Visibility::Hidden, true);
        presetMenu->setVisibility(Visibility::Hidden, true);
        optionMenu->setVisibility(optionMenu->isVisible() ?
                                  Visibility::Hidden : Visibility::Visible, true);
    }

    return C2DObject::onInput(players);
}

void RetroDream::onUpdate() {
#if defined(__DREAMCAST__) && !defined(NDEBUG)
    DebugStats::uiAlive();
#endif

    // handle key repeat delay
    unsigned int keys = render->getInput()->getButtons(0);
    if (keys != Input::Button::Delay) {
        bool changed = (oldKeys ^ keys) != 0;
        oldKeys = keys;
        if (!changed) {
            if (timer.getElapsedTime().asSeconds() > 5) {
                render->getInput()->setRepeatDelay(inputDelay / 12);
            } else if (timer.getElapsedTime().asSeconds() > 3) {
                render->getInput()->setRepeatDelay(inputDelay / 8);
            } else if (timer.getElapsedTime().asSeconds() > 1) {
                render->getInput()->setRepeatDelay(inputDelay / 4);
            }
        } else {
            render->getInput()->setRepeatDelay(inputDelay);
            timer.restart();
        }
    }

    updateMode(keys);
    preview->setLightLoop(!previewVideo->isVisible());

    // the logo is behind the preview image: don't draw it, once the preview animation is done
    if (!preview->isVisible()) {
        logoClock.restart();
        logo->setVisibility(Visibility::Visible);
    } else if (logo->isVisible() && logoClock.getElapsedTime().asSeconds() > 1) {
        const FloatRect image = preview->getGlobalBounds();
        const Vector2f center = {logo->getPosition().x + logo->getSize().x / 2,
                                 logo->getPosition().y + logo->getSize().y / 2};
        if (logo->getOrigin() == Origin::TopLeft && image.contains(center)
            && image.width > logo->getSize().x * 0.95f && image.height > logo->getSize().y * 0.95f) {
            logo->setVisibility(Visibility::Hidden);
        }
    }

    // nothing can be seen behind the previews
    if (!preview->isVisible() || !previewVideo->isVisible()) {
        sceneClock.restart();
    }
    if (scene) {
        // wait for the end of the previews animation
        FloatRect hidden;
        if (sceneClock.getElapsedTime().asSeconds() > 2) {
            const FloatRect image = preview->getGlobalBounds(), video = previewVideo->getGlobalBounds();
            const float left = std::max(image.left, video.left), top = std::min(image.top, video.top);
            const float right = std::min(image.left + image.width, video.left + video.width);
            const float bottom = std::max(image.top + image.height, video.top + video.height);
            // one above the other (there's a small gap between them)
            if (right > left && std::fabs(video.top - image.top - image.height) < 32) {
                hidden = {left, top, right - left, bottom - top};
            }
        }
        scene->setHiddenArea(hidden);
    }

    // gd play
    if (isUiReady() && !progressBox->isVisible() && gdCheckClock.getElapsedTime().asSeconds() > 5) {
        bool loaded = GDPlay::isLoaded();
        GDPlay::check(this);
        // show or hide "cd"
        if (loaded != GDPlay::isLoaded() && filer->getPath() == "/") {
            filer->refresh();
        }
        gdCheckClock.restart();
    }

    // fps
    if (showFps) {
        snprintf(fpsBuffer, 4, "%i", (int) render->getFps());
        fpsText->setString(fpsBuffer);
    }

    RectangleShape::onUpdate();
}

void RetroDream::onDraw(c2d::Transform &transform, bool draw) {
    if (draw && scene) {
        scene->draw();
        artCards->draw();
    }

    if (draw && scene && neonLogo && panelsRatio <= 0) {
        // the ui is out of the screen: only draw the logo
        SkinRect::onDraw(transform, false);
        Transform combined = transform * getTransform();
        neonLogo->onDraw(combined, true);
    } else {
        SkinRect::onDraw(transform, draw);
    }

    if (draw && whiteRatio > 0) {
        const Vector2f size = render->getSize();
        const Color color = {255, 255, 255, (uint8_t) (255 * whiteRatio)};
        whiteVertices.clear();
        whiteVertices.append({{0, 0}, color});
        whiteVertices.append({{size.x, 0}, color});
        whiteVertices.append({{0, size.y}, color});
        whiteVertices.append({{size.x, size.y}, color});
        whiteVertices.update();
        Transform identity = Transform::Identity;
        c2d_renderer->draw(&whiteVertices, identity, nullptr);
    }
}

RetroDream::~RetroDream() {
    // waits for its loading thread
    delete (artCards);
    // before the audio driver is stopped (see PreviewVideo)
    UiSound::shutdown();
}

RetroConfig *RetroDream::getConfig() {
    return retroConfig;
}

Skin *RetroDream::getSkin() {
    return skin;
}

void RetroDream::showStatus(const std::string &title, const std::string &msg) {
    showStatus(title, msg, skin->getColor(Skin::ColorError));
}

void RetroDream::showStatus(const std::string &title, const std::string &msg, const c2d::Color &color) {
    if (statusBox != nullptr) {
        statusBox->show(title, msg, color);
    }
}

void RetroDream::showSuccess(const std::string &title, const std::string &msg) {
    showStatus(title, msg, skin->getColor(Skin::ColorSuccess));
}

void RetroDream::requestSkin(const std::string &name) {
    skinRequest = name;
}

std::string RetroDream::getSkinRequest() const {
    return skinRequest;
}

void retroDebug(const char *fmt, ...) {
    if (debugText) {
        va_list args;
        char buffer[512];

        memset(buffer, 0, 512);
        va_start(args, fmt);
        vsnprintf(buffer, MAX_PATH, fmt, args);
        va_end(args);

        debugText->setString(Utility::toUpper(buffer));
        if (loadingScreen) {
            loadingScreen->next();
            render->flip();
        }
        render->flip();
    }
}

static void createRetroDream(bool intro) {
    Skin::CustomShape shape = skin->getShape(Skin::Id::BackgroundShape);
    // clear color is visible while (re)building the ui
    render->setClearColor(shape.color);
    retroDream = new RetroDream(render, &shape, neonScene, intro);
    render->add(retroDream);
}

// rebuild the whole ui with a new skin (called between frames, never from inside the ui objects)
static void changeSkin(RetroIo *retroIo, const std::string &name) {
    printf("changeSkin: %s\n", name.c_str());

    // restore filer position after rebuild
    retroDream->getFiler()->savePosition(false);
    retroConfig->set(RetroConfig::SkinName, name);

    delete (retroDream);
    retroDream = nullptr;
    delete (skin);
    skin = new Skin(retroIo, name);

    createRetroDream(false);
    retroDream->getOptionMenu()->setVisibility(Visibility::Visible, true);
    ((OptionMenu *) retroDream->getOptionMenu())->selectSkin();
    retroDream->showSuccess("SKIN", Skin::getDisplayName(name) + " SKIN LOADED");
}

int main(int argc, char *argv[]) {

    (void) argv[argc - 1];

    // after a game: stop its sound effects now, they're noisy
    UiSound::resetDsp();

#if defined(__DREAMCAST__)
#ifndef NDEBUG
    //gdb_init();
    // started without the dcload console (dc-tool-ser -n): kos uses the serial port directly, at 115200 bauds.
    // with the dcload console, the serial port belongs to dcload: don't touch it
    if (dcload_type != DCLOAD_TYPE_SER) {
        // let the last characters go. not scif_flush: it may wait for a flag which is never set if the port is already
        // idle, then kos disables the serial output
        thd_sleep(5);
        scif_set_parameters(SERIAL_BAUD, 1);
        scif_init();
        printf("RetroDream: serial console at %i bauds\n", SERIAL_BAUD);
    }
#endif
#if defined(DS_FATFS_DEBUG)
    // fatfs debug messages use DBG_DEBUG level
    dbglog_set_level(DBG_DEBUG);
#endif
#endif

    // after a game: remove the iso loader
    BiosCalls::restore();

    /// render
    render = new C2DRenderer({640, 480});

    /// vmu
    vmu_draw_version();

    /// startup screen
    render->setClearColor({2, 1, 8});
    neonScene = new NeonScene(render->getSize(), render->getIo()->getRomFsPath() + "skin/neon_grid.png");
    loadingScreen = new LoadingScreen(neonScene, render->getSize());
    render->add(loadingScreen);
    render->flip();

    /// font (created once: renderer deletes the previous font on change, texts would keep a dangling pointer)
    auto font = new BMFont();
    font->loadFromFile(render->getIo()->getRomFsPath() + "skin/future.fnt");
    font->setOffset({0, 1});
    render->setFont(font);

    /// loading text (color updated by the skin)
    debugText = new Text("LOADING...", FONT_SIZE);
    debugText->setOrigin(Origin::BottomLeft);
    debugText->setPosition(16, render->getSize().y - 16);
    debugText->setFillColor({70, 225, 255});
    render->add(debugText);

#ifdef __DREAMCAST__
    retroDebug("MOUNTING HDD...");
    InitIDE();
#ifdef NDEBUG
    retroDebug("MOUNTING SDCARD...");
    InitSDCard();
#endif
#ifdef __EMBEDDED_MODULE_DEBUG__
    fs_iso_init();
#endif
#endif

    /// config
    auto retroIo = new RetroIo();
    retroConfig = new RetroConfig(retroIo);
    render->setIo(retroIo);
    ScreenMenu::apply(render, retroConfig);

    /// skin
    std::string skinName = retroConfig->get(RetroConfig::SkinName);
    std::vector<std::string> skins = Skin::getList(retroIo);
    if (std::find(skins.begin(), skins.end(), skinName) == skins.end()) {
        printf("main: skin '%s' not found, using neon skin\n", skinName.c_str());
        skinName = SKIN_NEON;
        retroConfig->set(RetroConfig::SkinName, skinName);
    }
    skin = new Skin(retroIo, skinName);

#ifdef __DREAMCAST__
    /// dreamshell environment, used by isoldr (loaders, presets, vmu, firmwares...):
    /// PATH: dreamshell root directory, HOME: dreamshell home directory
    std::string dsRoot = retroIo->getDsPath();
    if (Utility::endsWith(dsRoot, "/")) {
        dsRoot.pop_back();
    }
    setenv("PATH", dsRoot.c_str(), 1);
    setenv("HOME", (dsRoot + "/home").c_str(), 1);
#endif

    /// main rect
    createRetroDream(true);

    /// cleanup startup screen
    delete (loadingScreen);
    loadingScreen = nullptr;
    UiSound::play(UiSound::Start);

#ifdef __DREAMCAST__
    cdrom_spin_down();
#endif

    // let's go
    while (!retroDream->quit) {
        render->flip();
#if defined(__DREAMCAST__) && !defined(NDEBUG)
        DebugStats::update();
#endif
        if (!retroDream->getSkinRequest().empty()) {
            changeSkin(retroIo, retroDream->getSkinRequest());
        }
        SerialServer::autoStart(retroDream);
    }

    // delete retrodream first (stops its threads, like the preview video decoder thread),
    // the renderer would delete it after its own cleanup (threads using a partially destroyed renderer)
    delete (retroDream);
    retroDream = nullptr;
    delete (neonScene);
    delete (render);

#ifdef __DREAMCAST__
#ifdef __EMBEDDED_MODULE_DEBUG__
    fs_iso_shutdown();
#endif
#endif

    return 0;
}
