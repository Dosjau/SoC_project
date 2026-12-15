from pathlib import Path
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.patches import Rectangle, FancyArrowPatch
import numpy as np
import csv, json, statistics, hashlib, re
from matplotlib.colors import LinearSegmentedColormap
root=Path(__file__).resolve().parent
work=root/'regenerated'
work.mkdir(exist_ok=True)
a=root/'01_binding'
b=root/'02_level3'
folders=[a/'D8-baseline',a/'D8-fabric',b/'reference',b/'pair-ii2']
navy='#183550';teal='#00796F';red='#AC3441';gold='#AD631D';gray='#45596C';grid='#D6DEE5';pale='#E8EFF5'
plt.rcParams.update({'font.family':'Arial','font.size':10,'text.color':navy,'xtick.color':gray,'ytick.color':gray,'axes.labelcolor':gray,'axes.edgecolor':grid,'axes.spines.top':False,'axes.spines.right':False})
def save(fig,name):
    fig.savefig(work/(name+'.png'),dpi=320,facecolor='white')
    plt.close(fig)
def canvas(h):
    fig=plt.figure(figsize=(7,h));ax=fig.add_axes([0,0,1,1]);ax.set(xlim=(0,7),ylim=(0,h));ax.axis('off');return fig,ax
def box(ax,x,y,w,h,t,c=navy,fs=10,fill=None):
    ax.add_patch(Rectangle((x,y),w,h,fc=c if not fill else fill,ec='none'))
    ax.text(x+w/2,y+h/2,t,ha='center',va='center',color='white' if not fill else c,fontsize=fs,weight='bold')
def arr(ax,p,q):
    ax.add_patch(FancyArrowPatch(p,q,arrowstyle='-|>',mutation_scale=12,color=gray,lw=1.2))
def txt(ax,x,y,t,c=navy,s=10,w='normal',ha='left'):
    ax.text(x,y,t,color=c,fontsize=s,weight=w,ha=ha,va='center')
data=[]
for folder in folders:
    meta=json.loads((folder/'board/measurement.json').read_text())
    rows=list(csv.DictReader((folder/'board/samples.csv').open()))
    assert len(rows)==320 and meta['timer_hz']==325000000
    ticks=np.array([[int(r[k]) for k in ('start_to_done_ticks','step_ticks')] for r in rows])
    assert np.all(ticks[:,1]*32000<=325000000)
    assert all(r['retained_indices']==r['packed_indices'] and r['retained_indices_high']==r['packed_indices_high'] for r in rows)
    out=[{k:v for k,v in r.items() if not k.endswith('ticks')} for r in rows]
    if data: assert out==prev
    prev=out
    data.append(ticks/325)
    print(folder, np.median(data[-1],axis=0),np.max(data[-1],axis=0),np.mean(data[-1],axis=0),np.mean(np.diff(data[-1],axis=1)))
fig,ax=canvas(1.69)
txt(ax,.04,1.52,'Four physical search lanes',navy,10,'bold')
for i in range(4):
    x=1.17+i*1.04
    txt(ax,x+.47,1.16,'Lane '+str(i+1),gray,9,'bold','center')
    for j in range(2):
        box(ax,x,.52-j*.47,.94,.4,'J'+str(i+1+4*j),[navy,teal][j])
for j in range(2):
    txt(ax,.04,.72-.47*j,'Batch '+str(j+1),[navy,teal][j],10,'bold')
    arr(ax,(5.29,.72-.47*j),(5.63,.72-.47*j))
    box(ax,5.64,.52-.47*j,1.31,.4,'Outputs '+('1–4' if j==0 else '5–8'),[navy,teal][j],9,fill=['#E5ECF3','#DCF2EE'][j])
save(fig,'lanes')
fig,ax=canvas(1.70)
for x,w,t,c in [(.04,1.88,'Wait for idle\nWrite 48 inputs',navy),(1.96,3.54,'START   →   compute   →   DONE',teal),(5.54,1.42,'Read indices\nand costs',navy)]:
    box(ax,x,.59,w,.61,t,c,9.7)
for start,end,y,t in [(.04,6.96,1.37,'Full eight-joint step'),(1.96,5.5,.42,'Kernel interval seen by ARM')]:
    ax.plot([start,end],[y,y],color=gray,lw=1.2,marker='|',ms=8)
    txt(ax,(start+end)/2,y+(.18 if y>1 else -.21),t,navy,10,'bold','center')
