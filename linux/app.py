"""SpenUSB Linux controls. Only the native receiver handles pen reports."""
import hashlib
import json
import math
import os
from pathlib import Path
import queue
import re
import subprocess as sp
import threading
import tkinter as tk
from tkinter import messagebox
import webbrowser

ENGINE = Path(__file__).resolve().with_name("spen-linux")
ISSUES = "https://github.com/Zarkxxs/sPentoWin/issues"
ROOT = Path(os.environ.get("XDG_CONFIG_HOME") or Path.home()/".config")/"SpenUSB"
BASE, CARD, FG, ACCENT = "#10141d", "#20293a", "#e1eaf7", "#65e6c2"


def identity():
    def adb(*args):
        return sp.check_output(["adb", *args], timeout=8, stderr=sp.DEVNULL).decode("ascii","replace").strip()
    serial = adb("-d", "get-serialno")
    if not re.fullmatch(r"[A-Za-z0-9._-]{3,128}",serial) or serial in ("unknown","0123456789ABCDEF"):
        raise ValueError()
    ids = [word[13:] for line in adb("devices","-l").splitlines()
           if line.split()[:2] == [serial,"device"] for word in line.split()
           if re.fullmatch(r"transport_id:[0-9]{1,16}",word)]
    transport, = ids
    return transport, hashlib.sha256(serial.encode()).hexdigest()[:32]


def defaults():
    return {"mode":0,"profiles":[dict(rotation=270, x=0., y=0., w=1., h=1., gamma=1., click=False, lock=False) for _ in range(2)]}


def load(path):
    if not path.exists():
        return defaults()
    data = json.loads(path.read_text())
    assert_valid = data["mode"] in (0,1) and len(data["profiles"])==2
    for q in data["profiles"]:
        assert_valid &= (q["rotation"] in (0,90,180,270) and .1<=q["gamma"]<=5
            and 0<q["w"]<=1 and 0<q["h"]<=1 and 0<=q["x"]<=1.000001-q["w"]
            and 0<=q["y"]<=1.000001-q["h"] and type(q["click"]) is bool and type(q["lock"]) is bool)
    if not assert_valid:
        raise ValueError()
    return data


