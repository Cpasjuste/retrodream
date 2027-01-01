//
// Dreamcast serial port (scif) driver, used by the serial server
//

#include "serialport.h"

#ifdef __DREAMCAST__

#include <cstdlib>

extern "C" {
#include <arch/irq.h>
#include <arch/timer.h>
#include <dc/fs_dcload.h>
#include <dc/scif.h>
#include <kos/dbgio.h>
#include <kos/fs.h>
#include <kos/mutex.h>
}

#define SCSCR2  (*(volatile uint16_t *) 0xffe80008) // control
#define SCFSR2  (*(volatile uint16_t *) 0xffe80010) // status
#define SCFRDR2 (*(volatile uint8_t *) 0xffe80014)  // receive fifo
#define SCFDR2  (*(volatile uint16_t *) 0xffe8001c) // fifo data count
#define SCLSR2  (*(volatile uint16_t *) 0xffe80024) // line status

#define SCSCR2_TX_ENABLE 0x20 // TE
#define SCSCR2_RX_IRQ   0x48 // RIE | REIE
#define SCFSR2_RX_READY 0x03 // RDF | DR
#define SCFSR2_RX_ERROR 0x90 // ER | BRK
#define SCLSR2_OVERRUN  0x01 // ORER

// more than the biggest packet: the client never sends more than one packet without a response
#define RING_SIZE 32768 // power of two
static uint8_t *ring = nullptr;
static volatile uint32_t ringHead = 0; // only written by the interrupt handler
static volatile uint32_t ringTail = 0; // only written by read()
static volatile uint32_t overruns = 0;
static volatile uint32_t dropped = 0;

static mutex_t txMutex = MUTEX_INITIALIZER;
static SerialProto *volatile logProto = nullptr;

// wait for the end of the transmission. scif_flush() is not used: if nothing was sent before (release builds),
// it can time out, and the kos driver doesn't send anything anymore after that
static void waitTx() {
    if (!(SCSCR2 & SCSCR2_TX_ENABLE)) {
        return;
    }
    // a full fifo is sent in about 1.4ms at 115200 bauds
    uint64_t start = timer_ms_gettime64();
    while (((SCFDR2 >> 8) & 0x1f) && timer_ms_gettime64() - start < 10) {}
    // last byte, already out of the fifo
    timer_spin_delay_us(100);
}

static void drainFifo() {
    while (SCFDR2 & 0x1f) {
        uint8_t c = SCFRDR2;
        uint32_t head = ringHead;
        if (head - ringTail < RING_SIZE) {
            ring[head & (RING_SIZE - 1)] = c;
            ringHead = head + 1;
        } else {
            dropped = dropped + 1;
        }
    }
}

static void rxIrq(irq_t src, irq_context_t *cxt, void *data) {
    (void) src;
    (void) cxt;
    (void) data;

    // flags are cleared by writing 0 after having read them as 1
    drainFifo();
    if (SCFSR2 & SCFSR2_RX_ERROR) {
        SCFSR2 &= ~SCFSR2_RX_ERROR;
    }
    if (SCLSR2 & SCLSR2_OVERRUN) {
        // nothing is received until this is cleared
        overruns = overruns + 1;
        SCLSR2 = 0;
    }
    SCFSR2 &= ~SCFSR2_RX_READY;
    // in case something was received before the flag was cleared
    drainFifo();
}

// debug console: send printf output as log packets
static int logTrue() { return 1; }

static int logOk() { return 0; }

static int logIrqUsage(int mode) {
    (void) mode;
    return 0;
}

static int logWrite(const uint8_t *data, int len, int xlat) {
    SerialProto *proto = logProto;
    if (irq_inside_int() || proto == nullptr) {
        // crash report: the server won't run anymore, the client also displays raw data
        return scif_write_buffer(data, len, xlat);
    }
    if (len > 0) {
        proto->sendLog(data, len);
    }
    return len;
}

static int logRead(uint8_t *data, int len) {
    (void) data;
    (void) len;
    return -1;
}

static dbgio_handler_t logHandler;

SerialPort::~SerialPort() {
    stop();
}

bool SerialPort::detectClient() {
    static size_t matched = 0;
    bool detected = false;

    if (dcload_type == DCLOAD_TYPE_SER) {
        return false;
    }

    while (SCFDR2 & 0x1f) {
        uint8_t c = SCFRDR2;
        if (c != SerialProto::Magic[matched]) {
            matched = 0;
        }
        if (c == SerialProto::Magic[matched] && ++matched == sizeof(SerialProto::Magic)) {
            matched = 0;
            detected = true;
        }
    }
    if (SCFSR2 & (SCFSR2_RX_ERROR | SCFSR2_RX_READY)) {
        SCFSR2 &= ~(SCFSR2_RX_ERROR | SCFSR2_RX_READY);
    }
    if (SCLSR2 & SCLSR2_OVERRUN) {
        SCLSR2 = 0;
    }

    return detected;
}