save(fig,'measure')
fig,ax=plt.subplots(figsize=(7,2.4));fig.subplots_adjust(left=.195,bottom=.18,right=.97,top=.81)
for i,(vals,cap,c,label) in enumerate([([228,140,68],220,teal,'DSP slices'),([35257,41573,43729],53200,navy,'Slice LUTs')]):
    for j,n in enumerate(vals):
        y=2-j+.18-.36*i
        ax.barh(y,n*100/cap,height=.29,color=red if n>cap else c,label=label if j==1 else None)
        ax.text(n*100/cap+1.6,y,f'{n:,}',va='center',fontsize=9.6,weight='bold',color=red if n>cap else c)
ax.axvline(100,color=red,lw=1.2,ls='--')
ax.set(yticks=[2,1,0],yticklabels=['D8-maxDSP','D8-baseline','D8-fabric'],xticks=[0,25,50,75,100],xticklabels=['0%','25%','50%','75%','100%'],xlim=(0,118))
ax.legend(ncol=2,frameon=False,loc='lower left',bbox_to_anchor=(0,1),borderaxespad=0)
ax.text(100,2.60,'Capacity',ha='center',color=red,fontsize=9)
ax.tick_params(length=0,pad=5);ax.grid(axis='x',color=grid,alpha=.55);ax.set_axisbelow(True)
save(fig,'binding')
fig,ax=canvas(2.07)
for k,(tag,t,c) in enumerate([('Baseline','Floating-point adder',navy),('Fabric','Floating-point adder',teal)]):
    y=1.18-k*.91
    txt(ax,.04,y+.30,tag,c,10,'bold')
    box(ax,1.05,y,2.06,.60,t,c,9.7)
    arr(ax,(3.12,y+.30),(3.54,y+.30))
    box(ax,3.55,y,1.88,.60,['DSP + logic','LUTs + registers'][k],c,9.7,['#E5ECF3','#DCF2EE'][k])
    txt(ax,5.67,y+.43,['140 DSPs','68 DSPs'][k],c,10.5,'bold')
    txt(ax,5.67,y+.16,['38,206 LUTs','41,728 LUTs'][k],gray,9.3)
save(fig,'bindingview')
def traces(n,file):
    fig,ax=plt.subplots(figsize=(7,2.53));fig.subplots_adjust(left=.105,bottom=.20,right=.977,top=.80)
    for i,c,t in [(n,navy,'D8-baseline' if n==0 else 'D8-fabric rerun'),(n+1,teal,'D8-fabric' if n==0 else 'Paired, II = 2')]:
        ax.scatter(range(1,321),data[i][:,1],s=7,color=c,marker='o' if i==n else 'x',alpha=.84,label=t,linewidths=.65)
    ax.axhline(31.25,ls='--',color=red,lw=1.15,label='31.25 µs deadline')
    for i in [64,128,192,256]: ax.axvline(i+.5,color=grid,lw=.8,zorder=-2)
    ax.set(xlim=(0,321),xticks=[1,64,128,192,256,320],ylim=(30.39,31.315) if n==0 else (31.0,31.292),ylabel='Full step (µs)',xlabel='Measured frame')
    ax.tick_params(length=0,pad=4,labelsize=9)
    ax.grid(axis='y',color=grid,alpha=.55);ax.set_axisbelow(True)
    ax.legend(loc='lower left',bbox_to_anchor=(-.05,1.01),ncol=3,frameon=False,fontsize=9.2,handlelength=1.6,columnspacing=1.5,markerscale=1.5)
    print(file,np.min(data[n][:,1]),np.min(data[n+1][:,1]))
    save(fig,file)
traces(0,'first');traces(2,'second')
fig,ax=canvas(2.09)
box(ax,.03,.69,1.35,.72,'Shared state\nafter step 2',navy,9.8)
for i,t in enumerate(['Even ending','Odd ending']):
    y=1.29-i*1.10
    arr(ax,(1.39,1.05),(1.88,y+.29))
    box(ax,1.88,y,1.65,.58,t+'\\n'.replace('\\n','\n')+'predict + score',teal,9.4)
    arr(ax,(3.54,y+.29),(4.05,1.05))
