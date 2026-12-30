#!/usr/bin/python3
"""Parked footprints for hand placement. Regenerate after schematic generation only."""
import pcbnew,json,os
base=os.path.abspath(os.path.join(os.path.dirname(__file__),'../kicad'))
e=json.load(open(base+'/.sema_esleme.json'))
b=pcbnew.BOARD(); b.SetCopperLayerCount(2)
V=lambda x,y: pcbnew.VECTOR2I(pcbnew.FromMM(x),pcbnew.FromMM(y))
nets={}
def net(name):
 name=name if name in ('GND','+3V3') or name.startswith('unconnected-') else '/'+name
 if name not in nets:
  nets[name]=pcbnew.NETINFO_ITEM(b,name);b.Add(nets[name])
 return nets[name]
for i,(ref,d) in enumerate(e['parcalar'].items()):
 lib,name=d['fp'].split(':')
 directory=base+'/Tubitak.pretty' if lib=='Tubitak' else '/usr/share/kicad/footprints/'+lib+'.pretty'
 f=pcbnew.FootprintLoad(directory,name)
 if not f: raise RuntimeError(ref+' '+d['fp'])
 f.SetFPID(pcbnew.LIB_ID(lib,name));b.Add(f); f.SetReference(ref);f.SetValue(d['deger']); f.SetPath(pcbnew.KIID_PATH('/'+d['uuid']))
 f.SetPosition(V(20+(i%10)*18,20+(i//10)*18))
 f.SetField('LCSC', '')
 if ref.startswith('SW'): f.SetExcludedFromBOM(False)
 if d['dnp']: f.SetDNP(True)
 for p in f.Pads():
  n=p.GetNumber()
  if n in d['netler'] and d['netler'][n] is not None: p.SetNet(net(d['netler'][n]))
  elif ref=='U1' and n=='14': p.SetNet(net('unconnected-(U1-5V-Pad14)'))
edge=pcbnew.PCB_SHAPE(b,pcbnew.SHAPE_T_RECTANGLE); edge.SetLayer(pcbnew.Edge_Cuts); edge.SetWidth(pcbnew.FromMM(0.1)); edge.SetStart(V(0,0)); edge.SetEnd(V(205,265)); b.Add(edge)
pcbnew.SaveBoard(base+'/deney4x4.kicad_pcb',b)
print('parked',len(b.GetFootprints()),'footprints; provisional outline; no routing')
