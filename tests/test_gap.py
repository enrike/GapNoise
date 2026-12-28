"""LV2 integration + original Lua comparison using a minimal mono Ardour API stub.
Requires Python 3, NumPy, liblua5.4.so.0; no Ardour installation.
"""
import ctypes as C, pathlib as P, tempfile, time, sys, json
import numpy as np
tests=P.Path(__file__).resolve().parent
root=tests.parent
lua=C.CDLL("liblua5.4.so.0"); lua.luaL_newstate.restype=C.c_void_p
lua.luaL_openlibs.argtypes=[C.c_void_p];lua.luaL_loadstring.argtypes=[C.c_void_p,C.c_char_p]
lua.lua_pcallk.argtypes=[C.c_void_p,C.c_int,C.c_int,C.c_int,C.c_longlong,C.c_void_p]
lua.lua_tolstring.argtypes=[C.c_void_p,C.c_int,C.c_void_p];lua.lua_tolstring.restype=C.c_char_p
lua.lua_close.argtypes=[C.c_void_p]
V=C.c_void_p; U=C.c_uint32; F=C.c_float; PFloat=C.POINTER(F)
class Feature(C.Structure): _fields_=[("uri",C.c_char_p),("data",V)]
class Opt(C.Structure): _fields_=[("context",U),("subject",U),("key",U),("size",U),("type",U),("value",V)]
MapFn=C.CFUNCTYPE(U,V,C.c_char_p)
class Map(C.Structure): _fields_=[("handle",V),("map",MapFn)]
class Descriptor(C.Structure): pass
Descriptor._fields_=[("uri",C.c_char_p),("instantiate",C.CFUNCTYPE(V,C.POINTER(Descriptor),C.c_double,C.c_char_p,C.POINTER(C.POINTER(Feature)))),
    ("connect",C.CFUNCTYPE(None,V,U,V)),("activate",C.CFUNCTYPE(None,V)),("run",C.CFUNCTYPE(None,V,U)),
    ("deactivate",C.CFUNCTYPE(None,V)),("cleanup",C.CFUNCTYPE(None,V)),("extension",C.CFUNCTYPE(V,C.c_char_p))]
bundle=root/'bin/GapNoise.lv2'
lib=C.CDLL(str(bundle/'GapNoise.so'));lib.lv2_descriptor.argtypes=[U];lib.lv2_descriptor.restype=C.POINTER(Descriptor)
desc=lib.lv2_descriptor(0);assert desc.contents.uri==b"https://www.ixi-audio.net/plugins/gap-noise"
names={}
@MapFn
def mapping(h,key):
    if key not in names:names[key]=len(names)+1
    return names[key]
urid=Map(None,mapping);bs=C.c_int(512)
options=(Opt*2)(Opt(0,0,mapping(None,b"http://lv2plug.in/ns/ext/buf-size#nominalBlockLength"),4,mapping(None,b"http://lv2plug.in/ns/ext/atom#Int"),C.cast(C.pointer(bs),V)),Opt())
features=[Feature(b"http://lv2plug.in/ns/ext/options#options",C.cast(options,V)),Feature(b"http://lv2plug.in/ns/ext/urid#map",C.cast(C.pointer(urid),V))]
featurelist=(C.POINTER(Feature)*3)(*(C.pointer(f) for f in features),None)
defaults=np.array([-12,3,36,5,0,2000,1,0,24,0,120,7000,0,6,100,0,-1],dtype=np.float32)
presets=[np.array([-23.907,4.654,32.289,0.97,0.026,77.4,0.981,0,36.289,0,80.2,7000,0,12.68,98.97,0,-1],dtype=np.float32),
 np.array([-10.557,2.664,33.835,0.5,0.077,65.8,1.006,38.14,32.454,0,56.1,7000,23.71,17.381,100,3.34,-1],dtype=np.float32)]
def cpp_render(x,ctrl,sr,block,repeat=1,inplace=False):
    z=np.empty_like(x); times=[]
    controls=(F*20)(*ctrl,-120,0,0)
    d=desc.contents; inst=d.instantiate(desc,sr,str(bundle).encode(),featurelist)
    assert inst
    for i in range(20):d.connect(inst,i+2,C.cast(C.byref(controls,4*i),V))
    a=np.empty(block,dtype=np.float32);b=a if inplace else np.empty_like(a)
    d.connect(inst,0,a.ctypes.data);d.connect(inst,1,b.ctypes.data)
    for rep in range(repeat):
        d.activate(inst); elapsed=0.0
        for pos in range(0,len(x),block):
            n=min(block,len(x)-pos);a[:n]=x[pos:pos+n]
            start=time.process_time();d.run(inst,n);elapsed+=time.process_time()-start
            z[pos:pos+n]=b[:n]
        d.deactivate(inst);times.append(elapsed)
    d.cleanup(inst)
    return z,float(np.median(times)),list(controls[17:])
