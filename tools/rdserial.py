#!/usr/bin/env python3
"""RetroDream serial client (Linux, python standard library only).

  rdserial.py run retrodream.elf   upload and run, then show the debug console
  rdserial.py update retrodream.bin  replace retrodream on the console's drive, then start it
  rdserial.py console              show the debug console
  rdserial.py hello                check that the serial server is running
  rdserial.py test                 measure speed and errors

  rdserial.py ls [path]            list a folder
  rdserial.py stat path            show file information
  rdserial.py get path [local]     download a file or a folder
  rdserial.py put local [path]     upload a file or a folder
  rdserial.py mkdir path           create a folder
  rdserial.py cp path new_path     copy a file or a folder on the console
  rdserial.py mv path new_path     move or rename a file or a folder
  rdserial.py rm [-r] path         delete a file (or a folder with -r)
  rdserial.py df [path]            show free space
  rdserial.py shell                type several commands (ls, get, put... and cd)
  rdserial.py reboot               reboot the console
  rdserial.py ui                   graphical interface (needs tkinter: python3-tk package)

Paths which don't start with "/" are relative to "/ide" ("ls RD" lists "/ide/RD").
All commands except "run" and "console" need the serial server. Debug builds start it by themselves,
otherwise use "SERIAL SERVER" in the retrodream options menu.

"update" installs the file (elf or bin) as "/ide/RD/retrodream.bin", or another path if there is one, then
shows the debug console if it's a debug build. "run" doesn't change the drive.

"run" sends the file to retrodream if it's already running, or to dcload with dc-tool-ser.
dc-tool-ser is used with "-n" (no console/fileserver): it frees the serial port once the
upload is done, and retrodream then uses the port directly instead of going through dcload.
"""

import argparse
import codecs
import fcntl
import os
import posixpath
import random
import select
import shlex
import shutil
import struct
import subprocess
import sys
import tempfile
import termios
import time
import zlib

DEFAULT_PORT = "/dev/ttyUSB0"
DEFAULT_BAUD = 1500000
RETRODREAM_PATH = "/ide/RD/retrodream.bin"
# in all builds, see "src/cfg.cpp". with the end of the string: text files don't have it
RETRODREAM_TEXT = b"RetroDreamConfig\0"
# only in debug builds, see "src/main.cpp"
DEBUG_BUILD_TEXT = b"RetroDream: serial console at"
DC_TOOL = "dc-tool-ser"
DC_TOOL_PACBREW = "/opt/pacbrew/dc/target/sh-elf/usr/bin/dc-tool-ser"


# protocol, see "src/serialproto.h"
MAGIC = b"\xa5RD\x5a"
HEADER = struct.Struct("<4sBBHI")
PROTO_VERSION = 1
MAX_PAYLOAD = 8192 + 1024 + 64
CMD_HELLO = 0x01
CMD_ECHO = 0x02
CMD_LIST = 0x10
CMD_STAT = 0x11
CMD_READ = 0x12
CMD_CLOSE = 0x13
CMD_SPACE = 0x14
CMD_PUT_BEGIN = 0x20
CMD_PUT_DATA = 0x21
CMD_PUT_END = 0x22
CMD_PUT_ABORT = 0x23
CMD_MKDIR = 0x24
CMD_REMOVE = 0x25
CMD_RENAME = 0x26
CMD_REBOOT = 0x27
CMD_PUT_COPY = 0x28
COPY_SIZE = 256 * 1024
CMD_EXEC_BEGIN = 0x30
CMD_EXEC_DATA = 0x31
CMD_EXEC_RUN = 0x32
LOAD_ADDRESS = 0x8c010000
ENTRY = struct.Struct("<BQIH")  # directory, size, time, name size
# file names encoding on the console (FF_CODE_PAGE in fatfs "ffconf.h")
NAME_ENCODING = "cp866"
# the disk may have to spin up
FILE_TIMEOUT = 3.0
RESPONSE = 0x80
PKT_NAK = 0x7e
PKT_LOG = 0x7f
STATUS = {1: "command not supported by this retrodream version", 2: "bad request", 3: "not found",
          4: "not a folder", 5: "not supported on this device", 6: "read/write error",
          7: "not enough memory on the console", 8: "already exists", 9: "is a folder", 10: "folder is not empty",
          11: "not enough free space", 12: "can't move between devices", 13: "read only"}
