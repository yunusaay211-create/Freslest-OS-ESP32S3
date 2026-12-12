"""Hardware pages for the Windows installation wizard."""
import tkinter as tk
from tkinter import ttk
from board_config import Board, BITS, GROUPS, TITLES, DEFAULT, numeric

BG, PANEL, INK, ACCENT = '#121724', '#1c2639', '#e4efff', '#89ceff'
MODES = ('RGB332', 'RGB111 · 39 / 40 / 42', 'RGB111 · 39 / 2 / 8', 'RGB331')


def row(parent, bg=BG, **opts):
    frame = tk.Frame(parent, bg=bg)
    frame.pack(**opts)
    return frame


class BoardPages:
    def lang(self, tr, en):
        return tr if self.language_code == 'tr' else en

    def default_board(self):
        self.board = Board(self.display.get())

    def group_title(self, g):
        return {'keys': self.lang('Tuşlar','Buttons'), 'bat': self.lang('Pil · ADC1','Battery · ADC1'),
                'pwm': self.lang('Ses · PWM','Sound · PWM'), 'dht': self.lang('DHT sensörü','DHT sensor'),
                'lcd': 'ILI9488' if self.board.display == 'ili9488' else 'ILI9341'}.get(g, TITLES[g])

    def hardware(self, group=None):
        self.wipe()
        b = self.board
        g = group or b.primary
        self.label(self.lang('Özel donanım','Custom hardware') + '   /   ' + b.display.upper(),
                   18, ACCENT, True).pack(anchor='w',padx=24,pady=(12,4))
        self.label(self.lang('0–50 gir. Gri alanlar devre dışı. USB ve UART pinleri sabittir.',
                             'Enter 0–50. Grey fields are off. USB and UART pins are fixed.'),10).pack(anchor='w',padx=24)
        actions = row(self, side='bottom', fill='x', padx=22, pady=(4,12))
        ttk.Button(actions, text=self.t('back'), command=self.displays).pack(side='left')
        ttk.Button(actions, text=self.lang('Varsayılana dön','Restore defaults'),
                   command=lambda: (b.restore(),self.hardware(g))).pack(side='left',padx=8)
        save = ttk.Button(actions,text=self.lang('Kaydet ve devam et','Save and continue'),command=self.review)
        save.pack(side='right')
        status = self.label('',10)
        status.pack(side='bottom',anchor='w',padx=24,pady=3)
        body = row(self,fill='both',expand=True,padx=22,pady=8)
        nav = row(body,side='left',fill='y',padx=(0,8))
        for key in GROUPS:
            tk.Button(nav,text=self.group_title(key),command=lambda k=key:self.hardware(k),
                      font=('Segoe UI',10),relief='flat',anchor='w',width=16,fg=INK,
                      bg='#215486' if key==g else PANEL,activebackground=ACCENT).pack(fill='both',expand=True,pady=1)
        panel = row(body,PANEL,fill='both',expand=True)
        top = row(panel,PANEL,fill='x',padx=12,pady=8)
        tk.Label(top,text=self.group_title(g),font=('Segoe UI',12,'bold'),bg=PANEL,fg=INK).pack(side='left')
        if g in BITS and g != b.primary:
            on = tk.BooleanVar(value=g in b.enabled)
            def toggle():
                (b.enabled.add if on.get() else b.enabled.discard)(g)
                self.hardware(g)
            tk.Checkbutton(top,variable=on,text=self.lang('Etkin','Enabled'),command=toggle,bg=PANEL,
                           selectcolor=BG,fg=INK,activebackground=PANEL,activeforeground=INK).pack(side='right')
        if g == 'vga':
            modes = ttk.Combobox(panel,state='readonly' if g in b.enabled else 'disabled',values=MODES)
            modes.current(b.mode)
            modes.pack(fill='x',padx=14,pady=(0,5))
            modes.bind('<<ComboboxSelected>>',lambda e:(b.preset(modes.current()),self.hardware(g)))
        grid = row(panel,PANEL,fill='x',padx=10)
        for col in (0,3):
            grid.columnconfigure(col,weight=1)
        def refresh():
            errors,warnings,_ = b.check(self.language_code)
            save.configure(state='disabled' if errors else 'normal')
            status.configure(fg='#ff9e98' if errors else '#a5e5c4',
                             text=errors[0] if errors else self.lang('Çakışma yok. Uyarılar özette gösterilir.',
                                                                    'No conflicts. See warnings in the summary.'))
        validate = (grid.register(numeric),'%P')
        self.pin_fields = {}
        for i,pin in enumerate(GROUPS[g]):
            y, k = divmod(i,2)
            x = k*3
            var = self.pin_fields[pin] = tk.StringVar(value=b.values[pin])
            def changed(*_, p=pin, v=var):
                b.values[p] = v.get()
                refresh()
            var.trace_add('write',changed)
            active = b.active(g,i)
            tk.Label(grid,text=pin,font=('Segoe UI',10),bg=PANEL,fg=INK if active else '#8998ad').grid(row=y,column=x,sticky='w')
            ttk.Entry(grid,textvariable=var,width=4,font=('Consolas',11),justify='center',validate='key',
                      validatecommand=validate,state='normal' if active else 'disabled').grid(row=y,column=x+1,pady=3)
            tk.Label(grid,text=f'({DEFAULT[pin]})',font=('Segoe UI',9),bg=PANEL,fg=ACCENT).grid(row=y,column=x+2,padx=(3,10))
        ttk.Button(panel,text=self.lang('Grubu sıfırla','Reset group'),
                   command=lambda:(b.restore(g),self.hardware(g))).pack(side='bottom',anchor='e',padx=12,pady=7)
        tk.Label(panel,text=self.lang('Parantez içindekiler varsayılan GPIO değerleri.','Default GPIO numbers in parentheses.'),
                 font=('Segoe UI',9),bg=PANEL,fg=ACCENT).pack(anchor='w',padx=12,pady=3)
        refresh()

    def review(self):
        self.wipe()
        b = self.board
        errors,warnings,values = b.check(self.language_code)
        if errors:
            self.hardware()
            return
        self.label(self.lang('Bağlantı özeti','Wiring summary')+'   /   '+b.display.upper(),
                   19,ACCENT,True).pack(anchor='w',padx=24,pady=12)
        self.label(self.lang('★ Değiştirilen pinler. Sonradan değişiklik için Installer ile tekrar kur.',
                             '★ Modified pins. Reinstall with Installer to change the wiring.'),10).pack(anchor='w',padx=24)
        buttons = row(self,side='bottom',fill='x',padx=24,pady=14)
        ttk.Button(buttons,text=self.t('back'),command=self.displays).pack(side='left')
        ttk.Button(buttons,text=self.lang('Düzenle','Edit'),command=self.hardware).pack(side='left',padx=8)
        ttk.Button(buttons,text=self.t('continue'),command=self.ports).pack(side='right')
        area = row(self,fill='both',expand=True,padx=24,pady=10)
        log = tk.Text(area,bg=PANEL,fg=INK,font=('Segoe UI',10),wrap='word',relief='flat',padx=12,pady=8)
        scroll = ttk.Scrollbar(area,command=log.yview)
        log.configure(yscrollcommand=scroll.set)
        scroll.pack(side='right',fill='y')
        log.pack(fill='both',expand=True)
        log.tag_configure('group',foreground=ACCENT,font=('Segoe UI',10,'bold'))
        log.tag_configure('warn',foreground='#ffca80')
        for g,pins in GROUPS.items():
            log.insert('end',self.group_title(g)+'    ','group')
            labels = []
            for pin in pins:
                n = values.pop(0)
                if n>=0:
                    labels.append(('★' if n!=DEFAULT[pin] else '')+f'{pin} {n}')
            if g=='vga' and labels:
                labels.insert(0,MODES[b.mode])
            log.insert('end',('   '.join(labels) or self.lang('Kapalı','Off'))+'\n')
        if warnings:
            log.insert('end','\n'+self.lang('Bağlantı uyarıları','Wiring warnings')+'\n','warn')
            log.insert('end','\n'.join(warnings)+'\n','warn')
        log.insert('end',self.lang('Kurtarma için BOOT basılıyken RESET’e bas, BOOT’u bırak ve varsayılanlarla yeniden kur.',
                                    'To recover, hold BOOT, tap RESET, release BOOT and reinstall defaults.'))
        log.configure(state='disabled')
