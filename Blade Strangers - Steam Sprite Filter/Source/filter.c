// Blade Strangers sprite filter. Loaded by the game as winmm.dll.
// Each fighter pose is colored at its native size, antialiased with SMAA, then
// scaled and sharpened with FSR 1 in the game's own draw.
#include <windows.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "AreaTex.h"
#include "SearchTex.h"
#include "shaders.h"
#include "proxy.h"

static char gameDir[MAX_PATH],ini[MAX_PATH];
static FILE *logfile;
#define LOG(...) do{if(logfile){fprintf(logfile,__VA_ARGS__);fflush(logfile);}}while(0)

// Replaces one import of the game in memory. The file on disk is never changed.
static void *hook(const char *dll,const char *name,void *to){
 unsigned char *base=(unsigned char*)GetModuleHandleA(NULL);
 IMAGE_NT_HEADERS *pe=(IMAGE_NT_HEADERS*)(base+((IMAGE_DOS_HEADER*)base)->e_lfanew);
 IMAGE_DATA_DIRECTORY dir=pe->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
 if(!dir.VirtualAddress)return NULL;
 for(IMAGE_IMPORT_DESCRIPTOR *d=(void*)(base+dir.VirtualAddress);d->Name;d++){
  if(_stricmp((char*)base+d->Name,dll)||!d->OriginalFirstThunk)continue;
  IMAGE_THUNK_DATA *n=(void*)(base+d->OriginalFirstThunk),*a=(void*)(base+d->FirstThunk);
  for(;n->u1.AddressOfData;n++,a++){
   if(IMAGE_SNAP_BY_ORDINAL(n->u1.Ordinal)||strcmp((char*)((IMAGE_IMPORT_BY_NAME*)(base+n->u1.AddressOfData))->Name,name))continue;
   DWORD p;void **slot=(void**)&a->u1.Function,*old=*slot;
   if(!VirtualProtect(slot,4,PAGE_READWRITE,&p))return NULL;
   *slot=to;VirtualProtect(slot,4,p,&p);return old;
  }
 }
 return NULL;
}

static int get(GLenum k){int v=0;glGetIntegerv(k,&v);return v;}
static int tex(GLenum k){int v=0;glGetTexLevelParameteriv(GL_TEXTURE_2D,0,k,&v);return v;}
static void (APIENTRY *draw)(GLenum,int,GLenum,const void*);
static BOOL (WINAPI *swap)(HDC);
static HWND (WINAPI *createWindow)(DWORD,LPCWSTR,LPCWSTR,DWORD,int,int,int,int,HWND,HMENU,HINSTANCE,LPVOID);
static int frame;

#define FUNCS(X) X(GetAttribLocation,GETATTRIBLOCATION) X(GetVertexAttribiv,GETVERTEXATTRIBIV) X(GetVertexAttribPointerv,GETVERTEXATTRIBPOINTERV) X(GetBufferSubData,GETBUFFERSUBDATA) X(BindBuffer,BINDBUFFER) X(GetUniformfv,GETUNIFORMFV) X(GetUniformiv,GETUNIFORMIV) X(UniformMatrix4fv,UNIFORMMATRIX4FV) X(Uniform4f,UNIFORM4F) X(CreateShader,CREATESHADER) X(ShaderSource,SHADERSOURCE) X(CompileShader,COMPILESHADER) X(GetShaderiv,GETSHADERIV) X(GetShaderInfoLog,GETSHADERINFOLOG) X(CreateProgram,CREATEPROGRAM) X(AttachShader,ATTACHSHADER) X(LinkProgram,LINKPROGRAM) X(GetProgramiv,GETPROGRAMIV) X(GetProgramInfoLog,GETPROGRAMINFOLOG) X(UseProgram,USEPROGRAM) X(GetUniformLocation,GETUNIFORMLOCATION) X(Uniform1i,UNIFORM1I) X(ActiveTexture,ACTIVETEXTURE) X(GenFramebuffers,GENFRAMEBUFFERS) X(BindFramebuffer,BINDFRAMEBUFFER) X(FramebufferTexture2D,FRAMEBUFFERTEXTURE2D) X(CheckFramebufferStatus,CHECKFRAMEBUFFERSTATUS) X(DeleteShader,DELETESHADER)
#define DECL(n,t) static PFNGL##t##PROC n;
FUNCS(DECL)

