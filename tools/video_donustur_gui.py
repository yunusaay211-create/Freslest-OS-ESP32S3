#!/usr/bin/env python3
"""Window for the ESP32-S3 video converter."""

import argparse
import subprocess
import sys
from pathlib import Path
from queue import Empty, Queue
from threading import Event, Thread

try:
    import tkinter as tk
    from tkinter import filedialog, font, ttk
except ImportError:
    sys.exit("Pencere için Python 3 kurulumunda Tcl/Tk desteğini etkinleştir.")

from video_donustur import MENU_PROFILES, menu_label, export_video, outputs


class ConverterWindow:
    def __init__(self, root, video=""):
        self.root = root
        self.source = tk.StringVar(master=root)
        self.output = tk.StringVar(master=root)
        self.status = tk.StringVar(master=root, value="Bir video dosyası seç.")
        self.results = Queue()
        self.cancel = Event()
        self.busy = False

        root.title("Freslest 1.5.8 · Video dönüştürücü")
        root.geometry("744x410")
        root.minsize(560, 390)
        root.protocol("WM_DELETE_WINDOW", self.close)
        default_font = font.nametofont("TkDefaultFont", root=root)
        if "Inter" in font.families(root=root):
            default_font.configure(family="Inter")
        default_font.configure(size=10)

        panel = ttk.Frame(root, padding=20)
        panel.pack(fill="both", expand=True)
        panel.columnconfigure(0, weight=1)
        ttk.Label(panel, text="Video dosyası").grid(row=0, column=0, sticky="w")
        ttk.Entry(panel, textvariable=self.source, state="readonly").grid(
            row=1, column=0, sticky="ew", pady=(4, 13))
        self.video_button = ttk.Button(panel, text="Video seç…", command=self.choose_video)
        self.video_button.grid(row=1, column=1, padx=(10, 0), pady=(4, 13), sticky="ew")

        ttk.Label(panel, text="Oynatma profili").grid(row=2, column=0, sticky="w")
        profiles = [menu_label(key) for key in MENU_PROFILES]
        self.profile = ttk.Combobox(panel, values=profiles, state="readonly")
        self.profile.current(0)
        self.profile.bind("<<ComboboxSelected>>", self.preview_names)
        self.profile.grid(row=3, column=0, columnspan=2, sticky="ew", pady=(4, 13))

        ttk.Label(panel, text="Çıktı dosyası").grid(row=4, column=0, sticky="w")
        ttk.Entry(panel, textvariable=self.output, state="readonly").grid(
            row=5, column=0, sticky="ew", pady=(4, 13))
        self.output_button = ttk.Button(panel, text="Konum seç…", command=self.choose_output)
        self.output_button.grid(row=5, column=1, padx=(10, 0), pady=(4, 13), sticky="ew")
        self.output_button.configure(state="disabled")

        self.progress = ttk.Progressbar(panel, mode="indeterminate")
        self.progress.grid(row=6, column=0, sticky="ew")
        self.progress.grid_remove()
        self.convert_button = ttk.Button(panel, text="Dönüştür", command=self.start)
        self.convert_button.grid(row=6, column=1, padx=(10, 0), sticky="e", ipadx=8, ipady=4)
        self.convert_button.configure(state="disabled")

        self.status_label = ttk.Label(panel, textvariable=self.status, justify="left")
        self.status_label.grid(row=7, column=0, columnspan=2, sticky="ew", pady=(11, 0))
        panel.bind("<Configure>", self.resize_status)
        if video:
            self.set_video(video)

    def resize_status(self, event):
        self.status_label.configure(wraplength=max(200, event.width - 40))

    def set_video(self, selected):
        source = Path(selected)
        self.source.set(str(source))
        self.output.set(str(source.with_suffix(".fsv")))
        self.output_button.configure(state="normal")
        self.convert_button.configure(state="normal")
        self.preview_names()

    def preview_names(self, event=None):
        key = MENU_PROFILES[self.profile.current()]
        if not self.output.get():
            self.status.set("Bir video dosyası seç.")
            return
        names = [p.name for p,_ in outputs(Path(self.output.get()),key)]
        if len(names) == 3:
            self.status.set("Üç çıktı · " + "   /   ".join(names))
        elif key.startswith("ortak") or key=="hafif":
            self.status.set("Tek dosya ILI9488, ILI9341 ve VGA ile uyumlu. Görüntü oranı korunur.")
        else:
            self.status.set("Dikey, kare ve yatay görüntü otomatik algılanır.")

    def choose_video(self):
        filename = filedialog.askopenfilename(
            parent=self.root,
            title="Video dosyası seç",
            filetypes=[("Video dosyaları", ("*.mp4", "*.mkv", "*.mov", "*.avi", "*.webm")),
                       ("Tüm dosyalar", "*")],
        )
        if filename:
            self.set_video(filename)

    def choose_output(self):
        current = Path(self.output.get() or "video.fsv")
        filename = filedialog.asksaveasfilename(
            parent=self.root,
            title="FSV dosyasını kaydet",
            initialdir=str(current.parent),
            initialfile=current.name,
            defaultextension=".fsv",
            confirmoverwrite=False,
            filetypes=[("ESP32-S3 video dosyası", "*.fsv")],
        )
        if filename:
            self.output.set(filename)
            self.preview_names()

    def set_busy(self, busy):
        self.busy = busy
        state = "disabled" if busy else "normal"
        for button in (self.video_button, self.output_button, self.convert_button):
            button.configure(state=state)
        self.profile.configure(state="disabled" if busy else "readonly")
        if busy:
            self.progress.grid()
            self.progress.start(12)
        else:
            self.progress.stop()
            self.progress.grid_remove()

    def start(self):
        source = Path(self.source.get())
        target = Path(self.output.get())
        key = MENU_PROFILES[self.profile.current()]
        self.set_busy(True)
        self.status.set("Yön ve çözünürlük algılanıyor, video dönüştürülüyor…")
        Thread(target=self.run_conversion, args=(source, target, key)).start()
        self.root.after(75, self.poll_result)

    def run_conversion(self, source, target, key):
        try:
            results = export_video(source, target, key, cancel=self.cancel,
                                   notify=lambda text:self.results.put((False,text)))
            if len(results)==1:
                out,n,info=results[0]
                message = f"Tamamlandı · {info} · {n} kare\n{out}"
            else:
                message = "Üç dosya hazır · " + "   /   ".join(o.name for o,_,_ in results) + "\n" + str(results[0][0].parent)
        except (OSError, ValueError, subprocess.SubprocessError) as error:
            message = str(error)
        self.results.put((True,message))

    def poll_result(self):
        try:
            while True:
                done,message = self.results.get_nowait()
                if done:
                    break
                if not self.cancel.is_set():
                    self.status.set(message)
        except Empty:
            self.root.after(75, self.poll_result)
            return
        if self.cancel.is_set():
            self.root.destroy()
            return
        self.set_busy(False)
        self.status.set(message)

    def close(self):
        if self.busy:
            self.cancel.set()
            self.status.set("Dönüştürme sonlandırılıyor…")
        else:
            self.root.destroy()


def main():
    parser = argparse.ArgumentParser(description="ESP32-S3 video dönüştürücü penceresi")
    parser.add_argument("video", nargs="?", default="")
    args = parser.parse_args()
    try:
        root = tk.Tk()
    except tk.TclError as error:
        parser.exit(1, f"Video dönüştürücü penceresi açılamadı: {error}\n")
    ConverterWindow(root, args.video)
    root.mainloop()


if __name__ == "__main__":
    main()
