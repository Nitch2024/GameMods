#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d9.h>
#include <cstdio>
#include <cstring>
#include <algorithm>
using D=IDirect3DDevice9;
static FILE *logfile;
#define note(...) do{if(!logfile)break;fprintf(logfile,__VA_ARGS__);fprintf(logfile,"\n");fflush(logfile);}while(0)
template<class T> void drop(T*&p){if(p){p->Release();p=nullptr;}}
static int frame;
static void *patch(void **slot,void* fn){
 DWORD old;VirtualProtect(slot,4,PAGE_READWRITE,&old);void *p=*slot;*slot=fn;VirtualProtect(slot,4,old,&old);return p;
}
static void **vt(void *p){return *(void***)p;}
static HRESULT (WINAPI *create)(UINT,IDirect3D9Ex**);
static HRESULT (WINAPI *device)(IDirect3D9Ex*,UINT,D3DDEVTYPE,HWND,DWORD,D3DPRESENT_PARAMETERS*,D3DDISPLAYMODEEX*,IDirect3DDevice9Ex**);
static HRESULT (WINAPI *endScene)(D*);
static HRESULT (WINAPI *dip)(D*,D3DPRIMITIVETYPE,INT,UINT,UINT,UINT,UINT);
static HRESULT (WINAPI *dp)(D*,D3DPRIMITIVETYPE,UINT,UINT);
static HRESULT (WINAPI *up)(D*,D3DPRIMITIVETYPE,UINT,const void*,UINT);
static HRESULT (WINAPI *iup)(D*,D3DPRIMITIVETYPE,UINT,UINT,UINT,const void*,D3DFORMAT,const void*,UINT);
static HRESULT WINAPI end(D*d){frame++;if(logfile&&frame%120==0)fflush(logfile);return endScene(d);}
static unsigned hashPS(IDirect3DPixelShader9 *ps){
 if(!ps)return 0;
 static IDirect3DPixelShader9 *cache[256];static unsigned hashes[256];
 unsigned j=((uintptr_t)ps>>7)%256;if(cache[j]==ps)return hashes[j];
 BYTE data[32768];UINT len=sizeof data;if(FAILED(ps->GetFunction(data,&len)))return 0;
 unsigned hash=2166136261u;for(UINT i=0;i<len;i++)hash=(hash^data[i])*16777619u;
 cache[j]=ps;return hashes[j]=hash;
}
#include "passes.h"
#include "AreaTex.h"
#include "SearchTex.h"
using Texture=IDirect3DTexture9;
using Surface=IDirect3DSurface9;
using PS=IDirect3DPixelShader9;
using D=IDirect3DDevice9;
struct Layer {
    Texture *tex=nullptr; Surface *surf=nullptr;
    bool make(D* d,UINT w,UINT h){
        return SUCCEEDED(d->CreateTexture(w,h,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&tex,nullptr))
            && SUCCEEDED(tex->GetSurfaceLevel(0,&surf));
    }
    void release(){drop(surf);drop(tex);}
};

