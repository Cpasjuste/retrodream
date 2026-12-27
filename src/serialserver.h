//
// Serial server screen
//

#ifndef RETRODREAM_SERIALSERVER_H
#define RETRODREAM_SERIALSERVER_H

class RetroDream;

class SerialServer {
public:
    // run the server until B is pressed. if autoStop is set, also stop once the client is done
    static void run(RetroDream *rd, bool autoStop = false);

    // start the server if a client is trying to connect, to be called between frames
    static void autoStart(RetroDream *rd);
};

#endif //RETRODREAM_SERIALSERVER_H
