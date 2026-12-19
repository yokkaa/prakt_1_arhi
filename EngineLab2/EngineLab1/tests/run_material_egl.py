"""Optional Linux integration runner: python3 run_material_egl.py /absolute/material_gl.so.
Run from EngineLab1 (Assets is the working-directory resource root).
Uses Mesa/EGL surfaceless pbuffer; no window, desktop or screenshots required.
"""
import ctypes as C
import os
import sys
os.environ.setdefault('EGL_PLATFORM', 'surfaceless')
egl=C.CDLL('libEGL.so.1')
P=C.c_void_p
I=C.c_int
U=C.c_uint
def fn(name,restype,args):
    f=getattr(egl,name);f.restype=restype;f.argtypes=args;return f
get_display=fn('eglGetDisplay',P,[P])
initialize=fn('eglInitialize',U,[P,C.POINTER(I),C.POINTER(I)])
choose=fn('eglChooseConfig',U,[P,C.POINTER(I),C.POINTER(P),I,C.POINTER(I)])
bind=fn('eglBindAPI',U,[U])
create_surface=fn('eglCreatePbufferSurface',P,[P,P,C.POINTER(I)])
create_context=fn('eglCreateContext',P,[P,P,P,C.POINTER(I)])
make_current=fn('eglMakeCurrent',U,[P,P,P,P])
display=get_display(None);major=I();minor=I()
assert initialize(display,C.byref(major),C.byref(minor))
attrs=(I*15)(0x3033,1,0x3040,8,0x3024,8,0x3023,8,0x3022,8,0x3021,8,0x3025,24,0x3038)
config=P();count=I();assert choose(display,attrs,C.byref(config),1,C.byref(count)) and count.value
assert bind(0x30A2)
surface=create_surface(display,config,(I*5)(0x3057,64,0x3056,64,0x3038))
context=create_context(display,config,None,(I*7)(0x3098,3,0x30FB,3,0x30FD,1,0x3038))
assert surface and context and make_current(display,surface,surface,context)
lib=C.CDLL(os.path.abspath(sys.argv[1]));lib.RunMaterialRealGL.restype=I
assert lib.RunMaterialRealGL()==0
lib.RunMaterialEditorTests.restype=I
assert lib.RunMaterialEditorTests()==0
if len(sys.argv)>2:
    lib.RunMaterialStability.argtypes=[I];lib.RunMaterialStability.restype=I
    assert lib.RunMaterialStability(int(sys.argv[2]))==0
make_current(display,None,None,None)
fn('eglDestroyContext',U,[P,P])(display,context)
fn('eglDestroySurface',U,[P,P])(display,surface)
fn('eglTerminate',U,[P])(display)
