"""RetroDream serial client: graphical interface, started with "rdserial.py ui"."""

import os
import posixpath
import queue
import shutil
import sys
import termios
import threading
import time
import tkinter as tk
from tkinter import filedialog, messagebox, simpledialog, ttk

import rdserial
from rdserial import Client, ConsolePrinter, Files, PacketReader, SerialError, SerialPort, format_size

DRAG_DISTANCE = 6
LOG_LINES = 2000


class Cancelled(Exception):
    pass


class LogDecoder(ConsolePrinter):
    """console output to text, without control characters"""

    def __init__(self, output):
        super().__init__()
        self.output = output

    def write(self, data):
        text = self.decoder.decode(data)
        self.output("".join(c for c in text if c in "\n\t" or c.isprintable()))


class JobProgress:
    def __init__(self, worker, name, size):
        self.worker = worker
        self.name = name
        self.size = size
        self.start = time.monotonic()
        self.last = 0
        # not cancelled here: the callers only clean up once they have this object
        self.show(0)

    def update(self, done):
        self.worker.check_cancel()
        self.show(done)

    def show(self, done):
        now = time.monotonic()
        if now - self.last > 0.1:
            self.last = now
            speed = done / 1024 / max(now - self.start, 0.001)
            text = "%s of %s, %.0f KB/s: %s" % (format_size(done), format_size(self.size), speed, self.name)
            self.worker.post("progress", text, done / self.size if self.size else 1)

    def finish(self):
        self.worker.post("progress", self.name, 1)

    def abort(self):
        pass


class Worker(threading.Thread):
    """the only thread using the serial port: runs jobs one by one, and shows the debug console between them.
    everything is sent to the interface with events, tkinter is not thread safe"""

    def __init__(self, port, baud):
        super().__init__(daemon=True)
        self.port_name = port
        self.baud = baud
        self.port = None
        self.jobs = queue.Queue()
        self.events = queue.Queue()
        self.cancel = threading.Event()
        self.stopping = False
        self.log = LogDecoder(lambda text: self.post("log", text))
        self.reader = PacketReader()

    # interface side

    def add(self, title, function, done=None, quiet=False):
        """function(worker) is called from the worker thread, done(result) from the interface.
        quiet: only show errors, to keep the result of the previous job visible"""
        self.jobs.put((title, function, done, quiet))

    def stop(self):
        self.stopping = True
        self.cancel.set()

    # worker side

    def post(self, *event):
        self.events.put(event)

    def check_cancel(self):
        if self.cancel.is_set():
            raise Cancelled()

    def ask(self, text):
        """ask a yes/no question from the worker thread"""
        answer = queue.Queue()
        self.post("ask", text, answer)
        while True:
            try:
                return answer.get(timeout=0.2)
            except queue.Empty:
                self.check_cancel()

    # reporter functions, see rdserial.Reporter

    def progress(self, name, size):
        return JobProgress(self, name, size)

    def message(self, text):
        self.check_cancel()
        self.post("progress", text, None)

    def warning(self, text):
        self.check_cancel()
        self.post("log", text + "\n")

    def client(self):
        """connect to the console. it's done for each job: the server may have been stopped since the last one"""
        if self.port is None:
            self.port = SerialPort(self.port_name, self.baud)
        self.read_log(0)
        client = Client(self.port)
        client.on_log = self.log.write
        return client

    def files(self):
        return Files(self.client(), self)

    def read_log(self, timeout):
        data = self.port.read(timeout)
        if not data and self.reader.buffer:
            # a packet that is never completed must not hide the next messages
            self.reader.reset()
        for kind, _, payload in self.reader.feed(data):
            if kind in (None, rdserial.PKT_LOG):
                self.log.write(payload)

    def close_port(self):
        if self.port:
            self.port.close()
            self.port = None

    def run(self):
        while not self.stopping:
            try:
                job = self.jobs.get(timeout=0.05)
            except queue.Empty:
                if self.port:
                    try:
                        self.read_log(0.05)
                    except (SerialError, OSError) as e:
                        self.close_port()
                        self.post("status", "error: %s" % e)
                continue
            self.run_job(*job)
        self.close_port()

    def run_job(self, title, function, done, quiet):
        self.cancel.clear()
        if self.stopping:
            return
        self.post("start", title, quiet)
        result = error = None
        try:
            result = function(self)
        except Cancelled:
            error = "cancelled"
        except (SerialError, OSError, ValueError, shutil.Error, termios.error) as e:
            error = str(e)
            if self.port and not os.path.exists(self.port_name):
                # adapter unplugged: open it again for the next job
                self.close_port()
        self.post("end", title, error, done, result, quiet)


