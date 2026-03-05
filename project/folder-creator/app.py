import os
import ctypes
from ctypes import wintypes
import tkinter as tk

# ── Win32 constants ──────────────────────────────────────────
LVM_FIRST            = 0x1000
LVM_GETITEMCOUNT     = LVM_FIRST + 4
LVM_SETITEMPOSITION  = LVM_FIRST + 15
LVM_GETITEMSPACING   = LVM_FIRST + 51
LVM_GETITEMTEXTW     = LVM_FIRST + 115

LVIF_TEXT        = 0x0001
LVS_AUTOARRANGE  = 0x0100
GWL_STYLE        = -16
WM_COMMAND       = 0x0111

# Desktop context menu command IDs
CMD_AUTO_ARRANGE  = 0x7041
CMD_ALIGN_TO_GRID = 0x7042

PROCESS_VM_OPERATION = 0x0008
PROCESS_VM_READ      = 0x0010
PROCESS_VM_WRITE     = 0x0020

MEM_COMMIT     = 0x1000
MEM_RELEASE    = 0x8000
PAGE_READWRITE = 0x04

SHCNE_UPDATEDIR = 0x00001000
SHCNF_PATHW     = 0x0005

SM_XVIRTUALSCREEN  = 76
SM_YVIRTUALSCREEN  = 77
SM_CXVIRTUALSCREEN = 78
SM_CYVIRTUALSCREEN = 79

user32   = ctypes.WinDLL("user32", use_last_error=True)
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
shell32  = ctypes.windll.shell32

kernel32.OpenProcess.restype = wintypes.HANDLE
kernel32.VirtualAllocEx.restype = ctypes.c_void_p
kernel32.VirtualAllocEx.argtypes = [
    wintypes.HANDLE, ctypes.c_void_p, ctypes.c_size_t,
    wintypes.DWORD, wintypes.DWORD,
]
kernel32.VirtualFreeEx.argtypes = [
    wintypes.HANDLE, ctypes.c_void_p, ctypes.c_size_t, wintypes.DWORD,
]
kernel32.WriteProcessMemory.argtypes = [
    wintypes.HANDLE, ctypes.c_void_p, ctypes.c_void_p,
    ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t),
]
kernel32.WriteProcessMemory.restype = wintypes.BOOL
kernel32.ReadProcessMemory.argtypes = [
    wintypes.HANDLE, ctypes.c_void_p, ctypes.c_void_p,
    ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t),
]
kernel32.ReadProcessMemory.restype = wintypes.BOOL
user32.SendMessageW.restype = ctypes.c_ssize_t
user32.ScreenToClient.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.POINT)]
user32.GetWindowLongW.restype = ctypes.c_long
user32.GetWindowLongW.argtypes = [wintypes.HWND, ctypes.c_int]


class LVITEMW(ctypes.Structure):
    _fields_ = [
        ("mask",       wintypes.UINT),
        ("iItem",      ctypes.c_int),
        ("iSubItem",   ctypes.c_int),
        ("state",      wintypes.UINT),
        ("stateMask",  wintypes.UINT),
        ("pszText",    ctypes.c_void_p),
        ("cchTextMax", ctypes.c_int),
        ("iImage",     ctypes.c_int),
        ("lParam",     ctypes.c_ssize_t),
        ("iIndent",    ctypes.c_int),
        ("iGroupId",   ctypes.c_int),
        ("cColumns",   wintypes.UINT),
        ("puColumns",  ctypes.c_void_p),
        ("piColFmt",   ctypes.c_void_p),
        ("iGroup",     ctypes.c_int),
    ]