enum {COLORED,SMOOTH,EDGE,WEIGHT,AREATEX,SEARCHTEX,TEXTURES};
enum {EDGES,WEIGHTS,BLEND,NATIVEPASS,FSRPASS,PASSES};
static GLuint t[TEXTURES],p[PASSES],fb;
static HGLRC context;
static int ready,ow,oh,groups,draws,miss;

static GLuint compile(GLenum kind,const char *a,const char *b,const char *c){
 const char *v[]={a,b,c};GLuint sh=CreateShader(kind);ShaderSource(sh,3,v,NULL);CompileShader(sh);
 int ok;GetShaderiv(sh,GL_COMPILE_STATUS,&ok);
 if(!ok){char err[2048]={0};GetShaderInfoLog(sh,2047,NULL,err);LOG("shader error: %s\n",err);return 0;}
 return sh;
}
static GLuint link(GLuint vs,GLuint fs){
 if(!vs||!fs)return 0;
 GLuint o=CreateProgram();AttachShader(o,vs);AttachShader(o,fs);LinkProgram(o);DeleteShader(fs);
 int ok;GetProgramiv(o,GL_LINK_STATUS,&ok);
 if(!ok){char err[1024]={0};GetProgramInfoLog(o,1023,NULL,err);LOG("link error: %s\n",err);return 0;}
 return o;
}
static void alloc(int slot,int w,int h,int fmt,const void *data){
 glBindTexture(GL_TEXTURE_2D,t[slot]);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
 glTexImage2D(GL_TEXTURE_2D,0,fmt,w,h,0,fmt==GL_RG8?GL_RG:fmt==GL_R8?GL_RED:GL_RGBA,GL_UNSIGNED_BYTE,data);
}
static void target(int slot){
 BindFramebuffer(GL_DRAW_FRAMEBUFFER,fb);
 FramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,t[slot],0);
}
static int init(void){
 const char *version="#version 330 compatibility\n";
 const char *head="#version 330 compatibility\nin vec2 uv;out vec4 color;uniform sampler2D A,B,C;\n"
 "#define SMAA_GLSL_3 1\n#define SMAA_PRESET_ULTRA 1\nuniform vec4 metrics;\n#define SMAA_RT_METRICS metrics\n";
 const char *end[]={
 "void main(){vec4 o[3];SMAAEdgeDetectionVS(uv,o);color=vec4(SMAAColorEdgeDetectionPS(uv,o,A),0,1);}",
 "void main(){vec4 o[3];vec2 pix;SMAABlendingWeightCalculationVS(uv,pix,o);vec4 w=SMAABlendingWeightCalculationPS(uv,pix,o,A,B,C,vec4(0));color=w+0.65*w*max(vec4(0),1.0-2.0*w);}",
 "void main(){vec4 o;SMAANeighborhoodBlendingVS(uv,o);color=SMAANeighborhoodBlendingPS(uv,o,A,B);}"};
 GLuint vs=compile(GL_VERTEX_SHADER,version,"out vec2 uv;void main(){gl_Position=gl_Vertex;uv=gl_Vertex.xy*.5+.5;}","");
 for(int i=0;i<3;i++){
  if(!(p[i]=link(vs,compile(GL_FRAGMENT_SHADER,head,SMAA,end[i]))))return 0;
  UseProgram(p[i]);for(int j=0;j<3;j++){char name[2]={'A'+j,0};Uniform1i(GetUniformLocation(p[i],name),j);}
 }
 p[NATIVEPASS]=link(compile(GL_VERTEX_SHADER,version,"#define NATIVE\n",VERT),compile(GL_FRAGMENT_SHADER,version,"",COLOR));
 p[FSRPASS]=link(compile(GL_VERTEX_SHADER,version,"",VERT),compile(GL_FRAGMENT_SHADER,version,"",FSR));
 if(!p[NATIVEPASS]||!p[FSRPASS])return 0;
 GenFramebuffers(1,&fb);glGenTextures(TEXTURES,t);ow=oh=0;
 alloc(EDGE,16,16,GL_RGBA8,NULL);
 alloc(AREATEX,AREATEX_WIDTH,AREATEX_HEIGHT,GL_RG8,areaTexBytes);
 alloc(SEARCHTEX,SEARCHTEX_WIDTH,SEARCHTEX_HEIGHT,GL_R8,searchTexBytes);
 target(EDGE);if(CheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return 0;
 LOG("SMAA and FSR1 ready: %s\n",(const char*)glGetString(GL_RENDERER));return 1;
}

typedef struct {int prog,active,read,dest;} State;
static State save(void){
 State a={get(GL_CURRENT_PROGRAM),get(GL_ACTIVE_TEXTURE),get(GL_READ_FRAMEBUFFER_BINDING),get(GL_DRAW_FRAMEBUFFER_BINDING)};
 glPushAttrib(GL_ALL_ATTRIB_BITS);glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
 ActiveTexture(GL_TEXTURE0);glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);glDisable(GL_BLEND);glDisable(GL_STENCIL_TEST);glDisable(GL_ALPHA_TEST);glDisable(GL_CULL_FACE);glDisable(GL_DITHER);
 glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);glColorMask(1,1,1,1);glDepthMask(0);return a;
}
static void restore(State a){
 BindFramebuffer(GL_DRAW_FRAMEBUFFER,a.dest);BindFramebuffer(GL_READ_FRAMEBUFFER,a.read);UseProgram(a.prog);glPopClientAttrib();glPopAttrib();ActiveTexture(a.active);
}
static void pass(int n,GLuint a,GLuint b,GLuint c){
 UseProgram(p[n]);Uniform4f(GetUniformLocation(p[n],"metrics"),1.f/ow,1.f/oh,ow,oh);
 ActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,c);
 ActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,b);
 ActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,a);
 glBegin(GL_TRIANGLES);glVertex2f(-1,-1);glVertex2f(3,-1);glVertex2f(-1,3);glEnd();
}