def lua_render(x,ctrl,sr,block,repeat=1):
    with tempfile.TemporaryDirectory() as tmp:
        tmp=P.Path(tmp); (tmp/'input.bin').write_bytes(x.astype('<f4').tobytes());(tmp/'params.bin').write_bytes(ctrl.astype('<f4').tobytes())
        # Actual original DSP; the arrays are Lua tables rather than Ardour userdata.
        code=f"""
ardour=function(_) end
local c={{}}; local f=assert(io.open({json.dumps(str(tmp/'params.bin'))},'rb'))
local raw=f:read('*a'); f:close()
for i=1,17 do c[i]=string.unpack('<f',raw,4*i-3) end
CtrlPorts={{array=function() return c end}}
dofile({json.dumps(str(tests/'reference/gap_noise.lua'))})
f=assert(io.open({json.dumps(str(tmp/'input.bin'))},'rb'));raw=f:read('*a');f:close()
local N=#raw//4; local blocks={{}};local output={{}}; local buffer={{}}
for pos=1,N,{block} do
  local t={{}}; local n=math.min({block},N-pos+1)
  for i=1,n do t[i]=string.unpack('<f',raw,4*(pos+i-2)+1) end
  blocks[#blocks+1]=t
end
local arr={{}}; buffer.array=function() return arr end;local bus={{buffer}}
local times={{}}
for r=1,{repeat} do
  dsp_init({sr}); local elapsed=0
  for _,t in ipairs(blocks) do
    for i=1,#t do arr[i]=t[i] end
    local start=os.clock();dsp_run(bus,bus,#t);elapsed=elapsed+os.clock()-start
    if r=={repeat} then for i=1,#t do output[#output+1]=string.pack('<f',arr[i]) end end
  end
  times[#times+1]=elapsed
end
f=assert(io.open({json.dumps(str(tmp/'output.bin'))},'wb'));f:write(table.concat(output));f:close()
f=assert(io.open({json.dumps(str(tmp/'times.txt'))},'w'));for _,t in ipairs(times) do f:write(t,'\\n') end;f:close()
"""
        L=lua.luaL_newstate();lua.luaL_openlibs(L)
        try:
            rc=lua.luaL_loadstring(L,code.encode())
            if rc==0:rc=lua.lua_pcallk(L,0,0,0,0,None)
            if rc:raise RuntimeError(lua.lua_tolstring(L,-1,None).decode())
        finally:lua.lua_close(L)
        y=np.frombuffer((tmp/'output.bin').read_bytes(),dtype='<f4').copy()
        return y,float(np.median([float(x) for x in (tmp/'times.txt').read_text().splitlines()]))
def signal(sr,seconds=2):
    t=np.arange(int(sr*seconds))/sr; rng=np.random.default_rng(42)
    x=(0.6*np.sin(2*np.pi*173*t)+0.15*np.sin(2*np.pi*519*t))*np.exp(-5*(t%0.75))+0.0007*rng.standard_normal(len(t))
    x[(t>1.3)&(t<1.6)]=0
    return x.astype(np.float32)
for sr in (44100,48000,96000):
    x=signal(sr); block={44100:64,48000:128,96000:511}[sr]
    for mode in range(5):
        c=presets[mode%2].copy();c[9]=mode
        a,_,m=cpp_render(x,c,sr,block);b,_=lua_render(x,c,sr,block)
        diff=(a-b).astype(np.float64);peak=np.max(np.abs(diff)); rms=np.sqrt(np.mean(diff**2))
        assert np.all(np.isfinite(a)) and np.max(np.abs(a))<=10**(c[-1]/20)+1e-6
        # The comparison uses the original exact float controls; tolerate normal rounding.
        assert peak<2e-5,(sr,mode,peak,rms)
        q,_,_=cpp_render(x,c,sr,block,inplace=True)
        assert np.array_equal(a,q)
        print(f'{sr:5} Hz | {block:3} frames | mode {mode} | peak error {peak:.3g} | RMS error {rms:.3g}')
# Check the host-block split invariance (control rate tracks samples across calls).
x=signal(48000)
a,_,_=cpp_render(x,defaults,48000,64);b,_,_=cpp_render(x,defaults,48000,511)
assert np.max(np.abs(a-b))<1e-7
print('Block size and in-place processing: PASS')
# No musical material: diagnostic decays and seeded noise only.
print('Timing: CPU seconds per second of audio; process calls only, including ctypes overhead for LV2 and Lua table access for Lua.')
for mode in range(5):
    ctrl=presets[0].copy();ctrl[9]=mode
    a,tc,_=cpp_render(x,ctrl,48000,128,repeat=5);b,tl=lua_render(x,ctrl,48000,128,repeat=5)
    print(f'Mode {mode}: Lua {100*tl/2:.2f}% | LV2 {100*tc/2:.2f}% | speedup {tl/tc:.1f}x')