class DesktopIcons:
    def __init__(self, log_fn=None):
        self.lv = None
        self.defview = None
        self._log = log_fn or (lambda s: None)
        self._find()

    def _find(self):
        progman = user32.FindWindowW("Progman", None)
        self.defview = user32.FindWindowExW(progman, 0, "SHELLDLL_DefView", None)
        if not self.defview:
            w = 0
            while True:
                w = user32.FindWindowExW(0, w, "WorkerW", None)
                if not w:
                    break
                self.defview = user32.FindWindowExW(w, 0, "SHELLDLL_DefView", None)
                if self.defview:
                    break
        if self.defview:
            self.lv = user32.FindWindowExW(self.defview, 0, "SysListView32", None)

    @property
    def ok(self):
        return bool(self.lv)

    def disable_auto_arrange(self):
        """Отключить авто-упорядочивание если включено."""
        if not self.defview or not self.lv:
            return
        style = user32.GetWindowLongW(self.lv, GWL_STYLE)
        if style & LVS_AUTOARRANGE:
            self._log("  [auto] Отключаю 'Упорядочить автоматически'...")
            user32.SendMessageW(self.defview, WM_COMMAND, CMD_AUTO_ARRANGE, 0)

    def spacing(self):
        r = user32.SendMessageW(self.lv, LVM_GETITEMSPACING, 0, 0)
        return r & 0xFFFF, (r >> 16) & 0xFFFF

    def screen_to_client(self, sx, sy):
        pt = wintypes.POINT(sx, sy)
        user32.ScreenToClient(self.lv, ctypes.byref(pt))
        return pt.x, pt.y

    def diagnose(self):
        if not self.lv:
            return "ListView не найден"

        pid = wintypes.DWORD()
        user32.GetWindowThreadProcessId(self.lv, ctypes.byref(pid))
        proc = kernel32.OpenProcess(
            PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE,
            False, pid.value,
        )
        if not proc:
            return f"OpenProcess failed (err={ctypes.get_last_error()}). Запусти от имени администратора."

        struct_sz = ctypes.sizeof(LVITEMW)
        text_buf = 520
        rmem = kernel32.VirtualAllocEx(proc, None, struct_sz + text_buf, MEM_COMMIT, PAGE_READWRITE)
        if not rmem:
            kernel32.CloseHandle(proc)
            return f"VirtualAllocEx failed (err={ctypes.get_last_error()})"

        text_addr = rmem + struct_sz
        written = ctypes.c_size_t()
        try:
            count = user32.SendMessageW(self.lv, LVM_GETITEMCOUNT, 0, 0)
            if count == 0:
                return "ListView найден, 0 иконок"

            item = LVITEMW()
            item.mask = LVIF_TEXT
            item.iItem = 0
            item.pszText = text_addr
            item.cchTextMax = text_buf // 2

            kernel32.WriteProcessMemory(proc, rmem, ctypes.byref(item), struct_sz, ctypes.byref(written))
            user32.SendMessageW(self.lv, LVM_GETITEMTEXTW, 0, rmem)

            buf = (ctypes.c_byte * text_buf)()
            kernel32.ReadProcessMemory(proc, text_addr, buf, text_buf, ctypes.byref(written))
            name = bytes(buf).decode("utf-16-le").rstrip("\x00")

            cx, cy = self.spacing()
            style = user32.GetWindowLongW(self.lv, GWL_STYLE)
            auto = "ДА" if style & LVS_AUTOARRANGE else "нет"
            return f"OK: {count} иконок, первая: «{name}», spacing: {cx}x{cy}, auto-arrange: {auto}"
        finally:
            kernel32.VirtualFreeEx(proc, rmem, 0, MEM_RELEASE)
            kernel32.CloseHandle(proc)

    def find_items(self, names):
        pid = wintypes.DWORD()
        user32.GetWindowThreadProcessId(self.lv, ctypes.byref(pid))
        proc = kernel32.OpenProcess(
            PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE,
            False, pid.value,
        )
        if not proc:
            self._log(f"  [debug] OpenProcess failed err={ctypes.get_last_error()}")
            return {}

        struct_sz = ctypes.sizeof(LVITEMW)
        text_buf = 520
        rmem = kernel32.VirtualAllocEx(proc, None, struct_sz + text_buf, MEM_COMMIT, PAGE_READWRITE)
        if not rmem:
            self._log(f"  [debug] VirtualAllocEx failed err={ctypes.get_last_error()}")
            kernel32.CloseHandle(proc)
            return {}

        text_addr = rmem + struct_sz
        want = set(names)
        found = {}
        written = ctypes.c_size_t()

        try:
            count = user32.SendMessageW(self.lv, LVM_GETITEMCOUNT, 0, 0)
            self._log(f"  [debug] ListView: {count} иконок, ищем {len(names)} папок")
            for i in range(count):
                item = LVITEMW()
                item.mask = LVIF_TEXT
                item.iItem = i
                item.pszText = text_addr
                item.cchTextMax = text_buf // 2

                kernel32.WriteProcessMemory(proc, rmem, ctypes.byref(item), struct_sz, ctypes.byref(written))
                user32.SendMessageW(self.lv, LVM_GETITEMTEXTW, i, rmem)

                buf = (ctypes.c_byte * text_buf)()
                kernel32.ReadProcessMemory(proc, text_addr, buf, text_buf, ctypes.byref(written))
                name = bytes(buf).decode("utf-16-le").rstrip("\x00")

                if name in want:
                    found[name] = i
                if len(found) == len(want):
                    break

            self._log(f"  [debug] Найдено: {len(found)}/{len(names)}")
        finally:
            kernel32.VirtualFreeEx(proc, rmem, 0, MEM_RELEASE)
            kernel32.CloseHandle(proc)
        return found

    def place_row(self, names, screen_x, screen_y):
        """Расставить иконки горизонтально в линию."""
        # отключаем авто-упорядочивание
        self.disable_auto_arrange()

        cx, _ = self.spacing()
        lx, ly = self.screen_to_client(screen_x, screen_y)
        self._log(f"  [debug] screen({screen_x},{screen_y}) → client({lx},{ly}), шаг={cx}")

        idx_map = self.find_items(names)

        placed = []
        for j, n in enumerate(names):
            if n not in idx_map:
                continue
            x = lx + j * cx
            y = ly
            # MAKELPARAM(x, y) = LOWORD=x, HIWORD=y
            lp = ((y & 0xFFFF) << 16) | (x & 0xFFFF)
            user32.SendMessageW(self.lv, LVM_SETITEMPOSITION, idx_map[n], lp)
            self._log(f"  [pos] {n} → ({x}, {y})")
            placed.append(n)
        return placed