class LocalSide:
    """files of the computer"""
    name = "Computer"
    path = os.path

    @staticmethod
    def list(worker, folder, hidden):
        entries = []
        with os.scandir(folder) as it:
            for e in it:
                if e.name.startswith(".") and not hidden:
                    continue
                try:
                    is_dir = e.is_dir()
                    size = 0 if is_dir else e.stat().st_size
                except OSError:
                    is_dir, size = False, 0
                entries.append(rdserial.Entry(e.name, is_dir, size, 0))
        return sorted(entries, key=lambda e: (not e.is_dir, e.name.lower()))

    @staticmethod
    def exists(files, path):
        return os.path.lexists(path)

    @staticmethod
    def mkdir(worker, path):
        os.mkdir(path)

    @staticmethod
    def move(worker, path, new_path):
        if os.path.lexists(new_path) and not (os.path.exists(path) and os.path.samefile(path, new_path)):
            raise SerialError("%s: already exists" % new_path)
        if rdserial.is_inside(new_path, path) and new_path.lower() != path.lower():
            raise SerialError("%s: can't move a folder into itself" % path)
        shutil.move(path, new_path)

    @staticmethod
    def copy(files, path, new_path):
        real, new_real = os.path.realpath(path), os.path.realpath(new_path)
        if new_real == real or new_real.startswith(real + os.sep):
            raise SerialError("%s: can't copy it into itself" % path)
        if os.path.isdir(path):
            shutil.copytree(path, new_path, dirs_exist_ok=True)
        else:
            shutil.copy2(path, new_path)


class RemoteSide:
    """files of the console"""
    name = "Dreamcast"
    path = posixpath

    @staticmethod
    def list(worker, folder, hidden):
        return worker.files().list(folder)

    @staticmethod
    def exists(files, path):
        try:
            files.stat(path)
            return True
        except rdserial.NoResponse:
            raise
        except SerialError as e:
            if e.status == 3:  # not found
                return False
            raise

    @staticmethod
    def mkdir(worker, path):
        worker.files().mkdir(path)

    @staticmethod
    def move(worker, path, new_path):
        worker.files().move(path, new_path)

    @staticmethod
    def copy(files, path, new_path):
        files.copy(path, new_path)


