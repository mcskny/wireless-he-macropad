import pcbnew,sys
M,T=pcbnew.FromMM,pcbnew.ToMM
b=pcbnew.LoadBoard(sys.argv[1]); X=68.5
rm=[f for f in b.GetFootprints() if T(f.GetPosition().x)<X or f.GetReference().startswith("MB")]
rm+=[t for t in b.GetTracks() if T(t.GetPosition().x)<X]
rm+=[z for z in b.Zones() if T(z.GetBoundingBox().GetRight())<X+0.2]
rm+=[d for d in b.GetDrawings() if (d.GetLayer()!=pcbnew.Edge_Cuts and T(d.GetBoundingBox().GetRight())<X) or (d.GetLayer()==pcbnew.Edge_Cuts and T(min(d.GetStart().x,d.GetEnd().x))<X+0.2 and T(max(d.GetStart().x,d.GetEnd().x))<X+0.2)]
for i in rm: b.Remove(i)
s=pcbnew.PCB_SHAPE(b); s.SetShape(pcbnew.SHAPE_T_SEGMENT); s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(M(0.05))
s.SetStart(pcbnew.VECTOR2I(M(68.604),M(63.03))); s.SetEnd(pcbnew.VECTOR2I(M(68.604),M(163.03))); b.Add(s)
pcbnew.SaveBoard(sys.argv[1],b)
print("silinen",len(rm),"kalan parca",len(list(b.GetFootprints())))