#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include "crypt.h"
#include <string>
static char gameDir[MAX_PATH];
// Nothing below uses a fixed address: imports are found by name, code and tables by content.
static void** import(const char* name){
 auto b=(BYTE*)GetModuleHandleA(nullptr);auto pe=(IMAGE_NT_HEADERS*)(b+((IMAGE_DOS_HEADER*)b)->e_lfanew);
 auto rva=pe->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
 if(rva)for(auto d=(IMAGE_IMPORT_DESCRIPTOR*)(b+rva);d->Name;d++){
  if(!d->OriginalFirstThunk)continue;
  auto n=(IMAGE_THUNK_DATA*)(b+d->OriginalFirstThunk);auto slot=(void**)(b+d->FirstThunk);
  for(;n->u1.AddressOfData;n++,slot++)
   if(!IMAGE_SNAP_BY_ORDINAL(n->u1.Ordinal)&&!strcmp((char*)((IMAGE_IMPORT_BY_NAME*)(b+n->u1.AddressOfData))->Name,name))return slot;
 }
 note("import %s not found",name);return nullptr;
}
struct Range{BYTE*from,*to;bool code;};
static Range parts[32];static int partCount;
static void findParts(){
 auto b=(BYTE*)GetModuleHandleA(nullptr);auto pe=(IMAGE_NT_HEADERS*)(b+((IMAGE_DOS_HEADER*)b)->e_lfanew);auto s=IMAGE_FIRST_SECTION(pe);
 for(int i=0;i<pe->FileHeader.NumberOfSections&&partCount<32;i++)if((s[i].Characteristics&IMAGE_SCN_MEM_READ)&&s[i].SizeOfRawData)
  parts[partCount++]={b+s[i].VirtualAddress,b+s[i].VirtualAddress+std::min(s[i].Misc.VirtualSize,s[i].SizeOfRawData),(s[i].Characteristics&IMAGE_SCN_MEM_EXECUTE)!=0};
}
static bool readable(const void* p,size_t n){
 for(int i=0;i<partCount;i++)if((BYTE*)p>=parts[i].from&&(BYTE*)p<parts[i].to)return n<=size_t(parts[i].to-(BYTE*)p);
 return false;
}
// Returns the only match in the code, or null if there is none or more than one. -1 matches any byte.
static BYTE* findCode(const short* want,size_t n){
 BYTE* hit=nullptr;
 for(int i=0;i<partCount;i++)if(parts[i].code)for(BYTE*p=parts[i].from;p+n<=parts[i].to;p++){
  size_t j=0;while(j<n&&(want[j]<0||p[j]==want[j]))j++;
  if(j==n){if(hit)return nullptr;hit=p;}
 }
 return hit;
}
static bool isName(const char* p,const char* want){return readable(p,4)&&!p[3]&&(want?!memcmp(p,want,3):p[0]>='a'&&p[0]<='z'&&p[1]>='a'&&p[1]<='z'&&p[2]>='a'&&p[2]<='z');}
// The fighter table is a list of pointers to three-letter names that starts brg, bjn, bno.
// The function that reads the mode table loops over the right one (mov ecx,[ebx*4+names];
// test ecx,ecx) and also uses a similar list where one name differs.
static const char** findNames(BYTE* load){
 for(BYTE*p=load-4;p>load-512&&readable(p,4);p--){
  if(p[-3]!=0x8b||p[-2]!=0x0c||p[-1]!=0x9d||p[4]!=0x85||p[5]!=0xc9)continue;
  auto n=*(const char***)p;
  if(readable(n,12)&&isName(n[0],"brg")&&isName(n[1],"bjn")&&isName(n[2],"bno"))return n;
 }
 return nullptr;
}
// The built sprites live in spritefilter\, apart from the game's files. The game
// only looks in asset\, so opening one of these names there is sent to that folder.
static std::unordered_set<std::string> built;
static bool haveSprite(const std::string& virt,bool add){
 std::string name=assetName(virt);
 if(GetFileAttributesA((std::string(gameDir)+"spritefilter\\"+name).c_str())==INVALID_FILE_ATTRIBUTES)return false;
 if(add)built.insert(name);
 return true;
}
static bool redirect(const char* path,std::string& to){
 if(!path)return false;
 size_t n=strlen(path);if(n<33||(path[n-33]!='\\'&&path[n-33]!='/')||!built.count(path+n-32))return false;
 to=std::string(gameDir)+"spritefilter\\"+(path+n-32);
 static LONG first;if(!InterlockedExchange(&first,1))note("reading sprites from the spritefilter folder");
 return true;
}
static decltype(&CreateFileA) openFile;
static decltype(&GetFileAttributesA) fileExists; // PathFileExistsA has the same shape
static HANDLE WINAPI hopenFile(LPCSTR path,DWORD access,DWORD share,LPSECURITY_ATTRIBUTES sec,DWORD how,DWORD flags,HANDLE like){
 std::string to;return openFile(redirect(path,to)?to.c_str():path,access,share,sec,how,flags,like);
}
static DWORD WINAPI hfileExists(LPCSTR path){std::string to;return fileExists(redirect(path,to)?to.c_str():path);}
static bool poke(void* at,const void* data,size_t n){
 DWORD old;if(!VirtualProtect(at,n,PAGE_EXECUTE_READWRITE,&old))return false;
 memcpy(at,data,n);VirtualProtect(at,n,old,&old);FlushInstructionCache(GetCurrentProcess(),at,n);return true;
}
// Each fighter has a sprite mode: 0 = 1x, 1 = 1.5x, 2 = 2x. Fighters whose 1x sprites
// were built are switched from 2 to 0 in the table the game copies its settings from.
static void selectArchives(){
 // mov eax,[ebx*4+modes] followed by the neighbouring fighter fields being set to 1, 0, 1.
 static const short loadMode[]={0x8b,0x04,0x9d,-1,-1,-1,-1,0xc7,0x87,-1,-1,-1,-1,1,0,0,0,0xc7,0x87,-1,-1,-1,-1,0,0,0,0,0xc7,0x87,-1,-1,-1,-1,1,0,0,0,0x89,0x87};
 // Mode 0 takes an extra 1.5x geometry multiplier. It is sent to the 1.0x path (fld1) that modes 1 and 2 use.
 static const short multiplier[]={0x83,0xe8,0,0x74,-1,0x83,0xe8,1,0x74,3,0x83,0xe8,1,0xd9,0xe8};
 auto load=findCode(loadMode,sizeof loadMode/sizeof*loadMode),code=findCode(multiplier,sizeof multiplier/sizeof*multiplier);
 auto names=load?findNames(load):nullptr;auto mode=load?*(DWORD**)(load+3):nullptr;
 bool ok=names&&mode&&code&&code[4]<128;
 if(ok){BYTE*to=code+5+code[4];ok=readable(to,6)&&to[0]==0xd9&&to[1]==5&&readable(*(float**)(to+2),4)&&**(float**)(to+2)==1.5f;}
 int count=0;if(ok)while(count<256&&readable(names+count,4)&&isName(names[count],nullptr))count++;
 ok=ok&&count>=3&&count<256&&readable(mode,count*4);
 for(int i=0;ok&&i<count;i++)ok=mode[i]<=2;
 if(!ok){note("sprite selection code not recognized, keeping the 2x sprites");return;}
 DWORD modes[256];memcpy(modes,mode,count*4);int low=0,kept=0;
 for(int i=0;i<count;i++)if(modes[i]==2){
  std::string tail="char_"+std::string(names[i]);bool complete=true;
  // The char_add_ex files are written last, so they show that a fighter is complete.
  for(auto kind:{"_img.pac","_vri.pac"})complete=complete&&haveSprite("data/char_add_ex/"+tail+kind,false);
  if(!complete){note("no built sprites for %s, keeping its 2x sprites",names[i]);kept++;continue;}
  // data/char/ is only there when it differs from the game's own file.
  for(auto kind:{"_img.pac","_vri.pac"}){haveSprite("data/char_add_ex/"+tail+kind,true);haveSprite("data/char/"+tail+kind,true);}
  modes[i]=0;low++;
 }
 if(!low)return;
 auto open=import("CreateFileA"),exists=import("PathFileExistsA");
 if(!open||!exists){note("keeping the 2x sprites");return;}
 openFile=(decltype(openFile))patch(open,(void*)hopenFile);fileExists=(decltype(fileExists))patch(exists,(void*)hfileExists);
 // The table goes last: without it the change above affects no fighter.
 BYTE skip=8;if(!poke(code+4,&skip,1)||!poke(mode,modes,count*4)){note("could not select the 1x sprites");return;}
 note("sprites 1x=%d kept 2x=%d of %d fighters",low,kept,count);
}