class Pane(ttk.Frame):
    """list of files of one side"""

    def __init__(self, parent, app, side, folder):
        super().__init__(parent)
        self.app = app
        self.side = side
        self.folder = folder
        self.entries = {}  # tree item: entry
        self.hidden = tk.BooleanVar(value=False)
        self.pressed = None

        top = ttk.Frame(self)
        top.pack(fill="x", pady=(0, 4))
        ttk.Label(top, text=side.name, font=("TkDefaultFont", 11, "bold")).pack(side="left", padx=(2, 8))
        ttk.Button(top, text="↑", width=3, command=self.go_up).pack(side="left")
        self.path_entry = ttk.Entry(top)
        self.path_entry.pack(side="left", fill="x", expand=True, padx=4)
        self.path_entry.insert(0, folder)
        self.path_entry.bind("<Return>", lambda e: self.load(self.path_entry.get()))
        ttk.Button(top, text="⟳", width=3, command=self.refresh).pack(side="left")
        if side is LocalSide:
            ttk.Checkbutton(top, text="Hidden", variable=self.hidden, command=self.refresh).pack(side="left", padx=4)

        body = ttk.Frame(self)
        body.pack(fill="both", expand=True)
        self.tree = ttk.Treeview(body, columns=("size",), selectmode="extended")
        self.tree.heading("#0", text="Name", anchor="w")
        self.tree.heading("size", text="Size", anchor="e")
        self.tree.column("#0", width=330, stretch=True)
        self.tree.column("size", width=90, anchor="e", stretch=False)
        self.tree.tag_configure("dir", foreground="#1a5fb4")
        self.tree.tag_configure("drop", background="#ffd27f", foreground="black")
        scroll = ttk.Scrollbar(body, command=self.tree.yview)
        self.tree.configure(yscrollcommand=scroll.set)
        scroll.pack(side="right", fill="y")
        self.tree.pack(side="left", fill="both", expand=True)

        self.menu = tk.Menu(self, tearoff=False)
        self.menu.add_command(label="Send to the other side", command=lambda: app.transfer_selection(self))
        self.menu.add_separator()
        self.menu.add_command(label="Copy", accelerator="Ctrl+C", command=self.copy)
        self.menu.add_command(label="Paste", accelerator="Ctrl+V", command=self.paste)
        self.menu.add_separator()
        self.menu.add_command(label="New folder...", accelerator="F7", command=self.new_folder)
        self.menu.add_command(label="Rename...", accelerator="F2", command=self.rename)
        if side is RemoteSide:
            self.menu.add_command(label="Delete...", accelerator="Del", command=self.delete)

        tree = self.tree
        tree.bind("<Double-1>", self.on_open)
        tree.bind("<Return>", self.on_open)
        tree.bind("<BackSpace>", lambda e: self.go_up())
        tree.bind("<F5>", lambda e: self.refresh())
        tree.bind("<F2>", lambda e: self.rename())
        tree.bind("<F7>", lambda e: self.new_folder())
        tree.bind("<Control-c>", lambda e: self.copy())
        tree.bind("<Control-v>", lambda e: self.paste())
        tree.bind("<Control-a>", lambda e: tree.selection_set(tree.get_children()))
        if side is RemoteSide:
            tree.bind("<Delete>", lambda e: self.delete())
        tree.bind("<Button-3>", self.on_menu)
        tree.bind("<ButtonPress-1>", self.on_press)
        tree.bind("<B1-Motion>", self.on_motion)
        tree.bind("<ButtonRelease-1>", self.on_release)
        tree.bind("<FocusIn>", lambda e: app.set_active(self))

    # folder

    def join(self, name):
        return self.side.path.join(self.folder, name)

    def load(self, folder):
        if self.side is LocalSide:
            folder = os.path.abspath(os.path.expanduser(folder))
        else:
            folder = "/" + posixpath.normpath(posixpath.join(self.folder, folder)).lstrip("/")
        hidden = self.hidden.get()
        self.app.worker.add("Reading %s" % folder, lambda w: self.side.list(w, folder, hidden),
                            lambda entries: self.show(folder, entries), quiet=True)

    def refresh(self):
        self.load(self.folder)

    def go_up(self):
        if self.side.path.dirname(self.folder) != self.folder:
            self.load(self.side.path.dirname(self.folder))

    def show(self, folder, entries):
        same = folder == self.folder
        selected = {self.entries[i].name for i in self.tree.selection()} if same else set()
        position = self.tree.yview()[0] if same else 0
        self.folder = folder
        self.path_entry.delete(0, "end")
        self.path_entry.insert(0, folder)
        self.tree.delete(*self.tree.get_children())
        self.entries = {}
        for entry in entries:
            item = self.tree.insert("", "end", text=" " + printable(entry.name),
                                    image=self.app.folder_icon if entry.is_dir else self.app.file_icon,
                                    values=("" if entry.is_dir else format_size(entry.size),),
                                    tags=("dir",) if entry.is_dir else ())
            self.entries[item] = entry
            if entry.name in selected:
                self.tree.selection_add(item)
        self.tree.yview_moveto(position)

    def selected(self):
        """names of the selected files"""
        return [self.entries[i].name for i in self.tree.selection()]

    # commands

    def run(self, title, function):
        self.app.run(title, function)

    def copy(self):
        if self.selected():
            self.app.clipboard = (self.side, [self.join(n) for n in self.selected()])
            self.app.set_status("%d copied: paste it in another folder" % len(self.selected()))

    def paste(self):
        if self.app.clipboard:
            self.app.copy(*self.app.clipboard, self.side, self.folder)

    def new_folder(self):
        name = simpledialog.askstring("New folder", "Name:", parent=self)
        if name and self.check_name(name):
            path = self.join(name)
            self.run("Creating %s" % path, lambda w: self.side.mkdir(w, path))

    def rename(self):
        names = self.selected()
        if len(names) != 1:
            return
        name = simpledialog.askstring("Rename", "New name:", initialvalue=names[0], parent=self)
        if name and name != names[0] and self.check_name(name):
            path, new_path = self.join(names[0]), self.join(name)
            self.run("Renaming %s" % path, lambda w: self.side.move(w, path, new_path))

    def check_name(self, name):
        if "/" in name or name in (".", ".."):
            messagebox.showerror("Error", "Invalid name", parent=self)
            return False
        return True

    def delete(self):
        names = self.selected()
        if not names or self.side is not RemoteSide:
            return
        shown = "\n".join(names[:10]) + ("\n..." if len(names) > 10 else "")
        if not messagebox.askyesno("Delete", "Delete from the console, with the content of folders?\n\n%s" % shown,
                                   icon="warning", default="no", parent=self):
            return
        paths = [self.join(n) for n in names]

        def job(worker):
            files = worker.files()
            for path in paths:
                files.remove(path, True)

        self.run("Deleting", job)

    # mouse

    def on_open(self, event):
        item = self.tree.identify_row(event.y) if event.type == tk.EventType.ButtonPress else self.tree.focus()
        entry = self.entries.get(item)
        if entry and entry.is_dir:
            self.load(self.join(entry.name))
        return "break"

    def on_menu(self, event):
        self.tree.focus_set()
        item = self.tree.identify_row(event.y)
        if item and item not in self.tree.selection():
            self.tree.selection_set(item)
        self.menu.tk_popup(event.x_root, event.y_root)

    def on_press(self, event):
        self.pressed = None
        item = self.tree.identify_row(event.y)
        if not item or self.tree.identify_region(event.x, event.y) not in ("tree", "cell"):
            return None
        self.pressed = (event.x_root, event.y_root, item)
        if item in self.tree.selection() and not event.state & 0x5:  # shift, control
            # keep the selection, to be able to drag several files
            self.tree.focus_set()
            self.tree.focus(item)
            return "break"
        return None

    def on_motion(self, event):
        if not self.pressed:
            return None
        x, y, _ = self.pressed
        if not self.app.drag and abs(event.x_root - x) + abs(event.y_root - y) > DRAG_DISTANCE and self.selected():
            self.app.start_drag(self)
        if self.app.drag:
            self.app.move_drag(event)
        return "break"

    def on_release(self, event):
        if self.app.drag:
            self.app.end_drag(event)
        elif self.pressed and not event.state & 0x5:
            # simple click on a selected file
            self.tree.selection_set(self.pressed[2])
        self.pressed = None