typedef struct {int x,y,w,h;} Rect;
// Game vertices have 3 position, 4 color and 2 UV floats in one buffer.
// The UVs give the pose's rectangle in the fighter's texture.
static int bounds(Rect *r,int w,int h,int n,const void *idx){
 unsigned short ix[192];
 if(get(GL_ELEMENT_ARRAY_BUFFER_BINDING))GetBufferSubData(GL_ELEMENT_ARRAY_BUFFER,(intptr_t)idx,n*2,ix);
 else if(idx)memcpy(ix,idx,n*2);else return 0;
 int lo=65536,hi=-1;
 for(int i=0;i<n;i++){if(ix[i]<lo)lo=ix[i];if(ix[i]>hi)hi=ix[i];}
 int b,k,type;void *v;GetVertexAttribiv(2,GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING,&b);
 GetVertexAttribiv(2,GL_VERTEX_ATTRIB_ARRAY_STRIDE,&k);GetVertexAttribiv(2,GL_VERTEX_ATTRIB_ARRAY_TYPE,&type);
 GetVertexAttribPointerv(2,GL_VERTEX_ATTRIB_ARRAY_POINTER,&v);
 if(type!=GL_FLOAT||k!=36||hi-lo>=192||(!b&&!v))return 0;
 float data[192*9];int bytes=(hi-lo)*k+8;uintptr_t start=(uintptr_t)v+lo*k;
 if(b){int old=get(GL_ARRAY_BUFFER_BINDING);BindBuffer(GL_ARRAY_BUFFER,b);GetBufferSubData(GL_ARRAY_BUFFER,start,bytes,data);BindBuffer(GL_ARRAY_BUFFER,old);}
 else memcpy(data,(void*)start,bytes);
 int x0=w,y0=h,x1=0,y1=0;
 for(int i=0;i<n;i++){
  float *uv=data+9*(ix[i]-lo);
  if(!(uv[0]>=0&&uv[0]<=1&&uv[1]>=0&&uv[1]<=1))return 0;
  int x=(int)(uv[0]*w+.5f),y=(int)(uv[1]*h+.5f);
  if(x<x0)x0=x;if(x>x1)x1=x;if(y<y0)y0=y;if(y>y1)y1=y;
 }
 *r=(Rect){x0,y0,x1-x0,y1-y0};return r->w>0&&r->h>0;
}
static void read4(int prog,const char *name,float *dst){int l=GetUniformLocation(prog,name);if(l>=0)GetUniformfv(prog,l,dst);}
static void set4(GLuint prog,const char *name,float *a){Uniform4f(GetUniformLocation(prog,name),a[0],a[1],a[2],a[3]);}
static void geometry(int i,Rect r,int w,int h,float *matrix){
 UseProgram(p[i]);UniformMatrix4fv(GetUniformLocation(p[i],"mvp"),1,GL_FALSE,matrix);
 Uniform4f(GetUniformLocation(p[i],"region"),r.x,r.y,w,h);
 Uniform4f(GetUniformLocation(p[i],"extent"),ow,oh,0,0);
}
static void sprite(int prog,GLuint id,int w,int h,int n,const void *idx,Rect r){
 float matrix[16]={0},world[16]={0},camera[4]={0},mul[4]={1,1,1,1},add[4]={0},fog[4]={0},param[4]={0};
 read4(prog,"worldViewProjection",matrix);read4(prog,"mulColor",mul);read4(prog,"addColor",add);
 read4(prog,"depthFogColor",fog);read4(prog,"lengthFogParam",param);
 read4(prog,"world",world);read4(prog,"camPos",camera);
 int alphaUnit=0,alphaTexture=GetUniformLocation(prog,"tex1");if(alphaTexture>=0)GetUniformiv(prog,alphaTexture,&alphaUnit);
 State s=save();
 // A small transparent border keeps filter taps away from neighboring poses.
 int rw=(r.w+23)&~15,rh=(r.h+23)&~15;
 if(ow!=rw||oh!=rh){ow=rw;oh=rh;for(int i=0;i<4;i++)alloc(i,ow,oh,GL_RGBA8,NULL);}
 glViewport(0,0,ow,oh);glClearColor(0,0,0,0);
 target(COLORED);glClear(GL_COLOR_BUFFER_BIT);geometry(NATIVEPASS,r,w,h,matrix);
 set4(p[NATIVEPASS],"M",mul);set4(p[NATIVEPASS],"D",add);set4(p[NATIVEPASS],"fog",fog);set4(p[NATIVEPASS],"param",param);set4(p[NATIVEPASS],"camera",camera);
 UniformMatrix4fv(GetUniformLocation(p[NATIVEPASS],"world"),1,GL_FALSE,world);
 Uniform1i(GetUniformLocation(p[NATIVEPASS],"alphaTexture"),alphaTexture>=0&&alphaUnit>0);Uniform1i(GetUniformLocation(p[NATIVEPASS],"B"),alphaUnit);
 glBindTexture(GL_TEXTURE_2D,id);draw(GL_TRIANGLES,n,GL_UNSIGNED_SHORT,idx);
 target(EDGE);glClear(GL_COLOR_BUFFER_BIT);pass(EDGES,t[COLORED],0,0);
 target(WEIGHT);pass(WEIGHTS,t[EDGE],t[AREATEX],t[SEARCHTEX]);
 target(SMOOTH);pass(BLEND,t[COLORED],t[WEIGHT],0);
 restore(s);
 geometry(FSRPASS,r,w,h,matrix);glBindTexture(GL_TEXTURE_2D,t[SMOOTH]);
 // The game's alpha test would cut off the new soft edge.
 float ref=0;glGetFloatv(GL_ALPHA_TEST_REF,&ref);int func=get(GL_ALPHA_TEST_FUNC),soft=(func==GL_GEQUAL||func==GL_GREATER)&&ref>0.01f;
 if(soft)glAlphaFunc(func,0.004f);
 draw(GL_TRIANGLES,n,GL_UNSIGNED_SHORT,idx);
 if(soft)glAlphaFunc(func,ref);
 UseProgram(s.prog);glBindTexture(GL_TEXTURE_2D,id);
 if(groups++<12)LOG("frame %d texture %dx%d pose %d,%d %dx%d GL=%x\n",frame,w,h,r.x,r.y,r.w,r.h,glGetError());
}