struct Filter {
    struct Slot {Layer sprite,edge,weight,merged;UINT w=0,h=0;int used=0;
 void clear(){sprite.release();edge.release();weight.release();merged.release();w=h=0;used=0;}
 } slots[8];
    IDirect3DVertexShader9* quad=nullptr;
    PS *down=nullptr,*detect=nullptr,*search=nullptr,*blend=nullptr,*easu=nullptr,*resolve=nullptr;
    Texture *area=nullptr,*lookup=nullptr;
    UINT width=0,height=0;
    bool failed=false,empty=true;
    int count=0;
    void reset(){
        for(auto& slot:slots)slot.clear();
        drop(down);drop(quad);drop(detect);drop(search);drop(blend);drop(easu);drop(resolve);drop(area);drop(lookup);
        width=height=0;failed=false;empty=true;
    }
    ~Filter(){reset();}
    bool table(D* d,Texture** t,int w,int h,const unsigned char* bytes,bool pair){
        if(FAILED(d->CreateTexture(w,h,1,D3DUSAGE_DYNAMIC,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,t,nullptr)))return false;
        D3DLOCKED_RECT lock{};
        if(FAILED((*t)->LockRect(0,&lock,nullptr,D3DLOCK_DISCARD)))return false;
        for(int y=0;y<h;y++){
            auto row=(DWORD*)((char*)lock.pBits+y*lock.Pitch);
            for(int x=0;x<w;x++){
                DWORD red=*bytes++,alpha=pair?*bytes++:255;
                row[x]=(red<<16)|(alpha<<24);
            }
        }
        return SUCCEEDED((*t)->UnlockRect(0));
    }
    bool init(D* d,UINT w,UINT h){
        if(failed)return false;
        if(detect)return true;
        if(FAILED(d->CreatePixelShader(halfSpriteCode,&down))||FAILED(d->CreateVertexShader(quadCode,&quad))||FAILED(d->CreatePixelShader(edgesCode,&detect))||FAILED(d->CreatePixelShader(weightsCode,&search))
           || FAILED(d->CreatePixelShader(compositeCode,&blend))||FAILED(d->CreatePixelShader(fighterCode,&easu))||FAILED(d->CreatePixelShader(decodeCode,&resolve))
           || !table(d,&area,AREATEX_WIDTH,AREATEX_HEIGHT,areaTexBytes,true)
           || !table(d,&lookup,SEARCHTEX_WIDTH,SEARCHTEX_HEIGHT,searchTexBytes,false)){
            reset();failed=true;note("SMAA init failed, using original rendering");return false;
        }
        return true;
    }
    bool run(D* d,Surface* target,D3DPRIMITIVETYPE type,INT base,UINT mi,UINT nv,UINT start,UINT n,UINT side=2048,UINT rows=2048,unsigned shader=0,DWORD z=0){
        auto reject=[&](int line){static unsigned freq[512]={};if(freq[line%512]++<16)note("rejected line=%d atlas=%ux%u shader=%08x nv=%u",line,side,rows,shader,nv);return false;};
        D3DSURFACE_DESC desc{};target->GetDesc(&desc);
        if(nv!=4||!init(d,0,0))return reject(__LINE__);
        IDirect3DVertexBuffer9*vb=nullptr;UINT off=0,st=0;d->GetStreamSource(0,&vb,&off,&st);
        if(!vb||st!=48){drop(vb);return reject(__LINE__);}
        BYTE*p=nullptr;if(FAILED(vb->Lock(off+(base+mi)*st,4*st,(void**)&p,D3DLOCK_READONLY))){drop(vb);return reject(__LINE__);}
        float dim=float(side),dy=float(rows);float rect[]={dim,dy,0,0};
        for(int j=0;j<4;j++){float*q=(float*)(p+j*st);float x=q[3]*dim,y=-q[4]*dy;
          rect[0]=std::min(rect[0],x);rect[1]=std::min(rect[1],y);rect[2]=std::max(rect[2],x);rect[3]=std::max(rect[3],y);}
        float xMin=1e9f,yMin=1e9f,xMax=-1e9f,yMax=-1e9f;
        for(int j=0;j<4;j++){auto q=(float*)(p+j*st);xMin=std::min(q[0],xMin);yMin=std::min(q[1],yMin);xMax=std::max(q[0],xMax);yMax=std::max(q[1],yMax);}
        vb->Unlock();drop(vb);
        if(rect[0]<0||rect[1]<0||rect[2]>dim||rect[3]>dy){
          static unsigned bad=0;if(bad++<50)note("UV outside %ux%u %.4f %.4f %.4f %.4f",side,rows,rect[0],rect[1],rect[2],rect[3]);
          if(rect[0]<-2||rect[1]<-2||rect[2]>dim+2||rect[3]>dy+2)return reject(__LINE__);
          rect[0]=std::max(0.f,rect[0]);rect[1]=std::max(0.f,rect[1]);rect[2]=std::min(dim,rect[2]);rect[3]=std::min(dy,rect[3]);
        }
        float inputRect[4],inputSize[4]={dim,dy},uvScale[4]={dim,dy,0,0};
        float source[4];for(int j=0;j<4;j++)source[j]=floorf(rect[j]+.5f);
        float sw=source[2]-source[0],sh=source[3]-source[1];if(sw<1||sh<1)return reject(__LINE__);
        float ratio=(sw+sh)/std::max(.01f,xMax-xMin+yMax-yMin);
        if(count<6)note("atlas=%u shader=%08x src=%.0fx%.0f ratio=%.3f",side,shader,sw,sh,ratio);
        for(int j=0;j<4;j++)rect[j]=int(rect[j]+.5f)+(j<2?-2:2);
        width=UINT(rect[2]-rect[0]);height=UINT(rect[3]-rect[1]);if(width<=4||height<=4)return reject(__LINE__);
        Slot*slot=slots;for(auto& s:slots){if(s.w==width&&s.h==height){slot=&s;break;}if(s.used<slot->used)slot=&s;}
        auto&sprite=slot->sprite;auto&edge=slot->edge;auto&weight=slot->weight;auto&merged=slot->merged;
        if(slot->w!=width||slot->h!=height){slot->clear();
          if(!sprite.make(d,width,height)||!edge.make(d,width,height)||!weight.make(d,width,height)||!merged.make(d,width,height)){slot->clear();return reject(__LINE__);}
          slot->w=width;slot->h=height;}
        memcpy(inputRect,rect,sizeof inputRect);
        slot->used=count+1;
        // The Persona palette shader places AddColor in c6. c0 encodes palette ranges.
        // The Steam sprite shader (f8b446fd, built-in AA) places it in c5.
        float tint[4];d->GetPixelShaderConstantF(shader==0x03e2222c?6:shader==0xf8b446fd?5:0,tint,1);
        IDirect3DStateBlock9* state=nullptr;
        if(FAILED(d->CreateStateBlock(D3DSBT_ALL,&state)))return reject(__LINE__);
        IDirect3DBaseTexture9 *at=nullptr,*pal=nullptr;d->GetTexture(0,&at);d->GetTexture(1,&pal);
        Texture*atlas=(Texture*)at,*palette=(Texture*)pal;
        Surface* depth=nullptr;d->GetDepthStencilSurface(&depth);
        D3DVIEWPORT9 vp{};d->GetViewport(&vp);
        RECT scissor{};d->GetScissorRect(&scissor);
        const float w=(float)width,h=(float)height;
        struct V {float x,y,z,rhw,u,v;};
        auto pass=[&](Surface* dest,PS* shader,Texture* a,Texture* b=nullptr,Texture* c=nullptr){
            for(int i=0;i<3;i++)d->SetTexture(i,nullptr);
            if(FAILED(d->SetRenderTarget(0,dest)))return reject(__LINE__);
            if(FAILED(d->SetPixelShader(shader))||FAILED(d->SetTexture(0,a))||
               FAILED(d->SetTexture(1,b))||FAILED(d->SetTexture(2,c)))return reject(__LINE__);
            
            const V q[]={{-.5f,-.5f,0,1,0,0},{w-.5f,-.5f,0,1,1,0},{-.5f,h-.5f,0,1,0,1},{w-.5f,h-.5f,0,1,1,1}};
            return SUCCEEDED(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,q,sizeof(V)));
        };
        auto render=[&](){
            d->SetDepthStencilSurface(nullptr);
            d->SetRenderState(D3DRS_COLORWRITEENABLE,15);
            d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE,FALSE);
            d->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE);
            d->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE);
            d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);
            d->SetRenderState(D3DRS_STENCILENABLE,FALSE);
            d->SetRenderState(D3DRS_SRGBWRITEENABLE,FALSE);
            d->SetRenderState(D3DRS_FOGENABLE,FALSE);
            d->SetRenderState(D3DRS_LIGHTING,FALSE);
            d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);
            d->SetRenderState(D3DRS_ZENABLE,FALSE);
            d->SetVertexShader(nullptr);
            d->SetFVF(D3DFVF_XYZRHW|D3DFVF_TEX1);
            float m[]={1/w,1/h,w,h}; d->SetPixelShaderConstantF(0,m,1);
            for(int i=0;i<3;i++){
                d->SetSamplerState(i,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);
                d->SetSamplerState(i,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
                d->SetSamplerState(i,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);
                d->SetSamplerState(i,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
                d->SetSamplerState(i,D3DSAMP_MIPFILTER,D3DTEXF_NONE);
                d->SetSamplerState(i,D3DSAMP_SRGBTEXTURE,FALSE);
            }
            d->SetPixelShaderConstantF(1,inputRect,1);d->SetPixelShaderConstantF(3,inputSize,1);
            for(int i=0;i<2;i++){d->SetSamplerState(i,D3DSAMP_MINFILTER,D3DTEXF_POINT);d->SetSamplerState(i,D3DSAMP_MAGFILTER,D3DTEXF_POINT);}
            if(!pass(sprite.surf,resolve,atlas,palette))return reject(__LINE__);
            for(int i=0;i<2;i++){d->SetSamplerState(i,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);d->SetSamplerState(i,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);}
            if(!pass(edge.surf,detect,sprite.tex)||!pass(weight.surf,search,edge.tex,area,lookup))return reject(__LINE__);
            return pass(merged.surf,blend,sprite.tex,weight.tex);
        };
        bool ok=render();
        for(int i=0;i<3;i++)d->SetTexture(i,nullptr);
        d->SetRenderTarget(0,target);d->SetDepthStencilSurface(depth);drop(depth);
        state->Apply();d->SetViewport(&vp);d->SetScissorRect(&scissor);drop(at);drop(pal);
        if(ok){

          float metrics[]={1/w,1/h,w,h};
          d->SetPixelShaderConstantF(0,metrics,1);d->SetPixelShaderConstantF(1,rect,1);d->SetPixelShaderConstantF(2,tint,1);d->SetPixelShaderConstantF(3,uvScale,1);
          d->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);d->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
          DWORD sb=0,db=0;d->GetRenderState(D3DRS_SRCBLEND,&sb);d->GetRenderState(D3DRS_DESTBLEND,&db);
          if(shader&&sb==2&&db==1&&z){d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);d->SetRenderState(D3DRS_SRCBLEND,5);d->SetRenderState(D3DRS_DESTBLEND,6);}
          if(shader&&z)d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);
          ok=SUCCEEDED(d->SetVertexShader(quad))&&SUCCEEDED(d->SetTexture(0,merged.tex))&&SUCCEEDED(d->SetPixelShader(easu))&&SUCCEEDED(dip(d,type,base,mi,nv,start,n));
          state->Apply();
        }
        drop(state);
        if(!ok){failed=true;note("SMAA render failed, using original rendering");}
        else if(++count<=4||count%1200==0)note("Sprite SMAA %ux%u + EASU on original quad #%d",width-4,height-4,count);
        return ok;
    }
};
static Filter filter;
static HRESULT WINAPI hdp(D*d,D3DPRIMITIVETYPE t,UINT a,UINT n){return dp(d,t,a,n);}
static HRESULT WINAPI hdip(D*d,D3DPRIMITIVETYPE t,INT b,UINT m,UINT v,UINT a,UINT n){if(t==D3DPT_TRIANGLELIST){
 PS*ps=nullptr;d->GetPixelShader(&ps);unsigned id=hashPS(ps);drop(ps);

 if(n>=2&&n<=64&&!(n%2)&&(id==0xf8b446fd||id==0xf087f4b3||id==0x03e2222c)){
 DWORD src=0,dst=0,z=0;d->GetRenderState(D3DRS_SRCBLEND,&src);d->GetRenderState(D3DRS_DESTBLEND,&dst);d->GetRenderState(D3DRS_ZENABLE,&z);
 auto match=[&](int i,UINT w,UINT h,D3DFORMAT fmt){IDirect3DBaseTexture9*x=nullptr;d->GetTexture(i,&x);D3DSURFACE_DESC l{};if(x&&x->GetType()==D3DRTYPE_TEXTURE)((Texture*)x)->GetLevelDesc(0,&l);drop(x);return l.Width==w&&l.Height==h&&l.Format==fmt;};
 if(!match(1,256,1,D3DFMT_A8R8G8B8))return dip(d,t,b,m,v,a,n);
 IDirect3DBaseTexture9*image=nullptr;d->GetTexture(0,&image);D3DSURFACE_DESC sd{};
 if(image&&image->GetType()==D3DRTYPE_TEXTURE)((Texture*)image)->GetLevelDesc(0,&sd);drop(image);
 if(sd.Format!=D3DFMT_A8||!sd.Width||!sd.Height)return dip(d,t,b,m,v,a,n);
 UINT side=sd.Width;
 static std::unordered_map<unsigned,unsigned> seen;
 unsigned k=id^(side<<16)^(src<<12)^(dst<<8)^(z<<6)^n;
 if(seen[k]++==0&&seen.size()<100)note("palette %08x side=%u blend=%u/%u z=%u v=%u n=%u",id,side,src,dst,z,v,n);
 if(dst==2||(!z&&dst!=6))return dip(d,t,b,m,v,a,n);
 DWORD write=0,alpha=0,atest=0,zw=0,ref=0;
 d->GetRenderState(D3DRS_COLORWRITEENABLE,&write);d->GetRenderState(D3DRS_ALPHABLENDENABLE,&alpha);
 d->GetRenderState(D3DRS_ALPHATESTENABLE,&atest);d->GetRenderState(D3DRS_ZWRITEENABLE,&zw);
 d->GetRenderState(D3DRS_ALPHAREF,&ref);
 auto sig=k+write*323+alpha*1029+atest*73+zw*89;
 if(seen[sig]++<2)note("draw %08x blend=%u/%u mask=%x alpha=%u test=%u ref=%u zwrite=%u",id,src,dst,write,alpha,atest,ref,zw);
 if(!(write&7))return dip(d,t,b,m,v,a,n);
 bool special=src!=5||dst!=6;
 if(special&&!(src==2&&dst==1)&&!(src==5&&dst==2))return dip(d,t,b,m,v,a,n);
  Surface*rt=nullptr;d->GetRenderTarget(0,&rt);
  if(rt&&n>2&&v==2*n&&side==2048){
    IDirect3DIndexBuffer9*ib=nullptr;d->GetIndices(&ib);D3DINDEXBUFFER_DESC desc{};
    if(ib)ib->GetDesc(&desc);UINT unit=desc.Format==D3DFMT_INDEX16?2:4;
    UINT first[32]={};void*ptr=nullptr;bool valid=false;
    if(ib&&SUCCEEDED(ib->Lock(a*unit,3*n*unit,&ptr,D3DLOCK_READONLY))){
     valid=true;for(UINT j=0;j<n/2;j++){UINT lo=~0u,hi=0,mask=0;
      for(UINT i=j*6;i<j*6+6;i++){UINT val=unit==2?((WORD*)ptr)[i]:((UINT*)ptr)[i];lo=std::min(lo,val);hi=std::max(hi,val);mask|=1u<<(val&3);}
      if(lo<m||hi>=m+v||hi-lo!=3||mask!=15){valid=false;break;}first[j]=lo;}
     ib->Unlock();}
    drop(ib);
    if(valid){HRESULT result=D3D_OK;for(UINT j=0;j<n/2;j++){
      if(!filter.run(d,rt,t,b,first[j],4,a+6*j,2,side,sd.Height,id,z))result=dip(d,t,b,first[j],4,a+6*j,2);
      if(FAILED(result))break;}
      drop(rt);return result;}
  }
  if(n!=2){drop(rt);return dip(d,t,b,m,v,a,n);}
  bool ok=rt&&filter.run(d,rt,t,b,m,v,a,n,side,sd.Height,id,z);drop(rt);
 if(seen[sig+31]++<3)note("result %08x blend=%u/%u filter=%d",id,src,dst,int(ok));if(ok)return D3D_OK;
 }
}
return dip(d,t,b,m,v,a,n);}
static HRESULT WINAPI hup(D*d,D3DPRIMITIVETYPE t,UINT n,const void*v,UINT st){return up(d,t,n,v,st);}
static HRESULT WINAPI hiup(D*d,D3DPRIMITIVETYPE t,UINT m,UINT v,UINT n,const void*i,D3DFORMAT fmt,const void*p,UINT st){return iup(d,t,m,v,n,i,fmt,p,st);}
static void templates(void**v){
 auto base=(BYTE*)GetModuleHandleA("d3d9.dll");
 auto pe=(IMAGE_NT_HEADERS*)(base+((IMAGE_DOS_HEADER*)base)->e_lfanew);
 auto limit=base+pe->OptionalHeader.SizeOfImage;
 for(auto p=base;p<limit;){
 MEMORY_BASIC_INFORMATION info{};if(!VirtualQuery(p,&info,sizeof info))break;
 auto next=(BYTE*)info.BaseAddress+info.RegionSize;
 if(info.State==MEM_COMMIT && !(info.Protect&(PAGE_NOACCESS|PAGE_GUARD)) ){
 for(auto q=(void**)p;(BYTE*)(q+83)<=std::min(next,limit);++q){
 if(q[0]==v[0]&&q[1]==v[1]&&q[2]==v[2]&&q[17]==v[17]&&q[82]==(void*)dip){
 patch(q+82,(void*)hdip);note("D3D9 device template updated");
 }
 }}
 p=next;
 }
}
// ---- display fix ---------------------------------------------------------
// The game always opens a framed 1920x1080 window first. Windows shrinks it to fit
// the screen, the back buffer takes that size (1920x1061 on a 1080p display), and
// the later switch to borderless fullscreen stretches it instead of rebuilding it.
static bool filterOn,displayFix;
static void fixSize(D3DPRESENT_PARAMETERS*p){
 if(displayFix&&p&&p->Windowed&&!p->BackBufferWidth&&!p->BackBufferHeight){p->BackBufferWidth=1920;p->BackBufferHeight=1080;}
}
// For exclusive fullscreen the game accepts only modes reported as exactly 60 Hz. When
// 1920x1080 is listed as 59 Hz (59.94) it settles for a smaller size such as 1680x1050.
static void fixMode(IDirect3DDevice9Ex*d,D3DPRESENT_PARAMETERS*p,D3DDISPLAYMODEEX*m){
 if(!displayFix||!p||!m||p->Windowed||(p->BackBufferWidth==1920&&p->BackBufferHeight==1080))return;
 IDirect3D9*base=nullptr;IDirect3D9Ex*f=nullptr;D3DDEVICE_CREATION_PARAMETERS c{};UINT best=0;
 if(SUCCEEDED(d->GetDirect3D(&base))&&SUCCEEDED(d->GetCreationParameters(&c))){
  static const GUID id={0x02177241,0x69FC,0x400C,{0x8F,0xF1,0x93,0xA4,0x4D,0xF6,0x86,0x1D}};
  if(SUCCEEDED(base->QueryInterface(id,(void**)&f))){
   D3DDISPLAYMODEFILTER filter{sizeof filter,m->Format,D3DSCANLINEORDERING_PROGRESSIVE};
   UINT n=f->GetAdapterModeCountEx(c.AdapterOrdinal,&filter);
   for(UINT i=0;i<n;i++){D3DDISPLAYMODEEX q{};q.Size=sizeof q;
    if(SUCCEEDED(f->EnumAdapterModesEx(c.AdapterOrdinal,&filter,i,&q))&&q.Width==1920&&q.Height==1080){note("mode 1920x1080 @%u",q.RefreshRate);if(q.RefreshRate<=60&&q.RefreshRate>best)best=q.RefreshRate;}}
  }}
 drop(f);drop(base);
 if(best<59)return; // the game runs at 60 fps, keep its choice
 note("exclusive mode %ux%u@%u replaced by 1920x1080@%u",p->BackBufferWidth,p->BackBufferHeight,m->RefreshRate,best);
 p->BackBufferWidth=m->Width=1920;p->BackBufferHeight=m->Height=1080;p->FullScreen_RefreshRateInHz=m->RefreshRate=best;
}
static HWND (WINAPI *createWindow)(DWORD,LPCWSTR,LPCWSTR,DWORD,int,int,int,int,HWND,HMENU,HINSTANCE,LPVOID);
static HWND WINAPI hwindow(DWORD ex,LPCWSTR cls,LPCWSTR name,DWORD style,int x,int y,int w,int h,HWND parent,HMENU menu,HINSTANCE inst,LPVOID arg){
 char path[MAX_PATH];snprintf(path,sizeof path,"%sSave\\bbconfigs.ini",gameDir);
 int saved=GetPrivateProfileIntA("GraphicsOption","iDisplayMode",0,path); // 0 window, 1 borderless, 2 exclusive
 if(!parent&&(saved==1||saved==2)){style=WS_POPUP|WS_VISIBLE;x=y=0;w=GetSystemMetrics(SM_CXSCREEN);h=GetSystemMetrics(SM_CYSCREEN);note("start window: borderless %dx%d (saved mode %d)",w,h,saved);}
 return createWindow(ex,cls,name,style,x,y,w,h,parent,menu,inst,arg);
}
// Release video memory before a mode change; it is rebuilt on the next sprite.
static HRESULT (WINAPI *reset)(D*,D3DPRESENT_PARAMETERS*);
static HRESULT (WINAPI *resetEx)(IDirect3DDevice9Ex*,D3DPRESENT_PARAMETERS*,D3DDISPLAYMODEEX*);
static HRESULT WINAPI hreset(D*d,D3DPRESENT_PARAMETERS*p){filter.reset();fixSize(p);return reset(d,p);}
static HRESULT WINAPI hresetEx(IDirect3DDevice9Ex*d,D3DPRESENT_PARAMETERS*p,D3DDISPLAYMODEEX*m){filter.reset();fixSize(p);fixMode(d,p,m);HRESULT hr=resetEx(d,p,m);note("reset %ux%u windowed=%d result=%08lx",p->BackBufferWidth,p->BackBufferHeight,(int)p->Windowed,hr);return hr;}
static HRESULT WINAPI make(IDirect3D9Ex*f,UINT a,D3DDEVTYPE t,HWND w,DWORD flags,D3DPRESENT_PARAMETERS*p,D3DDISPLAYMODEEX*mode,IDirect3DDevice9Ex**out){
 fixSize(p);HRESULT hr=device(f,a,t,w,flags,p,mode,out);if(SUCCEEDED(hr)&&!resetEx){auto v=vt(*out);
 #define SET(i,o,h) o=(decltype(o))patch(v+i,(void*)h)
 if(filterOn){SET(82,dip,hdip);templates(v);}SET(16,reset,hreset);SET(132,resetEx,hresetEx);note("device %ux%u",p->BackBufferWidth,p->BackBufferHeight);}
 return hr;}