class App:
    def __init__(self, root):
        self.root=root
        root.title("SpenUSB   /   Linux experimental")
        root.configure(bg=BASE)
        root.resizable(False,False)
        self.settings=defaults()
        self.path=None
        self.proc=None
        self.bus=queue.Queue()
        self.busy=False
        self.measure=tk.BooleanVar()
        self.status=tk.StringVar(value="Disconnected")
        self.model=tk.StringVar(value="Samsung S Pen")
        self.note=tk.StringVar()
        self.report=""
        self.sizes=(146.79,234.87)
        self.relative=False
        self.drag=None
        self.live=False
        self.changed=None
        def label(parent, **kw):
            return tk.Label(parent,bg=parent["bg"],fg=FG,**kw)
        def button(parent,name,fn,primary=False):
            return tk.Button(parent,text=name,command=fn,bg=ACCENT if primary else "#34435c",
                fg=BASE if primary else FG,relief="flat",padx=10,pady=6)
        header=tk.Frame(root,bg=BASE)
        header.pack(fill="x",padx=18,pady=16)
        label(header,text="SpenUSB",font=("Sans",18,"bold")).pack(side="left")
        label(header,textvariable=self.model).pack(side="left",padx=14)
        self.connect=button(header,"Connect",self.start_stop,True)
        self.connect.pack(side="right")
        button(header,"Test USB",lambda:self.detect(False)).pack(side="right",padx=10)
        label(header,textvariable=self.status).pack(side="right")
        body=tk.Frame(root,bg=BASE)
        body.pack(padx=18)
        left=tk.Frame(body,bg=CARD,padx=12,pady=12)
        left.pack(side="left",fill="y")
        label(left,textvariable=self.note).pack(anchor="w")
        self.canvas=tk.Canvas(left,width=480,height=320,bg=BASE,highlightthickness=0)
        self.canvas.pack(pady=10)
        self.canvas.bind("<Button-1>",self.down)
        self.canvas.bind("<B1-Motion>",self.move)
        button(left,"Center",lambda:self.position(.5,.5)).pack(side="left")
        button(left,"Full area",self.full).pack(side="left",padx=8)
        label(left,text="Drag the area or its corner").pack(side="right")
        right=tk.Frame(body,bg=CARD,padx=14,pady=14)
        right.pack(side="left",fill="y",padx=(14,0))
        self.tabs=[button(right,name,lambda i=i:self.switch(i)) for i,name in enumerate(("Gaming","Writing"))]
        for i,b in enumerate(self.tabs):
            b.grid(row=0,column=i,sticky="ew",padx=2)
        self.entries=[]
        self.labels=[]
        for i,name in enumerate(("Width","Height","Center X","Center Y","Gamma")):
            lab=label(right,text=name)
            lab.grid(row=i+1,column=0,pady=10,sticky="w")
            self.labels.append(lab)
            e=tk.Entry(right,width=12,justify="center")
            e.grid(row=i+1,column=1)
            e.bind("<KeyRelease>",lambda ev,i=i:setattr(self,"changed",i))
            e.bind("<Return>",lambda ev:self.read())
            self.entries.append(e)
        self.rotate=button(right,"Rotate",self.turn)
        self.rotate.grid(row=6,column=0,sticky="ew")
        self.lock=button(right,"Lock ratio",self.ratio)
        self.lock.grid(row=6,column=1,sticky="ew")
        self.click=button(right,"Tip click off",self.tip)
        self.click.grid(row=7,column=0,columnspan=2,sticky="ew",pady=8)
        button(right,"Save and apply",self.save,True).grid(row=8,column=0,columnspan=2,sticky="ew")
        display=tk.Frame(root,bg=BASE)
        display.pack(fill="x",padx=18,pady=(10,0))
        self.outline=tk.BooleanVar()
        label(display,text="Tablet display").pack(side="left",padx=6)
        for name,flag in (("Off",False),("Active outline",True)):
            tk.Radiobutton(display,text=name,variable=self.outline,value=flag,command=self.display_update,
                bg=BASE,fg=FG,selectcolor=CARD,activebackground=CARD,activeforeground=FG).pack(side="left")
        mirror=button(display,"Mirror (coming later)",None)
        mirror.configure(state="disabled")
        mirror.pack(side="left",padx=8)
        label(display,text="Tap with a finger for fullscreen").pack(side="right")
        footer=tk.Frame(root,bg=BASE)
        footer.pack(fill="x",padx=18,pady=14)
        self.only=tk.Checkbutton(footer,text="Measure only",variable=self.measure,bg=BASE,fg=FG,selectcolor=CARD)
        self.only.pack(side="left")
        label(footer,text="Esc stops while focused   /   Ctrl+M switches").pack(side="left",padx=12)
        button(footer,"Share report",self.share).pack(side="right")
        root.bind("<Escape>",lambda e:self.stop())
        root.bind("<Control-m>",lambda e:self.switch(1-self.settings["mode"]))
        root.protocol("WM_DELETE_WINDOW",self.close)
        self.render()
        root.after(60,self.pump)
        self.detect(False)

    @property
    def q(self):
        return self.settings["profiles"][self.settings["mode"]]

    def dimensions(self):
        return self.sizes[::-1] if self.q["rotation"]%180 else self.sizes

    def units(self):
        return (100,100) if self.relative else self.dimensions()

    def render(self):
        q=self.q
        m=self.settings["mode"]
        for i,b in enumerate(self.tabs):
            b.config(bg=ACCENT if i==m else "#34435c",fg=BASE if i==m else FG)
        a,b=self.dimensions()
        scale=min(454/a,294/b)
        w,h=a*scale,b*scale
        x,y=(480-w)/2,(320-h)/2
        self.rect=x,y,w,h
        c=self.canvas
        c.delete("all")
        c.create_rectangle(x,y,x+w,y+h,outline="#8a9bb2",width=2)
        l,t=x+q["x"]*w,y+q["y"]*h
        r,d=l+w*q["w"],t+h*q["h"]
        self.handle=r,d
        c.create_rectangle(l,t,r,d,outline=ACCENT,fill="#194246",width=2)
        c.create_rectangle(r-6,d-6,r+6,d+6,fill=ACCENT)
        c.create_text((l+r)/2,(t+d)/2,text="+",fill=ACCENT)
        u,v=self.units()
        self.note.set("Active area   /   "+("percent" if self.relative else f"{a:.2f} x {b:.2f} mm estimated"))
        values=[q["w"]*u,q["h"]*v,(q["x"]+q["w"]/2)*u,(q["y"]+q["h"]/2)*v,q["gamma"]]
        for e,val in zip(self.entries,values):
            e.config(state="normal")
            e.delete(0,"end")
            e.insert(0,f"{val:.3f}")
        if not m:self.entries[-1].config(state="disabled")
        orientation="Landscape" if q["rotation"]%180 else "Portrait"
        self.rotate.config(text=f'{orientation} {q["rotation"]} deg  >')
        self.lock.config(text="Locked" if q["lock"] else "Lock ratio")
        self.click.config(text="Pen contact" if m else "Tip click on" if q["click"] else "Tip click off",state="disabled" if m else "normal")
        self.changed=None

    def position(self,x,y):
        q=self.q
        q["x"]=min(1-q["w"],max(0,x-q["w"]/2))
        q["y"]=min(1-q["h"],max(0,y-q["h"]/2))
        self.render()

    def fit(self,w,h,vertical=False):
        q=self.q
        if q["lock"]:
            a,b=self.dimensions()
            r=self.root.winfo_screenwidth()/self.root.winfo_screenheight()*b/a
            w=min(1,r,h*r if vertical else w)
            h=min(1,w/r)
        q.update(w=w,h=h)

    def read(self):
        try:
            w,h,x,y,g=[float(e.get()) for e in self.entries]
            u,v=self.units()
            if not (0<w<=u+.001 and 0<h<=v+.001 and 0<=x<=u and 0<=y<=v and .1<=g<=5):
                raise ValueError()
            self.fit(min(w/u,1),min(h/v,1),self.changed==1)
            self.q["gamma"]=g
            self.position(x/u,y/v)
            return True
        except ValueError:
            self.status.set("Check area or gamma")
            return False

    def tip(self):
        if self.read():
            self.q["click"]=not self.q["click"]
            self.render()

    def full(self):
        self.fit(1,1)
        self.position(.5,.5)

    def turn(self):
        if self.read():
            q=self.q
            a,b=self.dimensions()
            cx,cy=q["x"]+q["w"]/2,q["y"]+q["h"]/2
            q["rotation"]=(q["rotation"]+90)%360
            if q["w"]==1 and q["h"]==1:self.full()
            else:
                self.fit(min(1,q["w"]*a/b),min(1,q["h"]*b/a))
                self.position(cx,cy)

    def ratio(self):
        self.q["lock"]=not self.q["lock"]
        if not self.read():self.q["lock"]=not self.q["lock"]

    def down(self,e):
        self.drag=(abs(e.x-self.handle[0])<10 and abs(e.y-self.handle[1])<10,e.x,e.y,self.q.copy())

    def move(self,e):
        if not self.drag:return
        resize,x,y,q=self.drag
        dx=(e.x-x)/self.rect[2]
        dy=(e.y-y)/self.rect[3]
        if resize:
            self.fit(min(1-q["x"],max(.02,q["w"]+dx)),min(1-q["y"],max(.02,q["h"]+dy)))
            self.position(q["x"]+self.q["w"]/2,q["y"]+self.q["h"]/2)
        else:self.position(q["x"]+q["w"]/2+dx,q["y"]+q["h"]/2+dy)

    def save(self,mode=None):
        if not self.path:
            self.status.set("Test USB first")
            return False
        if not self.read():return False
        if mode is not None:self.settings["mode"]=mode
        try:
            self.path.parent.mkdir(parents=True,exist_ok=True,mode=0o700)
            tmp=self.path.with_suffix(".tmp")
            tmp.write_text(json.dumps(self.settings))
            tmp.replace(self.path)
            self.render()
            if self.live:self.send()
            self.status.set("Connected" if self.live else "Saved")
            return True
        except OSError:
            self.status.set("Save or connection failed")
            return False

    def switch(self,i):
        self.save(i)

    def display_update(self):
        if self.live:self.save()

    def send(self):
        q=self.q
        mode=2 if self.measure.get() else self.settings["mode"]
        print(mode,q["rotation"],q["x"],q["y"],q["w"],q["h"],q["gamma"],int(q["click"]),int(self.outline.get()),self.settings["mode"],file=self.proc.stdin,flush=True)

    def detect(self,connect):
        if self.busy or self.proc:return
        if self.path and not self.save():return
        self.status.set("Checking USB")
        self.busy=True
        self.report=""
        self.only.config(state="disabled")
        def reader():
            proc=None
            try:
                transport,key=identity()
                proc=sp.Popen([str(ENGINE),transport],stdin=sp.PIPE,stdout=sp.PIPE,stderr=sp.DEVNULL,text=True)
                self.bus.put(("proc",proc))
                for line in proc.stdout:
                    self.bus.put(("line",line.strip(),key,connect))
                proc.wait()
            except Exception:
                self.bus.put(("error",))
            finally:
                self.bus.put(("done",))
        threading.Thread(target=reader,daemon=True).start()

    def pump(self):
        while not self.bus.empty():
            item=self.bus.get()
            if item[0]=="proc":self.proc=item[1]
            elif item[0]=="error":
                self.report="SpenUSB experimental v2\nResult: usb-unavailable\n"
                self.status.set("Check ADB and USB")
            elif item[0]=="done":
                self.proc=None
                self.busy=self.live=False
                self.only.config(state="normal")
                self.connect.config(text="Connect")
                if "profile-error" in self.report:self.status.set("Check /dev/uinput access")
                elif "stream-ended" in self.report or "session-error" in self.report:self.status.set("Stream ended")
                elif "probe-ok" not in self.report and "Result: stream\n" not in self.report:self.status.set("Check USB / report")
            else:
                _,line,key,connect=item
                if line.startswith("CAP "):
                    _,model,a,b,src=line.split()
                    self.model.set(model)
                    self.sizes=float(a),float(b)
                    self.relative=src=="0"
                    self.path=ROOT/key/"profiles.json"
                    try:self.settings=load(self.path)
                    except Exception:
                        self.path=None
                        self.status.set("Invalid profiles")
                    self.render()
                elif line=="READY":
                    if connect and self.path:
                        try:self.send()
                        except OSError:self.status.set("Disconnected")
                    else:
                        self.proc.stdin.close()
                        if self.path:self.status.set("Tablet detected")
                elif line=="CONNECTED":
                    self.live=True
                    self.status.set("Measuring" if self.measure.get() else "Connected")
                    self.connect.config(text="Disconnect")
                elif line.startswith("SpenUSB "):self.report=line+"\n"
                elif self.report:self.report+=line+"\n"
        self.root.after(75,self.pump)

    def start_stop(self):
        if self.proc:self.stop()
        else:self.detect(True)

    def stop(self):
        if self.proc:
            try:self.proc.stdin.close()
            except OSError:pass
            self.live=False
            self.status.set("Disconnected")

    def close(self):
        self.stop()
        self.root.destroy()

    def share(self):
        if self.busy or not self.report:
            self.status.set("Stop or run Test USB first")
            return
        if messagebox.askokcancel("Review compatibility report",self.report+
            "\nCopy and open github.com/Zarkxxs/sPentoWin/issues?\nIssues may be public. Paste only this report."):
            self.root.clipboard_clear()
            self.root.clipboard_append(self.report)
            webbrowser.open(ISSUES)

if __name__=="__main__":
    root=tk.Tk()
    App(root)
    root.mainloop()