// The game's sprite shader is recognized by its inputs, not by its number.
static int spriteProgram(int prog){
 static signed char known[256];
 if(prog<=0||prog>=256)return 0;
 if(!known[prog]){
  int ok=GetUniformLocation(prog,"worldViewProjection")>=0&&GetUniformLocation(prog,"mulColor")>=0&&GetUniformLocation(prog,"addColor")>=0
   &&GetAttribLocation(prog,"aPosition")==0&&GetAttribLocation(prog,"aColor")==1&&GetAttribLocation(prog,"aTexCoord0")==2;
  // Variants with effects this filter does not reproduce stay untouched.
  static const char *const other[]={"msColor","planeFogColor","depthFogParam","rimColor","lampCount","uMtxTex0","blurOffset"};
  for(int i=0;i<7&&ok;i++)if(GetUniformLocation(prog,other[i])>=0)ok=0;
  known[prog]=ok?1:-1;if(ok)LOG("sprite shader: program %d\n",prog);
 }
 return known[prog]>0;
}
static int start(void){
 ready=-1;
 #define LOAD(n,t) n=(PFNGL##t##PROC)wglGetProcAddress("gl"#n);if(!n){LOG("Filter off: gl"#n" is missing\n");return 0;}
 FUNCS(LOAD)
 State s=save();int ok=init();restore(s);
 if(ok){ready=1;context=wglGetCurrentContext();}else LOG("Filter off: setup failed\n");
 return ok;
}
static void APIENTRY onDraw(GLenum mode,int n,GLenum type,const void *idx){
 if(ready<0||n<6||n>192||mode!=GL_TRIANGLES||type!=GL_UNSIGNED_SHORT)goto original;
 if(!glIsEnabled(GL_DEPTH_TEST)||get(GL_BLEND_SRC)!=GL_SRC_ALPHA||get(GL_BLEND_DST)!=GL_ONE_MINUS_SRC_ALPHA)goto original;
 if(!get(GL_DRAW_FRAMEBUFFER_BINDING)||get(GL_ACTIVE_TEXTURE)!=GL_TEXTURE0)goto original;
 int id=get(GL_TEXTURE_BINDING_2D);if(!id)goto original;
 int w=tex(GL_TEXTURE_WIDTH),h=tex(GL_TEXTURE_HEIGHT);
 int fmt=tex(GL_TEXTURE_INTERNAL_FORMAT);
 if((w!=512&&w!=1024&&w!=2048)||h<256||h>2048||
    (fmt!=GL_RGBA&&fmt!=GL_RGBA8))goto original;
 if(!ready&&!start())goto original;
 if(wglGetCurrentContext()!=context)goto original;
 int prog=get(GL_CURRENT_PROGRAM);if(!spriteProgram(prog))goto original;
 Rect r;if(!bounds(&r,w,h,n,idx)){miss++;goto original;}
 sprite(prog,id,w,h,n,idx,r);draws++;return;
original:draw(mode,n,type,idx);
}
static BOOL WINAPI onSwap(HDC h){
 frame++;if(frame%600==0&&frame<=36000)LOG("frame %d, fighter draws %d, skipped %d\n",frame,draws,miss);return swap(h);
}

