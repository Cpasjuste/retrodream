//
// Dreamcast serial port (scif) driver, used by the serial server.
// The kos driver only has a 1KB buffer, prints from its error interrupt (on the same port),
// and enables hardware flow control after an error (not wired on all cables).
//

#ifndef RETRODREAM_SERIALPORT_H
#define RETRODREAM_SERIALPORT_H

#include "serialproto.h"

#define SERIAL_BAUD 1500000 // must match "tools/rdserial.py" default

class SerialPort : public SerialIo {
public:
    ~SerialPort() override;

    // return true if a client is trying to connect, while the port is not started.
    // the first packet of a client fits in the hardware fifo (16 bytes), so this can be called once per frame
    static bool detectClient();

    // prepare the port for detectClient. return an error message, empty on success
    static std::string listen();

    // return an error message, empty on success
    std::string start();

    void stop();

    // while set, the debug console (printf) is sent as log packets
    void setLogProto(SerialProto *proto);

    size_t read(uint8_t *data, size_t size) override;

    void write(const uint8_t *data, size_t size) override;

    void lock() override;

    void unlock() override;

    uint64_t getMs() override;

    uint32_t getOverruns() override;

    uint32_t getDropped() override;

private:
    // return an error message if the port is used by something else
    static std::string checkPort();

    bool started = false;
    std::string oldConsole;
};

#endif //RETRODREAM_SERIALPORT_H
