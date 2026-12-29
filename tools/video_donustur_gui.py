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

from video_donustur import MENU_PROFILES, RATES, SETS, menu_label, export_video, outputs


class ConverterWindow:
    def __init__(self, root, video=""):
        self.root = root
        self.source = tk.StringVar(master=root)
        self.output = tk.StringVar(master=root)
        self.status = tk.StringVar(master=root, value="Bir video dosyası seç.")
        self.results = Queue()
        self.cancel = Event()
        self.busy = False
        self.closing = False

        root.title("Freslest 1.6.3 · Video dönüştürücü")
        root.geometry("760x480")
        root.minsize(610, 460)
        root.protocol("WM_DELETE_WINDOW", self.close)
        default_font = font.nametofont("TkDefaultFont", root=root)
        if "Inter" in font.families(root=root):
            default_font.configure(family="Inter")
        default_font.configure(size=10)

        panel = ttk.Frame(root, padding=20)
        panel.pack(fill="both", expand=True)
        panel.columnconfigure(0, weight=1)
        ttk.Label(panel, text="Video dosyası veya doğrudan HTTP(S) video bağlantısı").grid(row=0, column=0, sticky="w")
        self.input_entry=ttk.Entry(panel, textvariable=self.source)
        self.input_entry.grid(row=1, column=0, sticky="ew", pady=(4, 13))
        self.video_button = ttk.Button(panel, text="Video seç…", command=self.choose_video)
        self.video_button.grid(row=1, column=1, padx=(10, 0), pady=(4, 13), sticky="ew")

        ttk.Label(panel, text="Oynatma profili").grid(row=2, column=0, sticky="w")
        profiles = [menu_label(key) for key in MENU_PROFILES]
        self.profile = ttk.Combobox(panel, values=profiles, state="readonly")
        self.profile.current(0)
        self.profile.bind("<<ComboboxSelected>>", self.preview_names)
        self.profile.grid(row=3, column=0, columnspan=2, sticky="ew", pady=(4, 13))

        options=ttk.Frame(panel)
        options.grid(row=4,column=0,columnspan=2,sticky="ew",pady=(0,12))
        ttk.Label(options,text="FPS").pack(side="left")
        self.fps=ttk.Combobox(options,values=["Profil",*map(str,RATES)],state="readonly",width=8)
        self.fps.current(0)
        self.fps.pack(side="left",padx=(6,16))
        ttk.Label(options,text="En büyük boyut").pack(side="left")
        self.bounds=ttk.Combobox(options,values=["Profil","192x128","128x192","160x160","256x160","160x240","320x240","480x320"],width=12)
        self.bounds.current(0)
        self.bounds.pack(side="left",padx=6)
        self.cancel_button=ttk.Button(options,text="İptal",state="disabled",command=self.interrupt)
        self.cancel_button.pack(side="right")
        ttk.Label(panel, text="Çıktı dosyası").grid(row=5, column=0, sticky="w")
        ttk.Entry(panel, textvariable=self.output, state="readonly").grid(
            row=6, column=0, sticky="ew", pady=(4, 13))
        self.output_button = ttk.Button(panel, text="Konum seç…", command=self.choose_output)
        self.output_button.grid(row=6, column=1, padx=(10, 0), pady=(4, 13), sticky="ew")
        self.output_button.configure(state="disabled")

        self.progress = ttk.Progressbar(panel, mode="indeterminate")
        self.progress.grid(row=7, column=0, sticky="ew")
        self.progress.grid_remove()
        self.convert_button = ttk.Button(panel, text="Dönüştür", command=self.start)
        self.convert_button.grid(row=7, column=1, padx=(10, 0), sticky="e", ipadx=8, ipady=4)
        self.convert_button.configure(state="disabled")

        self.status_label = ttk.Label(panel, textvariable=self.status, justify="left")
        self.status_label.grid(row=8, column=0, columnspan=2, sticky="ew", pady=(11, 0))
        panel.bind("<Configure>", self.resize_status)
        self.source.trace_add("write", self.source_changed)
        if video:
            self.set_video(video)

    def resize_status(self, event):
        self.status_label.configure(wraplength=max(200, event.width - 40))

    def set_video(self, selected):
        self.source.set(str(selected))

    def source_changed(self, *_):
        name=self.source.get().strip()
        remote='://' in name
        if not name:
            self.output.set("")
        elif remote:
            self.output.set(str(Path.home()/"video.fsv"))
        else:
            try:
                self.output.set(str(Path(name).with_suffix(".fsv")))
            except ValueError:
                self.output.set("")
        state="normal" if self.output.get() else "disabled"
        self.output_button.configure(state=state)
        self.convert_button.configure(state=state)
        self.preview_names()
        if remote:
            self.status.set("Yalnızca kullanım iznin olan doğrudan video bağlantılarını gir. Çıktı konumunu kontrol et.")

    def preview_names(self, event=None):
        key = MENU_PROFILES[self.profile.current()]
        multiple=key in SETS
        if multiple:self.bounds.current(0)
        self.bounds.configure(state="disabled" if multiple or self.busy else "normal")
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
        self.input_entry.configure(state=state)
        self.cancel_button.configure(state="normal" if busy else "disabled")
        self.profile.configure(state="disabled" if busy else "readonly")
        self.fps.configure(state="disabled" if busy else "readonly")
        self.bounds.configure(state="disabled" if busy or MENU_PROFILES[self.profile.current()] in SETS else "normal")
        if busy:
            self.progress.grid()
            self.progress.start(12)
        else:
            self.progress.stop()
            self.progress.grid_remove()

    def start(self):
        if self.busy:return
        source=self.source.get().strip()
        fps=None if self.fps.current()==0 else int(self.fps.get())
        bounds=None
        if self.bounds.get().strip() not in ("","Profil"):
            value=self.bounds.get().lower().replace("×","x").split("x")
            if len(value)!=2 or not all(i.isdecimal() and len(i)<=3 for i in value):
                self.status.set("Boyutu 192x128 gibi gir veya Profil seç.")
                return
            bounds=tuple(map(int,value))
        self.cancel.clear()
        target = Path(self.output.get())
        key = MENU_PROFILES[self.profile.current()]
        self.set_busy(True)
        self.status.set("Yön ve çözünürlük algılanıyor, video dönüştürülüyor…")
        Thread(target=self.run_conversion, args=(source, target, key, fps, bounds)).start()
        self.root.after(75, self.poll_result)

    def run_conversion(self, source, target, key, fps, bounds):
        try:
            results = export_video(source, target, key, cancel=self.cancel, fps=fps, bounds=bounds,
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
        if self.closing:
            self.root.destroy()
            return
        self.set_busy(False)
        self.status.set(message)

    def interrupt(self):
        self.cancel.set()
        self.cancel_button.configure(state="disabled")
        self.status.set("Dönüştürme sonlandırılıyor…")

    def close(self):
        if self.busy:
            self.closing=True
            self.interrupt()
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