static void loadChain();
static HRESULT WINAPI start(UINT ver,IDirect3D9Ex**o){loadChain();HRESULT hr=create(ver,o);if(SUCCEEDED(hr)&&!device){auto v=vt(*o);SET(20,device,make);note("factory");}return hr;}

// ---- dinput8 proxy -------------------------------------------------------
static char ini[MAX_PATH];
static HMODULE chain,sysInput;
static INIT_ONCE chainOnce=INIT_ONCE_STATIC_INIT,sysOnce=INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK openChain(PINIT_ONCE,void*,void**){
 char name[MAX_PATH],path[MAX_PATH];
 if(!GetPrivateProfileIntA("ChainLoad","Enabled",0,ini))return TRUE;
 GetPrivateProfileStringA("ChainLoad","DLL","",name,sizeof name,ini);
 if(!name[0]){note("chain load: no DLL set");return TRUE;}
 bool absolute=name[0]=='\\'||name[0]=='/'||(name[0]&&name[1]==':');
 if(snprintf(path,sizeof path,"%s%s",absolute?"":gameDir,name)>=(int)sizeof path){note("chain load: path too long");return TRUE;}
 HMODULE self=nullptr;GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCSTR)&openChain,&self);
 HMODULE m=LoadLibraryExA(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
 if(!m)note("chain load failed: %s (error %lu)",path,GetLastError());
 else if(m==self)note("chain load ignored: %s is this DLL",path);
 else{chain=m;note("chain loaded %s, DirectInput8Create: %s",path,GetProcAddress(m,"DirectInput8Create")?"used":"not exported, using system");}
 return TRUE;
}
static void loadChain(){InitOnceExecuteOnce(&chainOnce,openChain,nullptr,nullptr);}
static BOOL CALLBACK openSystem(PINIT_ONCE,void*,void**){
 char path[MAX_PATH];UINT n=GetSystemDirectoryA(path,MAX_PATH);
 if(n&&n<MAX_PATH-13){strcat(path,"\\dinput8.dll");sysInput=LoadLibraryA(path);}
 if(!sysInput)note("system dinput8.dll failed to load (error %lu)",GetLastError());
 return TRUE;
}
static FARPROC forward(const char* name){
 loadChain();FARPROC p=chain?GetProcAddress(chain,name):nullptr;if(p)return p;
 InitOnceExecuteOnce(&sysOnce,openSystem,nullptr,nullptr);return sysInput?GetProcAddress(sysInput,name):nullptr;
}
extern "C" HRESULT WINAPI DirectInput8Create(HINSTANCE h,DWORD ver,REFIID id,void** out,IUnknown* outer){
 auto p=(HRESULT(WINAPI*)(HINSTANCE,DWORD,REFIID,void**,IUnknown*))forward("DirectInput8Create");return p?p(h,ver,id,out,outer):E_FAIL;}
