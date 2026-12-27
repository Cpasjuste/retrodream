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
#include "backgroundtex.h"
#include "debugstats.h"
#include "vmu.h"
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

static Renderer *render = nullptr;
static RetroDream *retroDream = nullptr;
static RetroConfig *retroConfig = nullptr;
static Skin *skin = nullptr;
static c2d::Text *debugText = nullptr;

RetroDream::RetroDream(c2d::Renderer *r, Skin::CustomShape *_shape) : SkinRect(_shape) {
    render = r;
    Vector2f size = SkinRect::getSize();

    // debug text (created once, persists across skin changes)
    if (debugText == nullptr) {
        debugText = new Text("LOADING...", FONT_SIZE);
        debugText->setOrigin(Origin::BottomLeft);
        render->add(debugText);
    }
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
        scene = new NeonScene(render->getSize(), render->getIo()->getRomFsPath() + "skin/neon_grid.png");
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
        logo = new NeonLogo(shape.rect, logoPath);
        logo->setOrigin(shape.origin);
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
    preview = new Preview(&shape);
    Shape::add(preview);

    /// preview box (video)
    retroDebug("LOADING PREVIEW VIDEO BOX...");
    shape = skin->getShape(Skin::Id::PreviewVideoShape);
    previewVideo = new PreviewVideo(this, &shape);
    Shape::add(previewVideo);

    /// filers
    retroDebug("LOADING GAMES...");
    std::string filerPath = retroConfig->get(RetroConfig::FilerPath);
    shape = skin->getShape(Skin::Id::FilerShape);
    filer = new Filer(this, &shape, retroConfig->get(RetroConfig::FilerPath));
    filer->getDir(filerPath);
    filer->setSelection(retroConfig->getInt(RetroConfig::FilerItem));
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
    optionMenu = new OptionMenu(this, &shape);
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
    timer.restart();

    retroDebug("ALMOST DONE...");
    // the debug text is drawn behind us, hide it so it doesn't show through translucent skins
    debugText->setVisibility(Visibility::Hidden);
}

bool RetroDream::onInput(c2d::Input::Player *players) {
    unsigned int keys = players[0].buttons;

    if (systemMenu->isVisible() || regionFreeMenu->isVisible() || screenMenu->isVisible() || credits->isVisible()
        || progressBox->isVisible() || messageBox->isVisible()) {
        return C2DObject::onInput(players);
    }

    if ((keys & Input::Button::Y) && (keys & Input::Button::LB) && (keys & Input::Button::RB)) {
        RetroUtility::screenshot(this, getIo()->getScreenshotPath());
    } else if (keys & Input::Button::X && !optionMenu->isVisible()) {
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

    if (keys & Input::Button::Quit) {
        quit = true;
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
    if (gdCheckClock.getElapsedTime().asSeconds() > 5) {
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
    }

    SkinRect::onDraw(transform, draw);
}

RetroDream::~RetroDream() {
    delete (scene);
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
        render->flip();
    }
}

static void createRetroDream() {
    Skin::CustomShape shape = skin->getShape(Skin::Id::BackgroundShape);
    // clear color is visible while (re)building the ui
    render->setClearColor(shape.color);
    retroDream = new RetroDream(render, &shape);
    render->add(retroDream);
}

// rebuild the whole ui with a new skin (called between frames, never from inside the ui objects)
static void changeSkin(RetroIo *retroIo, const std::string &name) {
    printf("changeSkin: %s\n", name.c_str());

    // restore filer position after rebuild
    retroConfig->set(RetroConfig::FilerPath, retroDream->getFiler()->getPath(), false);
    retroConfig->setInt(RetroConfig::FilerItem, retroDream->getFiler()->getIndex(), false);
    retroConfig->set(RetroConfig::SkinName, name);

    delete (retroDream);
    retroDream = nullptr;
    delete (skin);
    skin = new Skin(retroIo, name);

    createRetroDream();
    retroDream->getOptionMenu()->setVisibility(Visibility::Visible, true);
    ((OptionMenu *) retroDream->getOptionMenu())->selectSkin();
    retroDream->showSuccess("SKIN", Skin::getDisplayName(name) + " SKIN LOADED");
}

int main(int argc, char *argv[]) {

    (void) argv[argc - 1];

#if defined(__DREAMCAST__)
#ifndef NDEBUG
    //gdb_init();
    // started without the dcload console (dc-tool-ser -n): kos uses the serial port directly, at 115200 bauds.
    // with the dcload console, the serial port belongs to dcload: don't touch it
    if (dcload_type != DCLOAD_TYPE_SER) {
        scif_flush();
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

    /// render
    render = new C2DRenderer({640, 480});

    /// vmu
    vmu_draw_version();

    /// splash
    auto splash = new C2DRectangle({0, 0, render->getSize().x, render->getSize().y});
    splash->setFillColor(Color::White);
    render->add(splash);
    auto splashTex = new C2DTexture(render->getIo()->getRomFsPath() + "skin/splash.png");
    auto splashSprite = new Sprite(splashTex, {0, 0, (int) splashTex->getSize().x, (int) splashTex->getSize().y});
    splashSprite->setOrigin(Origin::Center);
    splashSprite->setPosition((float) render->getSize().x / 2, (float) render->getSize().y / 2);
    render->add(splashSprite);
    render->flip();
    /// splash

    /// font (created once: renderer deletes the previous font on change, texts would keep a dangling pointer)
    auto font = new BMFont();
    font->loadFromFile(render->getIo()->getRomFsPath() + "skin/future.fnt");
    font->setOffset({0, 1});
    render->setFont(font);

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
    createRetroDream();

    /// cleanup splash
    delete (splashSprite);
    delete (splashTex);
    delete (splash);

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
#if defined(__DREAMCAST__) && !defined(NDEBUG)
        // the port is only checked in debug builds, it can be used by the sd card in release builds
        SerialServer::autoStart(retroDream);
#endif
    }

    // delete retrodream first (stops its threads, like the preview video decoder thread),
    // the renderer would delete it after its own cleanup (threads using a partially destroyed renderer)
    delete (retroDream);
    retroDream = nullptr;
    delete (render);

#ifdef __DREAMCAST__
#ifdef __EMBEDDED_MODULE_DEBUG__
    fs_iso_shutdown();
#endif
#endif

    return 0;
}