std::string SerialPort::checkPort() {
    if (dcload_type == DCLOAD_TYPE_SER) {
        return "PORT IS USED BY DC-TOOL (START IT WITH THE -N OPTION)";
    }

    // the sd card adapter uses the serial port
    file_t fd = fs_open("/sd", O_RDONLY | O_DIR);
    if (fd != FILEHND_INVALID) {
        fs_close(fd);
        return "PORT IS USED BY THE SD CARD";
    }

    return "";
}

std::string SerialPort::listen() {
    std::string error = checkPort();
    if (error.empty()) {
        waitTx();
        scif_set_parameters(SERIAL_BAUD, 1);
        scif_init();
    }
    return error;
}

std::string SerialPort::start() {
    if (started) {
        return "";
    }

    std::string error = checkPort();
    if (!error.empty()) {
        return error;
    }

    ring = (uint8_t *) malloc(RING_SIZE);
    if (ring == nullptr) {
        return "NOT ENOUGH MEMORY";
    }
    ringHead = ringTail = 0;
    overruns = dropped = 0;

    waitTx();
    scif_set_parameters(SERIAL_BAUD, 1);
    scif_init();

    irq_set_handler(EXC_SCIF_ERI, rxIrq, nullptr);
    irq_set_handler(EXC_SCIF_BRI, rxIrq, nullptr);
    irq_set_handler(EXC_SCIF_RXI, rxIrq, nullptr);
    irq_set_priority(IRQ_SRC_SCIF, 14);
    SCSCR2 |= SCSCR2_RX_IRQ;

    started = true;
    return "";
}

void SerialPort::stop() {
    if (!started) {
        return;
    }

    setLogProto(nullptr);
    SCSCR2 &= ~SCSCR2_RX_IRQ;
    irq_set_priority(IRQ_SRC_SCIF, IRQ_PRIO_MASKED);
    irq_set_handler(EXC_SCIF_ERI, nullptr, nullptr);
    irq_set_handler(EXC_SCIF_BRI, nullptr, nullptr);
    irq_set_handler(EXC_SCIF_RXI, nullptr, nullptr);
    waitTx();
    free(ring);
    ring = nullptr;
    started = false;
}

void SerialPort::setLogProto(SerialProto *proto) {
    if (proto != nullptr) {
        if (logHandler.name == nullptr) {
            logHandler.name = "rdserial";
            logHandler.detected = logTrue;
            logHandler.init = logOk;
            logHandler.shutdown = logOk;
            logHandler.set_irq_usage = logIrqUsage;
            logHandler.flush = logOk;
            logHandler.write_buffer = logWrite;
            logHandler.read_buffer = logRead;
            dbgio_add_handler(&logHandler);
        }
        const char *name = dbgio_dev_get();
        oldConsole = name ? name : "null";
        logProto = proto;
        dbgio_dev_select(logHandler.name);
    } else if (logProto != nullptr) {
        dbgio_dev_select(oldConsole.c_str());
        // wait for a log being sent by another thread
        mutex_lock(&txMutex);
        logProto = nullptr;
        mutex_unlock(&txMutex);
    }
}

size_t SerialPort::read(uint8_t *data, size_t size) {
    uint32_t tail = ringTail;
    size_t count = ringHead - tail;
    if (count > size) {
        count = size;
    }
    for (size_t i = 0; i < count; i++) {
        data[i] = ring[(tail + i) & (RING_SIZE - 1)];
    }
    ringTail = tail + count;
    return count;
}

void SerialPort::write(const uint8_t *data, size_t size) {
    while (size--) {
        scif_write(*data++);
    }
}

void SerialPort::lock() {
    mutex_lock(&txMutex);
}

void SerialPort::unlock() {
    mutex_unlock(&txMutex);
}

uint64_t SerialPort::getMs() {
    return timer_ms_gettime64();
}

uint32_t SerialPort::getOverruns() {
    return overruns;
}

uint32_t SerialPort::getDropped() {
    return dropped;
}

#else

SerialPort::~SerialPort() = default;

bool SerialPort::detectClient() { return false; }

std::string SerialPort::listen() { return "NOT SUPPORTED"; }

std::string SerialPort::start() { return "NOT SUPPORTED"; }

void SerialPort::stop() {}

void SerialPort::setLogProto(SerialProto *proto) { (void) proto; }

size_t SerialPort::read(uint8_t *data, size_t size) { return 0; }

void SerialPort::write(const uint8_t *data, size_t size) {}

void SerialPort::lock() {}

void SerialPort::unlock() {}

uint64_t SerialPort::getMs() { return 0; }

uint32_t SerialPort::getOverruns() { return 0; }

uint32_t SerialPort::getDropped() { return 0; }

#endif
