import csv, sys
import statistics as st
def stats(a):
    if not a:return '-'
    a=sorted(a)
    return ' '.join(f'{v:.3f}' for v in [st.mean(a),st.pstdev(a),*[a[int((len(a)-1)*q)] for q in (.5,.95,.99,1)]])
with open(sys.argv[1] if len(sys.argv)>1 else 'spen.csv') as f:
    rows=list(csv.DictReader(f))
print('mean sd median p95 p99 max')
for field,scale in [('kernel_us',.001),('arrival_qpc',1000/int(rows[0]['qpc_hz']) if rows else 1)]:
    dt=[(int(b[field])-int(a[field]))*scale for a,b in zip(rows,rows[1:])]
    active=[x for x in dt if 0<x<25]
    print(field,'ms',stats(dt),'active',len(active),stats(active))
for mode in '012':
    values=[float(r['callback_us']) for r in rows if r['mode']==mode]
    if values:print('mode',mode,len(values),'callback us',stats(values))
