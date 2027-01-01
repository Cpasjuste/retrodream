//
// Serial server screen
//

#ifndef RETRODREAM_SERIALSERVER_H
#define RETRODREAM_SERIALSERVER_H

#include <string>

class RetroDream;

class SerialServer {
public:
    // run the server until B is pressed. if autoStop is set, also stop once the client is done
    static void run(RetroDream *rd, bool autoStop = false);

    // "always on" option: let a client start the server. return an error message, empty on success.
    // debug builds always do it
    static std::string setAlwaysOn(bool enabled);

    // start the server if a client is trying to connect, to be called between frames
    static void autoStart(RetroDream *rd);

private:
    static bool alwaysOn;
};

#endif //RETRODREAM_SERIALSERVER_H