// Another DLL can be loaded too. If it exports winmm functions, they are used.
static void loadChain(void){
 static int done;if(done)return;done=1;
 char name[MAX_PATH],path[MAX_PATH*2];
 if(!GetPrivateProfileIntA("ChainLoad","Enabled",0,ini))return;
 GetPrivateProfileStringA("ChainLoad","DLL","",name,sizeof name,ini);
 if(!name[0]){LOG("chain load: no DLL set\n");return;}
 int absolute=name[0]=='\\'||name[0]=='/'||name[1]==':';
 snprintf(path,sizeof path,"%s%s",absolute?"":gameDir,name);
 HMODULE self=NULL,m;GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCSTR)&loadChain,&self);
 m=LoadLibraryExA(path,NULL,LOAD_WITH_ALTERED_SEARCH_PATH);
 if(!m){LOG("chain load failed: %s (error %lu)\n",path,GetLastError());return;}
 if(m==self){LOG("chain load ignored: %s is this DLL\n",path);return;}
 int used=0;for(int i=0;i<EXPORTS;i++)if((uintptr_t)exportName[i]>65535){void *f=(void*)GetProcAddress(m,exportName[i]);if(f){forward[i]=f;used++;}}
 LOG("chain loaded %s, %d winmm functions used\n",path,used);
}
static HWND WINAPI onCreateWindow(DWORD ex,LPCWSTR cls,LPCWSTR name,DWORD style,int x,int y,int w,int h,HWND parent,HMENU menu,HINSTANCE inst,LPVOID arg){
 loadChain();return createWindow(ex,cls,name,style,x,y,w,h,parent,menu,inst,arg);
}

