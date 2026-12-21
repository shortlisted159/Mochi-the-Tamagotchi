import json, base64, numpy as np, textwrap, sys, os
D=sys.argv[1]; ver=sys.argv[2]; meta=json.load(open(f"{D}/meta.json"))
b=np.arange(256)/255*2-1; tab=np.round(np.sign(b)*((256)**np.abs(b)-1)/255*32767).astype(int)
L=[f"// Mochi's voice lines and little sound effects ({ver}): an expressive baby robot voice. An open neural voice (Kokoro)",
   "// reshaped with the WORLD vocoder: child-sized and rounded, big baby-talk pitch swings, soft glow and gentle bloops.",
   "// 16 kHz, 8-bit mu-law, base64. Generated file: do not edit by hand.","#pragma once","#include <stdint.h>","","enum SoundId : uint8_t {"]
L+=["  SND_"+m["id"]+"," for m in meta]+["  SND_COUNT","};","","struct Clip { const char* d; uint32_t n; };","","static const int16_t ULAW[256] = {"]
L+=["  "+", ".join(str(v) for v in tab[i:i+16])+"," for i in range(0,256,16)]+["};",""]
tot=0
for m in meta:
    raw=open(f"{D}/{m['id']}.ulaw","rb").read(); assert len(raw)==m["n"]; tot+=len(raw)
    L.append(f"// {m['label']}: {m['desc']} ({len(raw)/16000:.2f} s)"); L.append(f"static const char CLIP_{m['id']}[] =")
    L+=[f'  "{c}"' for c in textwrap.wrap(base64.b64encode(raw).decode(),110)]; L[-1]+=";"; L.append("")
L.append("static const Clip CLIPS[SND_COUNT] = {"); L+=[f"  {{CLIP_{m['id']}, {m['n']}}}," for m in meta]+["};",""]
open(sys.argv[3] if len(sys.argv)>3 else os.path.join(os.path.dirname(os.path.abspath(__file__)),"..","firmware","mochi","mochi_voice.h"),"w").write("\n".join(L)); print(len(meta),"sounds,",round(tot/16000,1),"s,",round(tot*4/3/1024),"KB")
