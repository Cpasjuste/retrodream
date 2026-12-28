//
// Created by cpasjuste on 15/01/2020.
//

#ifndef RETRODREAM_MAIN_H
#define RETRODREAM_MAIN_H

#include "flash/romflash.h"
#include "cfg.h"
#include "filer.h"
#include "header.h"
#include "preview.h"
#include "previewvideo.h"
#include "menu.h"
#include "presetmenu.h"
#include "filemenu.h"
#include "regionfreemenu.h"
#include "optionmenu.h"
#include "statusbox.h"
#include "utility.h"
#include "helpbox.h"
#include "credits.h"
#include "progressbox.h"
#include "gdplay.h"
#include "neonscene.h"
#include "neonlogo.h"
#include "artcards.h"
#include "uisound.h"

void retroDebug(const char *fmt, ...);

class RetroDream : public SkinRect {

public:

    // scene: only used if the skin needs it. intro: play the startup animation
    explicit RetroDream(c2d::Renderer *renderer, Skin::CustomShape *shape, NeonScene *scene, bool intro);

    ~RetroDream() override;

    c2d::Renderer *getRender() {
        return render;
    }

    RetroIo *getIo() {
        return (RetroIo *) render->getIo();
    }

    Header *getHeader() {
        return header;
    }

    Preview *getPreviewImage() {
        return preview;
    }

    PreviewVideo *getPreviewVideo() {
        return previewVideo;
    }

    Filer *getFiler() {
        return filer;
    }

    Menu *getPresetMenu() {
        return presetMenu;
    }

    Menu *getFileMenu() {
        return fileMenu;
    }

    Menu *getSystemMenu() {
        return systemMenu;
    }

    Menu *getRegionFreeMenu() {
        return regionFreeMenu;
    }

    Menu *getScreenMenu() {
        return screenMenu;
    }

    Menu *getOptionMenu() {
        return optionMenu;
    }

    HelpBox *getHelpBox() {
        return helpBox;
    }

    Credits *getCredits() {
        return credits;
    }

    ProgressBox *getProgressBox() {
        return progressBox;
    }

    c2d::MessageBox *getMessageBox() {
        return messageBox;
    }

    static RetroConfig *getConfig();

    static Skin *getSkin();

    // show status with skin "error" color
    void showStatus(const std::string &title, const std::string &msg);

    void showStatus(const std::string &title, const std::string &msg, const c2d::Color &color);

    // show status with skin "success" color
    void showSuccess(const std::string &title, const std::string &msg);

    // ask for a skin change: the ui is rebuilt with the new skin between frames (see main loop)
    void requestSkin(const std::string &name);

    std::string getSkinRequest() const;

    // animation before starting a game or a program: returns when the screen is white
    void warp();

    // stop the previews, and wait for the threads reading the disk
    void stopLoading();

    // the game could not be started: back to the ui
    void unwarp();

    // false during the startup, the attract mode...
    bool isUiReady() const;

    // interface options changed
    void applyOptions();

    bool quit = false;

private:

    enum class Mode {
        Intro,
        Ui,
        Attract,
        Warp
    };

    // flies in and out of the screen
    struct Panel {
        c2d::C2DObject *rect;
        // same as rect, null if it can't be rotated
        SkinRect *skinRect;
        c2d::Vector2f position;
        c2d::Vector2f center;
        c2d::Vector2f direction;
    };

    void addPanel(c2d::C2DObject *rect, SkinRect *skinRect, const c2d::Vector2f &direction);

    void setMode(Mode mode);

    void updateMode(unsigned int keys);

    void updatePanels();

    void playSound(unsigned int keys);

    bool onInput(c2d::Input::Player *players) override;

    void onUpdate() override;

    void onDraw(c2d::Transform &transform, bool draw = true) override;

    c2d::Renderer *render = nullptr;
    c2d::C2DClock timer;
    NeonScene *scene = nullptr;
    c2d::C2DClock sceneClock;
    c2d::C2DObject *logo = nullptr;
    c2d::C2DClock logoClock;
    // same as logo, null if the skin has its own image
    NeonLogo *neonLogo = nullptr;
    c2d::Vector2f logoPosition;
    ArtCards *artCards = nullptr;
    Mode mode = Mode::Ui;
    // seconds since the last mode change
    float modeTime = 0;
    c2d::C2DClock modeClock;
    std::vector<Panel> panels;
    c2d::Color frameColor;
    // 0: out of the screen, 1: in place
    float panelsRatio = 0;
    // position of the sun
    float sceneCenter = 0;
    // white screen, 0 to 1
    float whiteRatio = 0;
    c2d::VertexArray whiteVertices;
    // seconds without input before the attract mode, 0 if disabled
    int attractDelay = 0;
    c2d::C2DClock idleClock;
    // the button used to leave the attract mode is ignored until it's released
    bool ignoreInput = false;
    c2d::C2DClock moveSoundClock;
    int filerIndex = -1;
    std::string filerPath;
    Filer *filer = nullptr;
    Header *header = nullptr;
    Preview *preview = nullptr;
    PreviewVideo *previewVideo = nullptr;
    Menu *optionMenu = nullptr;
    Menu *presetMenu = nullptr;
    Menu *fileMenu = nullptr;
    Menu *systemMenu = nullptr;
    Menu *regionFreeMenu = nullptr;
    Menu *screenMenu = nullptr;
    HelpBox *helpBox = nullptr;
    Credits *credits = nullptr;
    ProgressBox *progressBox = nullptr;
    StatusBox *statusBox = nullptr;
    c2d::MessageBox *messageBox = nullptr;
    c2d::Text *fpsText = nullptr;
    char fpsBuffer[4]{};
    bool showFps = false;
    int inputDelay;
    unsigned int oldKeys = 0;
    c2d::C2DClock gdCheckClock;
    std::string skinRequest;
};

#endif //RETRODREAM_MAIN_H