class App:
    def __init__(self, root):
        self.root = root
        root.title("Создание папок на рабочем столе")
        root.geometry("750x420")
        root.minsize(500, 300)

        self.desktop = os.path.join(os.path.expanduser("~"), "Desktop")
        self.icons = DesktopIcons(log_fn=self._msg)
        self._names = []

        tk.Label(root, text="Номера (через пробел или каждый на новой строке):",
                 fg="gray").pack(anchor="w", padx=10, pady=(5,0))

        input_frame = tk.Frame(root)
        input_frame.pack(fill=tk.X, padx=10, pady=(2, 5))
        self.entry = tk.Text(input_frame, height=4, font=("Consolas", 11))
        self.entry.pack(side=tk.LEFT, fill=tk.X, expand=True)
        tk.Button(input_frame, text="Создать", command=self._start, height=3).pack(side=tk.LEFT, padx=(5,0))

        self.log = tk.Text(root, height=18, state=tk.DISABLED, font=("Consolas", 9))
        self.log.pack(fill=tk.BOTH, expand=True, padx=10, pady=(5, 10))

        diag = self.icons.diagnose()
        self._msg(f"Диагностика: {diag}")

    def _msg(self, text):
        self.log.config(state=tk.NORMAL)
        self.log.insert(tk.END, text + "\n")
        self.log.see(tk.END)
        self.log.config(state=tk.DISABLED)

    def _start(self):
        names = self.entry.get("1.0", tk.END).split()
        if not names:
            self._msg("Введите хотя бы один номер.")
            return
        if not self.icons.ok:
            self._msg("Ошибка: не найден рабочий стол.")
            return
        self._names = names
        self._msg("Кликните на рабочем столе — папки встанут в ряд →")
        self._show_overlay()

    def _show_overlay(self):
        ov = tk.Toplevel(self.root)
        ov.overrideredirect(True)
        vx = user32.GetSystemMetrics(SM_XVIRTUALSCREEN)
        vy = user32.GetSystemMetrics(SM_YVIRTUALSCREEN)
        vw = user32.GetSystemMetrics(SM_CXVIRTUALSCREEN)
        vh = user32.GetSystemMetrics(SM_CYVIRTUALSCREEN)
        ov.geometry(f"{vw}x{vh}+{vx}+{vy}")
        ov.attributes("-alpha", 0.2)
        ov.attributes("-topmost", True)
        ov.configure(bg="black")

        tk.Label(ov, text="Кликните куда поставить папки\n(Esc — отмена)",
                 fg="white", bg="black", font=("Arial", 24)).place(relx=0.5, rely=0.5, anchor="center")

        ov.bind("<Button-1>", lambda e: self._on_click(e, ov))
        ov.bind("<Escape>", lambda e: ov.destroy())
        ov.focus_force()

    def _on_click(self, event, overlay):
        sx, sy = event.x_root, event.y_root
        overlay.destroy()

        created = []
        for name in self._names:
            path = os.path.join(self.desktop, name)
            if not os.path.exists(path):
                os.makedirs(path)
                created.append(name)
                self._msg(f"  Создана: {name}")
            else:
                suf = 2
                while True:
                    alt = f"{name} ({suf})"
                    if not os.path.exists(os.path.join(self.desktop, alt)):
                        break
                    suf += 1
                os.makedirs(os.path.join(self.desktop, alt))
                created.append(alt)
                self._msg(f"  Создана: {alt}  (дубликат)")

        shell32.SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW,
                               ctypes.create_unicode_buffer(self.desktop), None)

        self._place_retry(created, sx, sy, attempt=1)

    def _place_retry(self, names, sx, sy, attempt):
        placed = self.icons.place_row(names, sx, sy)
        if placed:
            self._msg(f"Готово: {len(placed)} папок в линию\n")
            self.entry.delete("1.0", tk.END)
        elif attempt < 5:
            self._msg(f"  Попытка {attempt} — жду Explorer...")
            self.root.after(1000, lambda: self._place_retry(names, sx, sy, attempt + 1))
        else:
            self._msg("Не удалось расставить после 5 попыток.\n")
            self.entry.delete("1.0", tk.END)


if __name__ == "__main__":
    root = tk.Tk()
    App(root)
    root.mainloop()
