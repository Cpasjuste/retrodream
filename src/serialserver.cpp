//
// Serial server screen
//

#include <memory>
#include "cross2d/c2d.h"
#include "main.h"
#include "serialport.h"
#include "serialserver.h"

#ifdef __DREAMCAST__
extern "C" {
#include <arch/arch.h>
#include <arch/exec.h>
}
#endif

using namespace c2d;

// drawing waits for vsync: draw less while the client is sending requests
#define ACTIVE_MS 300
#define ACTIVE_DRAW_MS 250
#define INPUT_MS 16
#define AUTO_STOP_MS 2000
#define MAX_PATH_TEXT 60

#ifdef NDEBUG
bool SerialServer::alwaysOn = false;
#else
// the port is already ready, for the debug console (see main)
bool SerialServer::alwaysOn = true;
#endif

std::string SerialServer::setAlwaysOn(bool enabled) {
#ifdef NDEBUG
    if (enabled && !alwaysOn) {
        // the port may be used by a sd card
        std::string error = SerialPort::listen();
        if (!error.empty()) {
            return error;
        }
    }
    alwaysOn = enabled;
#else
    (void) enabled;
#endif
    return "";
}

void SerialServer::autoStart(RetroDream *rd) {
    if (alwaysOn && SerialPort::detectClient()) {
        run(rd, true);
    }
}

// replace retrodream with the received binary, or with a program on the disk, or reboot if there is none
static void restart(RetroDream *rd, SerialPort *port, const uint8_t *exec, size_t size, const std::string &path) {
    const bool start = exec != nullptr || !path.empty();
    rd->getProgressBox()->setMessage(start ? "\nSTARTING NEW BINARY..." : "\nREBOOTING...");
    rd->getRender()->flip(true, false);
    rd->getFiler()->savePosition();
    printf("SerialServer: %s (%u bytes) %s\n", start ? "starting new binary" : "rebooting",
           (unsigned int) size, path.c_str());
    // waits for the end of the transmission
    port->stop();
#ifdef __DREAMCAST__
    if (exec == nullptr) {
        if (!path.empty()) {
            // only returns if it could not be loaded
            RetroUtility::exec(path);
        }
        RetroUtility::reboot(rd);
    }
    arch_exec(exec, (size + 3) & ~3);
#endif
}

void SerialServer::run(RetroDream *rd, bool autoStop) {
    SerialPort port;

    // these also use the disk and the cpu
    rd->stopLoading();

    std::string error = port.start();
    if (!error.empty()) {
        printf("SerialServer: %s\n", error.c_str());
        rd->showStatus("SERIAL SERVER", error);
        return;
    }

    // too big for the stack
    auto proto = std::make_unique<SerialProto>(
            &port, std::string(VERSION_MAJOR) + "." + VERSION_MINOR + "." + VERSION_MICRO);
    port.setLogProto(proto.get());
    printf("SerialServer: started\n");

    ProgressBox *box = rd->getProgressBox();
    Input *input = rd->getRender()->getInput();
    box->setTitle("SERIAL SERVER");
    box->setProgress("PRESS B TO STOP", 0);
    box->setVisibility(Visibility::Visible);
    // already visible if a menu is opened
    bool blurred = rd->getFiler()->getBlur()->isVisible();
    rd->getFiler()->getBlur()->setVisibility(Visibility::Visible);
    input->clear(0);

    uint64_t activeTime = port.getMs(), drawTime = 0, inputTime = 0;
    char text[256];

    while (true) {
        bool handled = proto->poll();
        uint64_t now = port.getMs();
        if (handled) {
            activeTime = now;
            size_t size = 0;
            const uint8_t *exec = proto->getExec(&size);
            if (exec != nullptr || proto->isRebootRequested()) {
                restart(rd, &port, exec, size, proto->getRebootPath());
            }
        } else if (autoStop && now - activeTime >= AUTO_STOP_MS) {
            break;
        }

        if (now - inputTime >= INPUT_MS) {
            inputTime = now;
            unsigned int keys = input->update()->buttons;
            if (!(keys & Input::Button::Delay) && (keys & Input::Button::B)) {
                break;
            }
        }

        bool active = proto->getRequestCount() > 0 && now - activeTime < ACTIVE_MS;
        if (!active || now - drawTime >= ACTIVE_DRAW_MS) {
            drawTime = now;
            if (proto->getRequestCount() == 0) {
                snprintf(text, sizeof(text), "WAITING FOR CLIENT...");
            } else {
                // the end of the path is the interesting part
                std::string path = proto->getPath();
                if (path.size() > MAX_PATH_TEXT) {
                    path = "..." + path.substr(path.size() - MAX_PATH_TEXT);
                }
                snprintf(text, sizeof(text), "%s\n%s\n\n%u REQUESTS, %u KB, %u ERRORS",
                         active ? proto->getAction() : "READY",
                         active ? Utility::toUpper(path).c_str() : "",
                         (unsigned int) proto->getRequestCount(),
                         (unsigned int) (proto->getByteCount() / 1024),
                         (unsigned int) proto->getErrorCount());
            }
            box->setMessage(text);
            box->setProgress("PRESS B TO STOP", active ? proto->getProgress() : 0);
            rd->getRender()->flip(true, false);
        }
    }

    printf("SerialServer: stopped\n");
    port.stop();
    bool modified = proto->isModified();
    // also removes a partially received file
    proto.reset();
    if (modified) {
        // show the changes
        Filer *filer = rd->getFiler();
        int index = filer->getIndex();
        if (filer->getList() == Filer::None && !rd->getIo()->exist(filer->getPath())) {
            index = 0;
            filer->getDir("/");
        } else {
            filer->getDir(filer->getPath());
        }
        // ignored if there are less files than before
        filer->setSelection(index);
    }
    box->setVisibility(Visibility::Hidden);
    if (!blurred) {
        rd->getFiler()->getBlur()->setVisibility(Visibility::Hidden, true);
    }
    input->clear(0);
}
