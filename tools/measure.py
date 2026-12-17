import subprocess as sp, re, threading, time, struct, csv, statistics as st, sys, uuid
adb=['adb','-d']
def run(*args):
    return sp.check_output(adb+list(args),text=True).strip()
def power():
    return run('shell','dumpsys power | grep mWakefulness=')
def discover():
    print(run('shell','getprop ro.product.model; getprop ro.build.version.release; uname -rm; getprop ro.product.cpu.abi; getenforce'))
    parts=run('shell','getevent -lp').split('add device ')
    pen,=[p for p in parts if '"sec_e-pen"' in p and 'ABS_PRESSURE' in p]
    return re.search('/dev/input/event[0-9]+',pen)[0]
def reader(p,rows):
    while data:=p.stdout.read(16384):
        rows.append((time.perf_counter_ns()/1e6,data))
def parse(rows,text):
    buf=b''
    x=y=None
    for host,data in rows:
        buf+=data
        while True:
            if text:
                if b'\n' not in buf: break
                line,buf=buf.split(b'\n',1)
                stamp,t,c,v=(line.split(b']')[0][1:],*line.split(b']')[1].split())
                k=round(float(stamp)*1e6)
                t,c,v=[int(z,16) for z in (t,c,v)]
            else:
                if len(buf)<24: break
                s,u,t,c,v=struct.unpack_from('<qqHHi',buf)
                if not (0<=u<1000000 and t<=31):raise ValueError('invalid frame')
                buf=buf[24:]
                k=s*1000000+u
            if t==3 and c==0:x=v
            if t==3 and c==1:y=v
            yield k,host,t,c,v,x,y
def stats(a):
    if not a:return '-'
    a=sorted(a)
    return ' '.join(f'{v:.3f}' for v in [st.mean(a),st.pstdev(a),*[a[int((len(a)-1)*q)] for q in (.5,.95,.99,1)]])
def analyze(label,streams):
    base={}
    coords={}
    print('ms mean sd median p95 p99 max')
    with open(label+'.csv','w',newline='') as f:
        w=csv.writer(f)
        w.writerow('backend kernel_us host_ms'.split())
        for name,rows in streams.items():
            print(name,sum(len(b) for _,b in rows),'bytes')
            try: events=list(parse(rows,name=='text'))
            except (AssertionError,ValueError,IndexError):
                print('invalid stream, excluded');continue
            r=[(k,h,x,y) for k,h,t,c,v,x,y in events if t==c==0]
            if len(r)<2:continue
            w.writerows((name,k,h) for k,h,x,y in r)
            if name=='exec':
                print('pressure max',max([0]+[v for _,_,t,c,v,*_ in events if (t,c)==(3,24)]),'keys',set((c,v) for _,_,t,c,v,*_ in events if t==1))
            d=[(b[0]-a[0])/1000 for a,b in zip(r,r[1:])]
            active=[v for v in d if 0<v<25]
            print(len(r),'drops',sum(z[2:4]==(0,3) for z in events),'Hz kernel/host',(len(r)-1)*1000/sum(d),(len(r)-1)*1000/(r[-1][1]-r[0][1]) if r[-1][1]>r[0][1] else '-')
            print('kernel',stats(d),'active',stats(active),'host',stats([b[1]-a[1] for a,b in zip(r,r[1:])]))
            if name=='exec':
                base={k:h for k,h,x,y in r}
                for k,h,x,y in r:coords.setdefault((x,y),[]).append(h)
            else:
                diff=[h-base[k] for k,h,x,y in r if k in base]
                if not diff and name=='text':
                    diff=[h-coords[x,y][0] for k,h,x,y in r if len(coords.get((x,y),[]))==1 and abs(h-coords[x,y][0])<100]
                print('matched vs exec',len(diff),stats(diff))
def main():
    if not 1<=float(sys.argv[2])<=30:raise ValueError('use 1-30 seconds')
    node=discover()
    path='/data/local/tmp/penbench-'+uuid.uuid4().hex
    helper='--helper' in sys.argv
    modes={'exec':['exec-out','cat',node],'shell':['shell','-T','-n','cat',node],'text':['exec-out','getevent','-t',node]}
    jobs=[]
    streams={}
    try:
        if helper:
            run('push','penbench',path)
            run('shell','chmod','700',path)
            modes['helper']=['exec-out',path,node]
        print(power())
        for name,args in modes.items():
            p=sp.Popen(adb+args,stdout=sp.PIPE,bufsize=0)
            streams[name]=[]
            thread=threading.Thread(target=reader,args=(p,streams[name]))
            jobs.append((p,thread))
            thread.start()
        print('READY',flush=True)
        start=time.monotonic()
        while not streams['exec'] and time.monotonic()-start<55 and sys.argv[1]!='off':time.sleep(.05)
        time.sleep(float(sys.argv[2]))
        print(power())
    finally:
        for p,t in jobs:p.kill();p.wait();t.join()
        if helper:run('shell','rm',path)
    analyze(sys.argv[1],streams)
if __name__=='__main__':main()