static int WINAPI missing(void){return 0;}
BOOL WINAPI DllMain(HINSTANCE self,DWORD reason,LPVOID unused){
 if(reason!=DLL_PROCESS_ATTACH)return TRUE;
 DisableThreadLibraryCalls(self);
 char path[MAX_PATH+16];UINT n=GetSystemDirectoryA(path,MAX_PATH);if(!n||n>=MAX_PATH)return FALSE;
 strcat(path,"\\winmm.dll");HMODULE real=LoadLibraryA(path);if(!real)return FALSE;
 for(int i=0;i<EXPORTS;i++){forward[i]=(void*)GetProcAddress(real,exportName[i]);if(!forward[i])forward[i]=(void*)missing;}
 n=GetModuleFileNameA(self,gameDir,MAX_PATH);char *slash=n&&n<MAX_PATH?strrchr(gameDir,'\\'):NULL;
 if(!slash||slash-gameDir>MAX_PATH-32){gameDir[0]=0;return TRUE;}
 slash[1]=0;sprintf(ini,"%swinmm.ini",gameDir);
 if(GetPrivateProfileIntA("Filter","Log",1,ini)){sprintf(path,"%sspritefilter.log",gameDir);logfile=fopen(path,"w");}
 int on=GetPrivateProfileIntA("Filter","Enabled",1,ini);
 LOG("loaded, filter=%d\n",on);
 if(GetPrivateProfileIntA("ChainLoad","Enabled",0,ini))createWindow=hook("USER32.dll","CreateWindowExW",(void*)onCreateWindow);
 if(on){
  draw=(void*)glDrawElements;swap=SwapBuffers;
  void *d=hook("OPENGL32.dll","glDrawElements",(void*)onDraw),*s=d?hook("GDI32.dll","SwapBuffers",(void*)onSwap):NULL;
  if(d)draw=d;if(s)swap=s;
  LOG(d?"draw hook set\n":"Filter off: glDrawElements import not found\n");
 }
 return TRUE;
}
