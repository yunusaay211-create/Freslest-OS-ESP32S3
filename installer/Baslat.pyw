"""Double-click launcher for the source ZIP. Never opens a port on startup."""
from pathlib import Path
import os
import subprocess
import sys
import tkinter as tk
from tkinter import messagebox

ROOT = Path(__file__).resolve().parent
APP = ROOT / 'installer' / 'installer.py'
PYTHON = Path(sys.executable)
ENV = ROOT / '.freslest-python'
LOCAL = ENV / ('Scripts/python.exe' if os.name == 'nt' else 'bin/python')
FLAGS = getattr(subprocess, 'CREATE_NO_WINDOW', 0)
CHECK = ("import esptool,serial,tkinter; "
         "raise SystemExit(esptool.__version__ != '4.11.0' or serial.__version__ != '3.5')")


def run(args, **opts):
    return subprocess.run(args, cwd=ROOT, creationflags=FLAGS, **opts)


def suitable(python):
    return python.is_file() and run([python, '-c', CHECK], capture_output=True).returncode == 0


def launch():
    if not APP.is_file() or not (ROOT/'firmware/external-assets-v1').is_file():
        raise ValueError('ZIP dosyasının tamamını ayrı bir klasöre çıkar.')
    python = PYTHON
    if not suitable(python):
        if sys.version_info[:2] < (3, 10):
            raise ValueError('Python 3.11 ve Tk desteği gerekli.')
        if not suitable(LOCAL):
            if not messagebox.askyesno('Freslest', 'Kurucu için esptool 4.11.0 ve pyserial 3.5 gerekli. '
                    'Bu klasörde ayrı bir Python ortamı oluşturup paketleri ve bağımlılıklarını '
                    'PyPI üzerinden indirmek istiyor musun? Karta veri yazılmaz.'):
                return 1
            label = tk.Label(root, text='Kurulum araçları hazırlanıyor…', padx=35, pady=25)
            label.pack()
            root.deiconify()
            root.update()
            with (ROOT/'kurulum.log').open('w',encoding='utf-8') as log:
                opts = dict(stdout=log, stderr=subprocess.STDOUT, check=True)
                run([PYTHON, '-m', 'venv', ENV], **opts)
                run([LOCAL, '-m', 'pip', '--disable-pip-version-check', 'install',
                     'esptool==4.11.0', 'pyserial==3.5'], **opts)
            root.withdraw()
            if not suitable(LOCAL):
                raise ValueError('Python paketlerini ve kurulum.log dosyasını kontrol et.')
        python = LOCAL
    root.withdraw()
    return run([python, APP, *sys.argv[1:]], check=True).returncode


if __name__ == '__main__':
    root = tk.Tk()
    root.title('Freslest')
    root.withdraw()
    try:
        sys.exit(launch())
    except (OSError, ValueError, subprocess.SubprocessError) as err:
        messagebox.showerror('Freslest', f'{err}\nZIP dosyasının tamamını çıkar. Python 3.11 ve internet erişimini kontrol et.')
        sys.exit(1)
    finally:
        root.destroy()