box(ax,4.05,.69,1.22,.72,'Lower cost\nof the pair',navy,9.5)
arr(ax,(5.28,1.05),(5.66,1.05))
box(ax,5.67,.69,1.29,.72,'Update only\nif lower',navy,9.5)
save(fig,'pair')
fig,ax=canvas(2.28)
for t in range(8):
    x=2.04+t*.61
    txt(ax,x+.275,2.09,str(t),gray,9,'normal','center')
    for j in range(3):
        y=1.44-j*.54
        active=j!=2 or t%2==0
        label=[str(t),f'{2*t}, {2*t+1}',f'{t}, {t+1}'][j] if active else '–'
        box(ax,x,y,.56,.45,label,[navy,teal,gold][j],9.2,fill=None if active else '#F0F2F4')
txt(ax,.04,2.09,'Launch cycle',gray,9.3,'bold')
for i,t in enumerate(['Original, II = 1','Paired, II = 1','Paired, II = 2']):
    txt(ax,.04,1.665-i*.54,t,[navy,teal,gold][i],10,'bold')
txt(ax,.04,.12,'Numbers identify candidate sequences. A dash marks a cycle with no new pair.',gray,9.5)
save(fig,'cycles')
fig,ax=plt.subplots(figsize=(7,2.2));fig.subplots_adjust(left=.20,bottom=.21,right=.98,top=.79)
for j,(v,c) in enumerate([(1918,navy),(1972,teal),(1460,red),(1972,gold)]):
    ax.barh(3-j,v,height=.62,color=c)
    ax.text(v+30,3-j,f'{v:,}',va='center',fontsize=10,color=c,weight='bold')
ax.set(yticks=[3,2,1,0],yticklabels=['D8-baseline','D8-fabric','Paired, II = 1','Paired, II = 2'],xlim=(0,2290),xticks=[0,500,1000,1500,2000])
ax.tick_params(length=0,pad=4);ax.grid(axis='x',color=grid,alpha=.55);ax.set_axisbelow(True)
ax.set_title('HLS estimate for one eight-joint call (cycles)',loc='left',fontsize=10.4,weight='bold',color=navy)
save(fig,'hlscycles')
fig,ax=plt.subplots(figsize=(7,2.52));fig.subplots_adjust(left=.208,bottom=.2,right=.917,top=.8)
for j,item in enumerate(data):
    ker,step=item.mean(axis=0)
    ax.barh(3-j,ker,height=.63,color=teal,label='START to DONE' if j==0 else '')
    ax.barh(3-j,step-ker,left=ker,height=.63,color=navy,label='Remaining time' if j==0 else '')
    for x,label in [(ker/2,ker),(ker+(step-ker)/2,step-ker)]:
        ax.text(x,3-j,f'{label:.3f}',color='white',ha='center',va='center',fontsize=9.5,weight='bold')
    ax.text(step+.38,3-j,f'{step:.3f}',va='center',weight='bold',fontsize=9.5)
ax.set(xlim=(0,32),yticks=[3,2,1,0],yticklabels=['Baseline','Fabric','Fabric rerun','Paired, II = 2'],xticks=[0,5,10,15,20,25,30])
ax.axhline(1.5,color=grid,lw=1)
ax.legend(loc='lower left',bbox_to_anchor=(0,1.0),ncol=2,frameon=False,borderaxespad=0,fontsize=9.6)
ax.tick_params(length=0,pad=4);ax.grid(axis='x',color=grid,alpha=.5);ax.set_axisbelow(True)
ax.set_xlabel('Mean duration (µs)',labelpad=2)
save(fig,'overhead')
fig,ax=plt.subplots(figsize=(7,1.86));fig.subplots_adjust(left=.24,bottom=.22,right=.977,top=.83)
for i,(n,capacity,t) in enumerate([(228,220,'D8-maxDSP'),(63880,53200,'Paired, II = 1')]):
    ax.barh(1-i,100,color=navy,height=.62)
    ax.barh(1-i,n*100/capacity-100,left=100,color=red,height=.62)
    ax.text(2.2,1-i,('220 DSPs available' if i==0 else '53,200 LUTs available'),color='white',va='center',weight='bold')
    ax.text(n*100/capacity+1.6,1-i,'+8 DSPs' if i==0 else '+10,680 LUTs',color=red,va='center',weight='bold',fontsize=9.4)
ax.axvline(100,ls='--',color=red,lw=1.1)
ax.set(xlim=(0,154),ylim=(-.58,1.6),yticks=[1,0],yticklabels=['D8-maxDSP','Paired, II = 1'],xticks=[0,50,100,150],xticklabels=['0%','50%','100%','150%'])
ax.set_title('Device capacity exceeded at the Vivado placement check',loc='left',fontsize=10,color=navy,weight='bold')
ax.tick_params(length=0,pad=4)
save(fig,'drc')