class App:
    def __init__(self, root, port, baud):
        self.root = root
        self.worker = Worker(port, baud)
        self.clipboard = None
        self.drag = None  # source pane
        self.drag_label = None
        self.drop = None  # pane, item (None: current folder)
        self.busy = False

        root.title("RetroDream serial - %s" % port)
        root.geometry("1000x680")
        root.minsize(700, 450)
        root.protocol("WM_DELETE_WINDOW", self.close)
        style = ttk.Style()
        if "clam" in style.theme_names():
            style.theme_use("clam")

        self.folder_icon = make_icon(("#c88a1a", 1, 3, 7, 6), ("#c88a1a", 1, 5, 15, 14), ("#f5c04a", 2, 6, 14, 13))
        self.file_icon = make_icon(("#8a8a8a", 3, 1, 13, 15), ("#ffffff", 4, 2, 12, 14), ("#b8b8b8", 5, 5, 11, 6),
                                   ("#b8b8b8", 5, 8, 11, 9), ("#b8b8b8", 5, 11, 9, 12))

        tools = ttk.Frame(root, padding=(6, 6, 6, 0))
        tools.pack(fill="x")
        for text, command in (("Send →", lambda: self.transfer_selection(self.local)),
                              ("← Get", lambda: self.transfer_selection(self.remote)),
                              ("New folder", lambda: self.active.new_folder()),
                              ("Rename", lambda: self.active.rename()),
                              ("Delete", lambda: self.remote.delete()),
                              ("Free space", self.free_space),
                              ("Run a build...", self.run_build)):
            ttk.Button(tools, text=text, command=command).pack(side="left", padx=2)

        # packed before the lists, to stay visible in a small window
        bottom = ttk.Frame(root, padding=6)
        bottom.pack(side="bottom", fill="x")
        self.cancel_button = ttk.Button(bottom, text="Cancel", command=self.worker.cancel.set, state="disabled")
        self.cancel_button.pack(side="right")
        self.bar = ttk.Progressbar(bottom, maximum=1, length=200)
        self.bar.pack(side="right", padx=6)
        self.status = ttk.Label(bottom, text="", anchor="w")
        self.status.pack(side="left", fill="x", expand=True)

        vertical = ttk.PanedWindow(root, orient="vertical")
        vertical.pack(fill="both", expand=True, padx=6, pady=6)
        panes = ttk.PanedWindow(vertical, orient="horizontal")
        vertical.add(panes, weight=4)
        self.local = Pane(panes, self, LocalSide, os.getcwd())
        self.remote = Pane(panes, self, RemoteSide, "/ide")
        panes.add(self.local, weight=1)
        panes.add(self.remote, weight=1)
        self.active = self.remote

        log_frame = ttk.Labelframe(vertical, text="Debug console")
        vertical.add(log_frame, weight=1)
        self.log = tk.Text(log_frame, height=7, state="disabled", wrap="word", background="#1e1e1e",
                           foreground="#d0d0d0", font="TkFixedFont")
        scroll = ttk.Scrollbar(log_frame, command=self.log.yview)
        self.log.configure(yscrollcommand=scroll.set)
        scroll.pack(side="right", fill="y")
        self.log.pack(fill="both", expand=True)

        self.worker.start()
        self.local.refresh()
        self.remote.refresh()
        self.poll()

    def set_active(self, pane):
        self.active = pane

    def set_status(self, text):
        self.status.configure(text=printable(text))

    def add_log(self, text):
        follow = self.log.yview()[1] >= 0.99
        self.log.configure(state="normal")
        self.log.insert("end", printable(text))
        lines = int(self.log.index("end-1c").split(".")[0])
        if lines > LOG_LINES:
            self.log.delete("1.0", "%d.0" % (lines - LOG_LINES))
        self.log.configure(state="disabled")
        if follow:
            self.log.see("end")

    # jobs

    def run(self, title, function):
        """run a job which changes files"""
        self.worker.add(title, function, None)

    def poll(self):
        try:
            # don't freeze the interface if there are a lot of logs
            for _ in range(200):
                self.handle(*self.worker.events.get_nowait())
        except queue.Empty:
            pass
        self.root.after(50, self.poll)

    def handle(self, event, *args):
        if event == "log":
            self.add_log(args[0])
        elif event == "status":
            self.set_status(args[0])
        elif event == "start":
            self.busy = True
            if not args[1]:
                self.set_status(args[0] + "...")
            self.bar.configure(value=0)
            self.cancel_button.configure(state="normal")
        elif event == "progress":
            self.set_status(args[0])
            if args[1] is not None:
                self.bar.configure(value=args[1])
        elif event == "ask":
            text, answer = args
            answer.put(messagebox.askyesno("Replace", text, default="no", parent=self.root))
        elif event == "end":
            title, error, done, result, quiet = args
            self.busy = False
            self.bar.configure(value=0)
            self.cancel_button.configure(state="disabled")
            if error or not quiet:
                self.set_status("%s: %s" % (title, error) if error else "%s: done" % title)
            if done is None:
                # files may have been changed, even if there was an error
                self.local.refresh()
                self.remote.refresh()
                if error and error != "cancelled":
                    messagebox.showerror(title, error, parent=self.root)
            elif error:
                self.add_log("%s: %s\n" % (title, error))
            else:
                done(result)

    def copy(self, side, paths, new_side, folder):
        """copy files to a folder of any side"""

        def job(worker):
            files = worker.files() if RemoteSide in (side, new_side) else None
            targets = [(p, new_side.path.join(folder, side.path.basename(p))) for p in paths]
            existing = [new_side.path.basename(t) for p, t in targets
                        if not (side is new_side and p == t) and new_side.exists(files, t)]
            if existing and not worker.ask("Already in %s:\n\n%s\n\nReplace? (folders are merged)" % (
                    folder, "\n".join(existing[:10]) + ("\n..." if len(existing) > 10 else ""))):
                raise Cancelled()
            for path, new_path in targets:
                worker.check_cancel()
                if side is new_side:
                    side.copy(files, path, new_path)
                elif new_side is RemoteSide:
                    files.put_entry(path, new_path)
                else:
                    files.get_entry(path, new_path, files.stat(path))
            if files:
                rdserial.check_skipped(files)

        self.run("Copying to %s" % folder, job)

    def move(self, side, paths, folder):
        def job(worker):
            for path in paths:
                side.move(worker, path, side.path.join(folder, side.path.basename(path)))

        self.run("Moving to %s" % folder, job)

    def transfer_selection(self, pane):
        other = self.remote if pane is self.local else self.local
        if pane.selected():
            self.copy(pane.side, [pane.join(n) for n in pane.selected()], other.side, other.folder)

    def free_space(self):
        folder = self.remote.folder

        def done(space):
            self.set_status("%s: %s free of %s" % (folder, format_size(space[1]), format_size(space[0])))

        self.worker.add("Free space", lambda w: w.files().space(folder), done)

    def run_build(self):
        path = filedialog.askopenfilename(parent=self.root, title="Build to run on the console",
                                          initialdir=self.local.folder,
                                          filetypes=[("Dreamcast binaries", "*.elf *.bin"), ("All files", "*")])
        if not path:
            return

        def job(worker):
            client = worker.client()
            client.hello()
            rdserial.send_binary(client, path, worker)

        self.worker.add("Running %s" % path, job, lambda result: self.set_status("%s: started" % path))

    # drag and drop

    def start_drag(self, pane):
        self.drag = pane
        names = pane.selected()
        self.drag_label = tk.Toplevel(self.root)
        self.drag_label.overrideredirect(True)
        tk.Label(self.drag_label, text=printable(names[0]) if len(names) == 1 else "%d files" % len(names),
                 background="#ffd27f", foreground="black", padx=6, pady=2).pack()
        self.root.configure(cursor="hand2")

    def find_drop(self, event):
        """return the pane and the folder item under the mouse"""
        widget = self.root.winfo_containing(event.x_root, event.y_root)
        for pane in (self.local, self.remote):
            if widget is pane.tree:
                item = pane.tree.identify_row(event.y_root - pane.tree.winfo_rooty())
                entry = pane.entries.get(item)
                if not entry or not entry.is_dir or (pane is self.drag and item in pane.tree.selection()):
                    item = None
                if pane is self.drag and item is None:
                    return None
                return pane, item
        return None

    def set_drop(self, drop):
        if drop == self.drop:
            return
        if self.drop and self.drop[1] and self.drop[0].tree.exists(self.drop[1]):
            self.drop[0].tree.item(self.drop[1], tags=("dir",))
        if drop and drop[1]:
            drop[0].tree.item(drop[1], tags=("drop",))
        self.drop = drop

    def move_drag(self, event):
        # not under the mouse, or it would be the widget found by find_drop
        self.drag_label.geometry("+%d+%d" % (event.x_root + 14, event.y_root + 10))
        self.set_drop(self.find_drop(event))

    def end_drag(self, event):
        drop = self.find_drop(event)
        source = self.drag
        self.set_drop(None)
        self.drag_label.destroy()
        self.drag = self.drag_label = None
        self.root.configure(cursor="")
        if not drop:
            return
        pane, item = drop
        folder = pane.join(pane.entries[item].name) if item else pane.folder
        paths = [source.join(n) for n in source.selected()]
        if pane is source and not event.state & 0x4:  # control: copy
            self.move(source.side, paths, folder)
        else:
            self.copy(source.side, paths, pane.side, folder)

    def close(self):
        if (self.busy or not self.worker.jobs.empty()) and not messagebox.askyesno(
                "Quit", "Something is still running. Cancel it and quit?", default="no", parent=self.root):
            return
        self.worker.stop()
        # let it delete an incomplete file
        self.worker.join(5)
        self.root.destroy()


def make_icon(*rectangles):
    """16x16 icon: (color, left, top, right, bottom)"""
    icon = tk.PhotoImage(width=16, height=16)
    for color, *area in rectangles:
        icon.put(color, to=area)
    return icon


def printable(text):
    """names which are not valid utf-8 can't be displayed"""
    return text.encode("utf-8", "replace").decode("utf-8")


def main(port, baud):
    try:
        root = tk.Tk()
    except tk.TclError as e:
        print("error: %s" % e, file=sys.stderr)
        return 1
    App(root, port, baud)
    root.mainloop()
    return 0