STATUS_EXISTS = 8
# finding free space on a big and almost full disk can be slow
WRITE_TIMEOUT = 8.0
WRITE_TRIES = 3


class SerialError(Exception):
    status = 0


class NoResponse(SerialError):
    pass


class SerialPort:
    """raw 8n1 serial port, without flow control"""

    def __init__(self, path, baud):
        self.speed = getattr(termios, "B%d" % baud, None)
        if self.speed is None:
            raise SerialError("unsupported baud rate: %d" % baud)
        self.fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        try:
            fcntl.flock(self.fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
            self.configure()
        except BlockingIOError:
            os.close(self.fd)
            raise SerialError("%s: already used by another rdserial.py" % path)
        except termios.error as e:
            os.close(self.fd)
            raise SerialError("%s: not a usable serial port (%s)" % (path, e.args[-1]))

    def configure(self):
        cc = termios.tcgetattr(self.fd)[6]
        cc[termios.VMIN] = 0
        cc[termios.VTIME] = 0
        cflag = termios.CS8 | termios.CLOCAL | termios.CREAD
        # TCSANOW: do not discard what was already received
        termios.tcsetattr(self.fd, termios.TCSANOW,
                          [termios.IGNPAR, 0, cflag, 0, self.speed, self.speed, cc])

        self.set_low_latency()

    def set_low_latency(self):
        """usb adapters can wait up to 16ms before sending the end of a response (optional)"""
        tiocgserial, tiocsserial, async_low_latency = 0x541e, 0x541f, 0x2000
        try:
            info = bytearray(128)  # struct serial_struct, flags is the fifth int
            fcntl.ioctl(self.fd, tiocgserial, info)
            flags = struct.unpack_from("i", info, 16)[0]
            struct.pack_into("i", info, 16, flags | async_low_latency)
            fcntl.ioctl(self.fd, tiocsserial, info)
        except OSError:
            pass

    def write(self, data):
        view = memoryview(data)
        while view:
            if not select.select([], [self.fd], [], 5)[1]:
                raise SerialError("serial port write timeout")
            try:
                view = view[os.write(self.fd, view):]
            except BlockingIOError:
                pass

    def read(self, timeout=None):
        """return received bytes, b"" on timeout"""
        if not select.select([self.fd], [], [], timeout)[0]:
            return b""
        try:
            data = os.read(self.fd, 65536)
        except BlockingIOError:
            return b""
        if not data:
            # readable without data: the adapter was unplugged
            raise SerialError("serial port disconnected")
        return data

    def close(self):
        os.close(self.fd)


class ConsolePrinter:
    """print console output, without control characters (line noise could mess up the terminal)"""

    def __init__(self):
        self.decoder = codecs.getincrementaldecoder("utf-8")("replace")

    def write(self, data):
        text = self.decoder.decode(data)
        sys.stdout.write("".join(c for c in text if c in "\n\t" or c.isprintable()))
        sys.stdout.flush()


def packet(kind, seq, payload):
    body = HEADER.pack(MAGIC, kind, 0, seq, len(payload))[4:] + payload
    return MAGIC + body + struct.pack("<I", zlib.crc32(body))


class PacketReader:
    """split received data into packets and raw console output"""

    def __init__(self):
        self.buffer = bytearray()
        self.errors = 0

    def feed(self, data):
        """yield (type, sequence, payload), type is None for raw console output"""
        buf = self.buffer
        buf += data
        while buf:
            start = buf.find(MAGIC)
            if start < 0:
                # keep the beginning of a magic for later
                keep = next((n for n in (3, 2, 1) if buf.endswith(MAGIC[:n])), 0)
                start = len(buf) - keep
            if start > 0:
                raw = bytes(buf[:start])
                del buf[:start]
                yield None, 0, raw
                continue
            if len(buf) < HEADER.size:
                return
            _, kind, _, seq, size = HEADER.unpack_from(buf)
            if size > MAX_PAYLOAD:
                self.errors += 1
                del buf[:1]
                continue
            end = HEADER.size + size
            if len(buf) < end + 4:
                return
            if struct.unpack_from("<I", buf, end)[0] != zlib.crc32(buf[4:end]):
                self.errors += 1
                del buf[:1]
                continue
            payload = bytes(buf[HEADER.size:end])
            del buf[:end + 4]
            yield kind, seq, payload

    def reset(self):
        self.buffer.clear()


class Client:
    def __init__(self, port):
        self.port = port
        self.reader = PacketReader()
        # not the sequence of a previous client, or the server would send its last response again
        self.seq = random.randrange(0x10000)
        self.retries = 0
        # called with the debug console output received while waiting for a response
        self.on_log = None

    def request(self, cmd, payload=b"", timeout=1.0, tries=6):
        """send a request, return the response payload (without status)"""
        self.seq = (self.seq + 1) & 0xffff
        data = packet(cmd, self.seq, payload)
        for attempt in range(tries):
            if attempt:
                self.retries += 1
                self.reader.reset()
            self.port.write(data)
            response = self.wait_response(cmd, timeout)
            if response is not None:
                status = struct.unpack_from("<I", response)[0]
                if status:
                    error = SerialError(STATUS.get(status, "error %d" % status))
                    error.status = status
                    raise error
                return response[4:]
        raise NoResponse("no response from the serial server")

    def wait_response(self, cmd, timeout):
        """return None if the request must be sent again"""
        # fixed deadline: logs can be received at any time, they must not extend it
        deadline = time.monotonic() + timeout
        while True:
            remaining = deadline - time.monotonic()
            data = self.port.read(remaining) if remaining > 0 else b""
            if not data:
                return None
            nak = False
            for kind, seq, payload in self.reader.feed(data):
                if kind == cmd | RESPONSE and seq == self.seq and len(payload) >= 4:
                    return payload
                nak = nak or kind == PKT_NAK
                if self.on_log and kind in (None, PKT_LOG):
                    self.on_log(payload)
            if nak:
                return None

    def hello(self):
        try:
            data = self.request(CMD_HELLO, timeout=0.5, tries=4)
        except NoResponse:
            raise NoResponse("no response: is the serial server started? (options menu, SERIAL SERVER)")
        version, self.block, errors, overruns, dropped = struct.unpack_from("<5I", data)
        if version != PROTO_VERSION:
            raise SerialError("protocol version mismatch (server: %d, client: %d)" % (version, PROTO_VERSION))
        return {"version": data[20:].decode("ascii", "replace"),
                "errors": errors, "overruns": overruns, "dropped": dropped}


class Entry:
    def __init__(self, name, is_dir, size, mtime):
        self.name = name
        self.is_dir = is_dir
        self.size = size
        self.mtime = mtime


def parse_entry(data, pos):
    """return the entry, and the position of the next one"""
    is_dir, size, mtime, length = ENTRY.unpack_from(data, pos)
    pos += ENTRY.size
    return Entry(data[pos:pos + length].decode(NAME_ENCODING), bool(is_dir), size, mtime), pos + length


class Reporter:
    """show what is done, replaced by the graphical interface"""

    def progress(self, name, size):
        return Progress(name, size)

    def message(self, text):
        print(text, flush=True)

    def warning(self, text):
        print(text, file=sys.stderr, flush=True)


class Files:
    """remote files commands"""

    def __init__(self, client, reporter=None):
        self.client = client
        self.reporter = reporter or Reporter()
        self.skipped = 0
        client.hello()

    @staticmethod
    def encode(path):
        try:
            return path.encode(NAME_ENCODING)
        except UnicodeEncodeError:
            raise SerialError("%s: this name can't be used on the console (only ascii and cyrillic characters)" % path)

    def send(self, cmd, path, data, **options):
        """send a request, add the path to errors"""
        try:
            return self.client.request(cmd, data, **options)
        except NoResponse:
            raise
        except SerialError as e:
            error = SerialError("%s: %s" % (path, e))
            error.status = e.status
            raise error

    def request(self, cmd, path, prefix=b""):
        return self.send(cmd, path, prefix + self.encode(path), timeout=FILE_TIMEOUT)

    def write_request(self, cmd, path, data):
        return self.send(cmd, path, data, timeout=WRITE_TIMEOUT, tries=WRITE_TRIES)

    def check_new_path(self, path):
        for name in path.split("/")[1:]:
            if any(c in '\\:*?"<>|' or ord(c) < 32 for c in name) or name[-1:] in (".", " "):
                raise SerialError("%s: name not allowed on fat file systems" % path)
        self.encode(path)

    def mkdir(self, path):
        self.check_new_path(path)
        self.write_request(CMD_MKDIR, path, self.encode(path))

    def move(self, path, new_path):
        self.check_new_path(new_path)
        if is_inside(new_path, path) and new_path.lower() != path.lower():
            raise SerialError("%s: can't move a folder into itself" % path)
        name = self.encode(path)
        self.write_request(CMD_RENAME, "%s -> %s" % (path, new_path),
                           struct.pack("<H", len(name)) + name + self.encode(new_path))

    def copy(self, path, new_path):
        """copy without sending the data to the computer"""
        self.check_new_path(new_path)
        if is_inside(new_path, path):
            raise SerialError("%s: can't copy it into itself" % path)
        self.copy_entry(path, new_path, self.stat(path))

    def copy_entry(self, path, new_path, entry):
        if entry.is_dir:
            # before creating the new folder
            children = self.list(path)
            self.make_folder(new_path)
            for child in children:
                if self.is_readable(path, child):
                    self.copy_entry(posixpath.join(path, child.name), posixpath.join(new_path, child.name), child)
            return
        self.write_request(CMD_PUT_BEGIN, new_path, struct.pack("<Q", entry.size) + self.encode(new_path))
        progress = self.reporter.progress(new_path, entry.size)
        try:
            done = crc = 0
            while done < entry.size:
                count = min(COPY_SIZE, entry.size - done)
                crc = struct.unpack("<I", self.write_request(
                    CMD_PUT_COPY, path, struct.pack("<QI", done, count) + self.encode(path)))[0]
                done += count
                progress.update(done)
            self.write_request(CMD_PUT_END, new_path, struct.pack("<I", crc))
        except BaseException:
            progress.abort()
            self.abort_put()
            raise
        finally:
            self.close_file()
        progress.finish()

    def abort_put(self):
        """delete the incomplete file"""
        try:
            self.client.request(CMD_PUT_ABORT, timeout=WRITE_TIMEOUT, tries=1)
        except SerialError:
            pass

    def close_file(self):
        """don't keep the last read file opened on the console"""
        try:
            self.client.request(CMD_CLOSE)
        except SerialError:
            pass

    def make_folder(self, path):
        """create a folder if needed"""
        try:
            self.mkdir(path)
        except SerialError as e:
            if e.status != STATUS_EXISTS or not self.is_dir(path):
                raise

    def is_readable(self, path, child):
        """tell if a listed file can be used, and warn if it can't"""
        # don't let a corrupted file system write somewhere else
        if child.name in ("", ".", "..") or "/" in child.name or "\0" in child.name:
            self.reporter.warning("skipping invalid name: %r" % child.name)
        elif "?" in child.name:
            # not allowed in fat names: used for characters the console can't read, it can't open the file
            self.reporter.warning("skipping %s: the console can't read this name" % posixpath.join(path, child.name))
        else:
            return True
        self.skipped += 1
        return False

    def remove(self, path, recursive):
        entry = self.stat(path)
        if entry.is_dir and not recursive:
            raise SerialError("%s: is a folder, use -r to delete it with its content" % path)
        self.remove_entry(path, entry)

    def remove_entry(self, path, entry):
        if entry.is_dir:
            for child in self.list(path):
                if child.name in ("", ".", "..") or "/" in child.name or "?" in child.name:
                    raise SerialError("%s: the console can't delete this name" % posixpath.join(path, child.name))
                self.remove_entry(posixpath.join(path, child.name), child)
        self.write_request(CMD_REMOVE, path, self.encode(path))
        self.reporter.message("deleted %s" % path)

    def put_file(self, local, path):
        self.check_new_path(path)
        with open(local, "rb") as f:
            size = os.fstat(f.fileno()).st_size
            self.write_request(CMD_PUT_BEGIN, path, struct.pack("<Q", size) + self.encode(path))
            progress = self.reporter.progress(path, size)
            try:
                done = crc = 0
                while done < size:
                    block = f.read(min(self.client.block, size - done))
                    if not block:
                        raise SerialError("%s: file changed while reading it" % local)
                    self.write_request(CMD_PUT_DATA, path, struct.pack("<Q", done) + block)
                    crc = zlib.crc32(block, crc)
                    done += len(block)
                    progress.update(done)
                self.write_request(CMD_PUT_END, path, struct.pack("<I", crc))
            except BaseException:
                progress.abort()
                self.abort_put()
                raise
        progress.finish()

    def put(self, local, path):
        name = os.path.basename(os.path.abspath(local))
        if not os.path.exists(local):
            raise SerialError("%s: file not found" % local)
        if path == "/" or self.is_dir(path):
            path = posixpath.join(path, name)
        self.put_entry(local, path)

    def is_dir(self, path):
        try:
            return self.stat(path).is_dir
        except NoResponse:
            raise
        except SerialError:
            return False

    def put_entry(self, local, path):
        if os.path.isfile(local):
            self.put_file(local, path)
            return
        if not os.path.isdir(local):
            self.reporter.warning("skipping %s: not a file or a folder" % local)
            self.skipped += 1
            return
        self.make_folder(path)
        for name in sorted(os.listdir(local)):
            child = posixpath.join(path, name)
            try:
                self.check_new_path(child)
            except SerialError as e:
                self.reporter.warning("skipping %s" % e)
                self.skipped += 1
                continue
            self.put_entry(os.path.join(local, name), child)

    def stat(self, path):
        return parse_entry(self.request(CMD_STAT, path), 0)[0]

    def list(self, path):
        entries = []
        first = 0
        while True:
            data = self.request(CMD_LIST, path, struct.pack("<I", first))
            first = struct.unpack_from("<I", data)[0]
            pos = 4
            while pos < len(data):
                entry, pos = parse_entry(data, pos)
                entries.append(entry)
            if first == 0:
                return sorted(entries, key=lambda e: (not e.is_dir, e.name.lower()))

    def space(self, path):
        return struct.unpack("<QQ", self.request(CMD_SPACE, path))

    def get_file(self, path, local, size):
        part = local + ".part"
        progress = self.reporter.progress(path, size)
        try:
            with open(part, "wb") as f:
                done = 0
                while done < size:
                    count = min(self.client.block, size - done)
                    data = self.request(CMD_READ, path, struct.pack("<QI", done, count))
                    if len(data) != count:
                        raise SerialError("%s: file is shorter than expected" % path)
                    f.write(data)
                    done += count
                    progress.update(done)
            os.replace(part, local)
        except BaseException:
            progress.abort()
            if os.path.exists(part):
                os.unlink(part)
            raise
        finally:
            self.close_file()
        progress.finish()

    def get(self, path, local):
        entry = self.stat(path)
        if os.path.isdir(local):
            local = os.path.join(local, posixpath.basename(path) or "dreamcast")
        self.get_entry(path, local, entry)

    def get_entry(self, path, local, entry):
        if not entry.is_dir:
            self.get_file(path, local, entry.size)
            return
        os.makedirs(local, exist_ok=True)
        for child in self.list(path):
            if self.is_readable(path, child):
                self.get_entry(posixpath.join(path, child.name), os.path.join(local, child.name), child)


class Progress:
    def __init__(self, name, size):
        self.name = name
        self.size = size
        self.start = time.monotonic()
        self.last = 0
        self.tty = sys.stdout.isatty()

    def text(self, done):
        elapsed = max(time.monotonic() - self.start, 0.001)
        percent = done * 100 // self.size if self.size else 100
        return "%3d%%  %9s  %6.1f KB/s  %s" % (percent, format_size(done), done / 1024 / elapsed, self.name)

    def update(self, done):
        now = time.monotonic()
        if self.tty and now - self.last > 0.2:
            self.last = now
            print("\r\x1b[K" + self.text(done), end="", flush=True)

    def finish(self):
        print(("\r\x1b[K" if self.tty else "") + self.text(self.size), flush=True)

    def abort(self):
        if self.tty:
            print()


def format_size(size):
    for unit in ("B", "KB", "MB"):
        if size < 1024:
            return ("%d %s" if unit == "B" else "%.1f %s") % (size, unit)
        size /= 1024
    return "%.2f GB" % size


def is_inside(path, folder):
    """tell if path is folder, or something in it (names are not case sensitive on the console)"""
    return (path.lower() + "/").startswith(folder.lower() + "/")


# changed by the shell "cd" command
current_folder = "/ide"


def remote_path(path):
    path = posixpath.normpath(posixpath.join(current_folder, path))
    # normpath keeps two leading slashes
    return "/" + path.lstrip("/")


def cmd_ls(files, args):
    path = remote_path(args.path)
    entry = files.stat(path)
    entry.name = path
    for e in files.list(path) if entry.is_dir else [entry]:
        print("%10s  %s" % ("<DIR>" if e.is_dir else format_size(e.size), e.name + ("/" if e.is_dir else "")))


def cmd_stat(files, args):
    path = remote_path(args.path)
    entry = files.stat(path)
    print("path: %s\ntype: %s" % (path, "folder" if entry.is_dir else "file"))
    if not entry.is_dir:
        print("size: %d (%s)" % (entry.size, format_size(entry.size)))
    if entry.mtime:
        # the console has no time zone
        print("date: %s" % time.strftime("%Y-%m-%d %H:%M:%S", time.gmtime(entry.mtime)))


def cmd_get(files, args):
    path = remote_path(args.path)
    files.get(path, args.local or posixpath.basename(path) or "dreamcast")
    check_skipped(files)


def check_skipped(files):
    if files.skipped:
        raise SerialError("%d files or folders were skipped" % files.skipped)


def cmd_put(files, args):
    files.put(args.local, remote_path(args.path))
    check_skipped(files)


def cmd_mkdir(files, args):
    files.mkdir(remote_path(args.path))


def cmd_mv(files, args):
    path, new_path = remote_path(args.path), remote_path(args.new_path)
    # changing the case of a folder name: it's not a move into itself
    if new_path.lower() != path.lower() and files.is_dir(new_path):
        new_path = posixpath.join(new_path, posixpath.basename(path))
    files.move(path, new_path)


def cmd_cp(files, args):
    path, new_path = remote_path(args.path), remote_path(args.new_path)
    if files.is_dir(new_path):
        new_path = posixpath.join(new_path, posixpath.basename(path))
    files.copy(path, new_path)
    check_skipped(files)


def cmd_rm(files, args):
    files.remove(remote_path(args.path), args.recursive)


def cmd_df(files, args):
    path = remote_path(args.path)
    total, free = files.space(path)
    print("%s: %s free of %s" % (path, format_size(free), format_size(total)))


FILE_COMMANDS = {"ls": cmd_ls, "stat": cmd_stat, "get": cmd_get, "put": cmd_put, "mkdir": cmd_mkdir,
                 "cp": cmd_cp, "mv": cmd_mv, "rm": cmd_rm, "df": cmd_df}


def add_file_commands(commands):
    p = commands.add_parser("ls", help="list a folder")
    p.add_argument("path", nargs="?", default="")
    p = commands.add_parser("stat", help="show file information")
    p.add_argument("path")
    p = commands.add_parser("get", help="download a file or a folder")
    p.add_argument("path")
    p.add_argument("local", nargs="?", help="local file or folder (default: current folder)")
    p = commands.add_parser("put", help="upload a file or a folder, existing files are replaced")
    p.add_argument("local")
    p.add_argument("path", nargs="?", default="", help="remote file or folder (default: /ide)")
    p = commands.add_parser("mkdir", help="create a folder")
    p.add_argument("path")
    p = commands.add_parser("cp", help="copy a file or a folder on the console, existing files are replaced")
    p.add_argument("path")
    p.add_argument("new_path")
    p = commands.add_parser("mv", help="move or rename a file or a folder")
    p.add_argument("path")
    p.add_argument("new_path")
    p = commands.add_parser("rm", help="delete a file or a folder")
    p.add_argument("-r", "--recursive", action="store_true", help="delete a folder and its content")
    p.add_argument("path")
    p = commands.add_parser("df", help="show free space")
    p.add_argument("path", nargs="?", default="")


def shell(port):
    global current_folder
    try:
        import readline  # noqa: F401 (line edition and history)
    except ImportError:
        pass
    parser = argparse.ArgumentParser(prog="", add_help=False)
    commands = parser.add_subparsers(dest="command", required=True, metavar="command")
    add_file_commands(commands)
    p = commands.add_parser("cd", help="change the current folder on the console")
    p.add_argument("path", nargs="?", default="/ide")
    commands.add_parser("help", help="show this message")
    commands.add_parser("exit", help="quit")
    Client(port).hello()
    while True:
        try:
            line = input("%s> " % current_folder)
        except EOFError:
            print()
            return
        except KeyboardInterrupt:
            print()
            continue
        try:
            words = shlex.split(line)
            if not words:
                continue
            args = parser.parse_args(words)
            if args.command == "exit":
                return
            if args.command == "help":
                parser.print_help()
                continue
            # debug logs received since the last command
            termios.tcflush(port.fd, termios.TCIFLUSH)
            # new connection each time: the server may have been stopped since the last command
            files = Files(Client(port))
            if args.command == "cd":
                path = remote_path(args.path)
                if not files.stat(path).is_dir:
                    raise SerialError("%s: not a folder" % path)
                current_folder = path
            else:
                FILE_COMMANDS[args.command](files, args)
        except SystemExit:
            pass  # wrong arguments, already printed
        except KeyboardInterrupt:
            print("\ninterrupted")
        except (SerialError, OSError, ValueError) as e:
            print("error: %s" % e, file=sys.stderr)


def reboot(port, path=""):
    """path: program to start instead, older versions of retrodream ignore it and reboot"""
    client = Client(port)
    client.hello()
    try:
        client.request(CMD_REBOOT, path.encode(NAME_ENCODING), timeout=3.0, tries=1)
    except NoResponse:
        print("warning: no confirmation from the console", file=sys.stderr)


def test(client, size):
    before = client.hello()
    print("retrodream %s, sending and receiving %d KB..." % (before["version"], size // 1024), flush=True)
    wrong = done = 0
    start = time.monotonic()
    while done < size:
        # random data also contains parts of packet headers, unlike a fixed pattern
        block = os.urandom(min(client.block, size - done))
        if client.request(CMD_ECHO, block) != block:
            wrong += 1
        done += len(block)
    elapsed = time.monotonic() - start
    after = client.hello()
    print("time:            %.1f s" % elapsed)
    print("average speed:   %.1f KB/s (both directions, one at a time)" % (size * 2 / 1024 / elapsed))
    print("wrong blocks:    %d" % wrong)
    print("requests resent: %d" % client.retries)
    print("client errors:   %d broken packets" % client.reader.errors)
    print("server errors:   %d broken packets, %d fifo overruns, %d bytes dropped" % tuple(
        after[k] - before[k] for k in ("errors", "overruns", "dropped")))
    if wrong:
        raise SerialError("data was corrupted")


def console(port):
    print("--- console (ctrl+c to quit) ---", flush=True)
    printer = ConsolePrinter()
    reader = PacketReader()
    try:
        while True:
            # a packet that is never completed must not hide the next messages
            data = port.read(1 if reader.buffer else None)
            if not data:
                printer.write(bytes(reader.buffer))
                reader.reset()
            for kind, _, payload in reader.feed(data):
                if kind in (None, PKT_LOG):
                    printer.write(payload)
    except KeyboardInterrupt:
        print("\n--- console closed ---")


def find_dc_tool(path):
    if path:
        return path
    tool = shutil.which(DC_TOOL)
    if tool:
        return tool
    if os.access(DC_TOOL_PACBREW, os.X_OK):
        return DC_TOOL_PACBREW
    raise SerialError("%s not found, use --dc-tool" % DC_TOOL)


def load_binary(path):
    """return the memory image of an elf file, or the file itself if it's not an elf"""
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"\x7fELF":
        return data
    try:
        if data[4:6] != b"\x01\x01" or struct.unpack_from("<H", data, 18)[0] != 42:
            raise SerialError("%s: not a dreamcast elf" % path)
        entry, phoff = struct.unpack_from("<II", data, 24)
        phsize, phcount = struct.unpack_from("<HH", data, 42)
        image = bytearray()
        for i in range(phcount):
            kind, offset, _, address, size = struct.unpack_from("<5I", data, phoff + i * phsize)
            if kind != 1 or size == 0:  # PT_LOAD
                continue
            start = address - LOAD_ADDRESS
            if start < 0 or start + size > 0x1000000 or offset + size > len(data):
                raise SerialError("%s: unexpected load address (0x%x)" % (path, address))
            image.extend(bytes(max(0, start + size - len(image))))
            image[start:start + size] = data[offset:offset + size]
    except struct.error:
        raise SerialError("%s: broken elf" % path)
    if entry != LOAD_ADDRESS or not image:
        raise SerialError("%s: unexpected entry point (0x%x)" % (path, entry))
    return bytes(image)


def send_binary(client, path, reporter):
    image = load_binary(path)
    client.request(CMD_EXEC_BEGIN, struct.pack("<II", len(image), zlib.crc32(image)))
    progress = reporter.progress(path, len(image))
    for pos in range(0, len(image), client.block):
        block = image[pos:pos + client.block]
        client.request(CMD_EXEC_DATA, struct.pack("<I", pos) + block)
        progress.update(pos + len(block))
    progress.finish()
    try:
        # only once: the new binary must not receive this
        client.request(CMD_EXEC_RUN, timeout=3.0, tries=1)
    except NoResponse:
        reporter.warning("warning: no confirmation from the console, run it again if nothing happens")


def update(port, args):
    if not os.path.isfile(args.file):
        raise SerialError("%s: file not found" % args.file)
    image = load_binary(args.file)
    # the console may not start anymore with another file
    if RETRODREAM_TEXT not in image:
        raise SerialError("%s: not a retrodream binary" % args.file)
    files = Files(Client(port))
    path = remote_path(args.path)
    if files.is_dir(path):
        path = posixpath.join(path, posixpath.basename(RETRODREAM_PATH))
    with tempfile.TemporaryDirectory() as folder:
        local = os.path.join(folder, posixpath.basename(path))
        with open(local, "wb") as f:
            f.write(image)
        files.put_file(local, path)
    print("restarting...", flush=True)
    reboot(port, path)
    if DEBUG_BUILD_TEXT in image:
        console(port)


def run(port, args):
    if not os.path.isfile(args.file):
        raise SerialError("%s: file not found" % args.file)
    if not args.dc_tool:
        client = Client(port)
        try:
            client.hello()
        except NoResponse:
            print("retrodream is not answering, using dc-tool (dcload must be waiting on the console)", flush=True)
            # dcload may have answered something, dc-tool must not read it
            termios.tcflush(port.fd, termios.TCIFLUSH)
        else:
            send_binary(client, args.file, Reporter())
            console(port)
            return
    # the port stays open (but is not read) while dc-tool runs. dc-tool restores the settings it
    # found when it exits, which are ours, so the first messages are received at the right speed
    cmd = [find_dc_tool(args.dc_tool), "-t", args.port, "-b", str(args.baud), "-n", "-x", args.file]
    res = subprocess.run(cmd).returncode
    if res != 0:
        raise SerialError("dc-tool failed (%d)" % res)
    port.configure()
    console(port)


def main():
    parser = argparse.ArgumentParser(description="RetroDream serial client")
    parser.add_argument("-p", "--port", default=os.environ.get("RDSERIAL_PORT", DEFAULT_PORT),
                        help="serial port (default: $RDSERIAL_PORT or %s)" % DEFAULT_PORT)
    parser.add_argument("-b", "--baud", type=int, default=DEFAULT_BAUD,
                        help="baud rate (default: %(default)s, the one used by retrodream)")
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("console", help="show the debug console")
    p = commands.add_parser("run", help="upload and run an elf/bin, then show the debug console")
    p.add_argument("file")
    p.add_argument("--dc-tool", help="path to dc-tool-ser, always use it instead of trying retrodream first")
    p = commands.add_parser("update", help="replace retrodream on the console's drive with an elf/bin, then start it")
    p.add_argument("file")
    p.add_argument("path", nargs="?", default=RETRODREAM_PATH, help="remote file or folder (default: %(default)s)")
    commands.add_parser("hello", help="check that the serial server is running")
    p = commands.add_parser("test", help="measure speed and errors")
    p.add_argument("-s", "--size", type=int, default=1024, help="KB to send (default: %(default)s)")
    add_file_commands(commands)
    commands.add_parser("shell", help="type several commands")
    commands.add_parser("reboot", help="reboot the console")
    commands.add_parser("ui", help="graphical interface")
    args = parser.parse_args()
    # names which are not valid utf-8
    sys.stdout.reconfigure(errors="replace")
    sys.stderr.reconfigure(errors="replace")

    if args.command == "ui":
        try:
            import rdserial_ui
        except ImportError as e:
            print("error: %s (tkinter is in the python3-tk package on debian/ubuntu)" % e, file=sys.stderr)
            return 1
        return rdserial_ui.main(args.port, args.baud)

    port = None
    try:
        port = SerialPort(args.port, args.baud)
        if args.command == "run":
            run(port, args)
        elif args.command == "update":
            update(port, args)
        elif args.command == "hello":
            print("retrodream %(version)s, serial server ready" % Client(port).hello())
        elif args.command == "test":
            test(Client(port), max(args.size, 1) * 1024)
        elif args.command == "shell":
            shell(port)
        elif args.command == "reboot":
            reboot(port)
        elif args.command in FILE_COMMANDS:
            FILE_COMMANDS[args.command](Files(Client(port)), args)
        else:
            console(port)
    except (SerialError, OSError) as e:
        print("error: %s" % e, file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        return 130
    finally:
        if port:
            port.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
