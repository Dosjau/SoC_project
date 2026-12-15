import tempfile
from pathlib import Path
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.colors import LinearSegmentedColormap
from collections import Counter
import numpy as np
import re,sys
D=Path(__file__).resolve().parent/'regenerated'
D.mkdir(exist_ok=True)
scratch=D.parent/'03_map_rebuild'
sites={'regs':np.full((150,114),np.nan),'dsps':np.full((60,5),np.nan)}
for line in (scratch/'available.tsv').read_text().splitlines():
    x,y=map(int,re.search(r'_X(\d+)Y(\d+)',line).groups())
    sites['regs' if line.startswith('SLICE') else 'dsps'][y,x]=0
names=['D8-baseline','D8-fabric']
teal='#00796F';navy='#183550';gray='#45596C';gold='#AD631D'
def get(name):
    folder=scratch/name[3:]
    pts={'regs':Counter(),'dsps':Counter()}
    for line in (folder/'locations.tsv').open():
        v=line.rstrip('\r\n').split('\t')
        if not v[0].startswith(('FD','DSP')):continue
        pos=re.search(r'_X(\d+)Y(\d+)',v[1])
        if not pos:raise ValueError(v)
        xy=tuple(map(int,pos.groups()))
        pts['regs' if v[0].startswith('FD') else 'dsps'][xy]+=1
    print(name, [(t,sum(k.values()),max(x for x,y in k),max(y for x,y in k),max(k.values())) for t,k in pts.items()])
    return pts
data=[get(n) for n in names]
fig=plt.figure(figsize=(7,4.27))
plt.rcParams.update({'font.family':'Arial','font.size':9,'text.color':navy,'xtick.color':gray,'ytick.color':gray})
cm=LinearSegmentedColormap.from_list('d8',['#F1F4F7','#C2E2E0','#55B6AC','#08766E','#132E4A'])
for j,d in enumerate(data):
    off=.06+j*.501
    f=fig.add_axes([off,.198,.308,.633]);g=fig.add_axes([off+.335,.198,.079,.633])
    grid=sites['regs'].copy()
    for (x,y),v in d['regs'].items():
        assert grid[y,x]==0 and 1<=v<=8
        grid[y,x]=v
    print('slices with FF',len(d['regs']),'full FF sites',int((grid==8).sum()))
    # Plot each actual slice coordinate with a common 0–8 flip-flop scale.
    im=f.imshow(grid,origin='lower',cmap=cm,vmin=0,vmax=8,interpolation='nearest',aspect='auto')
    f.set(xticks=[0,55,110],yticks=[0,49,99,149])
    f.set_xlim(-.5,113.5)
    f.tick_params(length=2.2,pad=2,labelsize=8);g.tick_params(length=0)
    for ax in [f,g]:
        for sp in ax.spines.values():sp.set_color('#CAD5DB')
    fig.text(off+.20,.961,names[j],weight='bold',ha='center',fontsize=12)
    f.set_title(f"{sum(d['regs'].values()):,} flip-flops",fontsize=9.6,color=teal,weight='bold',pad=5)
    g.set_title(f"{sum(d['dsps'].values())} DSPs",fontsize=9.6,color=gold,weight='bold',pad=5)
    dsps=sites['dsps'].copy()
    for (x,y),v in d['dsps'].items():
        assert dsps[y,x]==0 and v==1
        dsps[y,x]=v
    nx,ny=5,60
    print(nx,ny)
    g.pcolormesh(dsps[:ny,:nx],cmap=LinearSegmentedColormap.from_list('occ',['#EFF2F4','#B1631D']),edgecolors='white',linewidth=.25,vmin=0,vmax=1)
    g.set(xticks=[],yticks=[])
cbar=fig.colorbar(im,cax=fig.add_axes([.25,.04,.32,.034]),orientation='horizontal',ticks=[0,2,4,6,8])
cbar.ax.tick_params(length=0,pad=1,labelsize=8)
cbar.outline.set_visible(False)
fig.text(.013,.054,'Flip-flops per slice',va='center',fontsize=9.1,weight='bold')
fig.text(.625,.054,'■',color=gold,va='center',fontsize=13);fig.text(.657,.054,'Occupied DSP site',va='center',fontsize=9.1,weight='bold')
fig.savefig(D/'placement.png',dpi=420)
(D/'mapcaption.txt').write_text('Vivado cell locations. Color shows flip-flops per SLICE site (X, Y). The narrow grids show DSP locations on a separate scale. White gaps have no sites of that type.',encoding='utf-8')