extern "C" HRESULT WINAPI DllCanUnloadNow(){return S_FALSE;}
extern "C" HRESULT WINAPI DllGetClassObject(REFCLSID c,REFIID id,void** out){
 auto p=(HRESULT(WINAPI*)(REFCLSID,REFIID,void**))forward("DllGetClassObject");return p?p(c,id,out):CLASS_E_CLASSNOTAVAILABLE;}
extern "C" HRESULT WINAPI DllRegisterServer(){auto p=(HRESULT(WINAPI*)())forward("DllRegisterServer");return p?p():E_FAIL;}
extern "C" HRESULT WINAPI DllUnregisterServer(){auto p=(HRESULT(WINAPI*)())forward("DllUnregisterServer");return p?p():E_FAIL;}
extern "C" const void* WINAPI GetdfDIJoystick(){auto p=(const void*(WINAPI*)())forward("GetdfDIJoystick");return p?p():nullptr;}

BOOL WINAPI DllMain(HINSTANCE mod,DWORD why,void*){
 if(why!=DLL_PROCESS_ATTACH)return TRUE;
 DisableThreadLibraryCalls(mod);
 DWORD len=GetModuleFileNameA(mod,gameDir,MAX_PATH);char* slash=len&&len<MAX_PATH?strrchr(gameDir,'\\'):nullptr;
 if(!slash||slash-gameDir>MAX_PATH-48){gameDir[0]=0;return TRUE;} // still a working proxy
 slash[1]=0;
 snprintf(ini,sizeof ini,"%sdinput8.ini",gameDir);
 if(GetPrivateProfileIntA("Filter","Log",0,ini)){char path[MAX_PATH];snprintf(path,sizeof path,"%sspritefilter.log",gameDir);logfile=fopen(path,"w");}
 findParts();
 filterOn=GetPrivateProfileIntA("Filter","Enabled",1,ini);
 if(filterOn)selectArchives();
 displayFix=GetPrivateProfileIntA("Display","FixFullscreen",1,ini);
 if(displayFix)if(auto slot=import("CreateWindowExW"))createWindow=(decltype(createWindow))patch(slot,(void*)hwindow);
 if(filterOn||displayFix)if(auto slot=import("Direct3DCreate9Ex"))create=(decltype(create))patch(slot,(void*)start);
 note("loaded, filter=%d display fix=%d",(int)filterOn,(int)displayFix);
 return TRUE;
}
