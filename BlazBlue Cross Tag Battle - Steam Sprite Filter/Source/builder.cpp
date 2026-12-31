// Archive builder for the Steam build. Reads the encrypted files in asset\,
// merges missing 2x poses (reduced to 1x) into the 1x sets, and writes the
// sets that gained poses into spritefilter\ under the same names. Sets that
// are already complete are left out: the game's own file is used.
// The game's files are only read. Run it from the game folder.
#include <vector>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <mutex>
#include <atomic>
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
using B=unsigned char;
#include "crypt.h"
int reduce(std::vector<B>& b){unsigned n=b.size();if(n<1088)return 2; auto h=(unsigned*)b.data();unsigned w=h[8],ymax=h[9];if(h[6]!=536936705||h[7]!=32||h[3]!=256||w>4096||ymax>4096||!w||!ymax)return 3;
 std::vector<B> a(w*ymax);unsigned k=0;
 for(unsigned j=1088;j+1<n;j+=2){if(k+b[j+1]>a.size())return 4;std::fill_n(a.data()+k,b[j+1],b[j]);k+=b[j+1];}
 if(k!=a.size())return 5;
 h[4]=(h[4]+1)/2;h[5]=(h[5]+1)/2;h[8]=(w+1)/2;h[9]=(ymax+1)/2;h[10]/=2;h[11]/=2;
 b.resize(1088);int prev=-1;
 for(unsigned y=0;y<ymax;y+=2)for(unsigned x=0;x<w;x+=2){
 unsigned x1=std::min(w-1,x+1),y1=std::min(ymax-1,y+1);
 B v[]={a[y*w+x],a[y*w+x1],a[y1*w+x],a[y1*w+x1]};
 B c=v[0];
 if(v[0]!=v[1]||v[0]!=v[2]||v[0]!=v[3]){
 // Preserve palette swaps. Select the source index nearest the premultiplied box average.
 int best=2147483647;int sum[4]={};
 for(B t:v){auto p=b.data()+64+t*4;for(int j=0;j<3;j++)sum[j]+=p[j]*p[3]/255;sum[3]+=p[3];}
 for(B t:v){auto p=b.data()+64+t*4;int err=0;
 for(int j=0;j<4;j++){int z=4*(j==3?p[3]:p[j]*p[3]/255)-sum[j];err+=z*z*(j==3?4:1);}
 if(err<best){best=err;c=t;}}
 }
 if(c==prev&&b.back()<255)b.back()++;else{b.push_back(c);b.push_back(1);prev=c;}
 }
 ((unsigned*)b.data())[2]=b.size();return 0;}
namespace fs=std::filesystem;
using Bytes=std::vector<B>;
using Files=std::map<std::string,Bytes>;
using Names=std::map<std::string,std::string>;
void check(bool b){if(!b)throw std::runtime_error("Invalid archive or sprite");}
unsigned get(const Bytes& a,size_t i){check(i+4<=a.size());unsigned v;memcpy(&v,&a[i],4);return v;}
void put(Bytes& a,size_t i,unsigned v){check(i+4<=a.size());memcpy(&a[i],&v,4);}
Bytes load(const fs::path& assets,const std::string& virt){
 auto name=assetName(virt);auto p=assets/name;
 if(!fs::exists(p))throw std::runtime_error("Missing "+virt+" ("+name+")");
 std::ifstream in(p,std::ios::binary);Bytes a(fs::file_size(p));check(bool(in.read((char*)a.data(),a.size())));
 crypt(a.data(),a.size(),name);check(a.size()>=32&&!memcmp(a.data(),"FPAC",4));return a;
}
Files unpack(const Bytes& a,Names& spelling,unsigned* width=nullptr){
 Files files;
 unsigned start=get(a,4),n=get(a,12),l=get(a,20);if(width)*width=l;if(!n)return files;
 check(start<=a.size()&&start>=32&&l<=512&&(start-32)/n>=l+12);
 for(unsigned i=0;i<n;i++){
 size_t j=32+i*((start-32)/n);std::string name((char*)&a[j],l);name.resize(strlen(name.c_str()));
 std::string key=name;for(char& c:key)if(c>='A'&&c<='Z')c+=32;
 spelling.emplace(key,name);
 size_t off=size_t(start)+get(a,j+l+4),len=get(a,j+l+8);check(off+len<=a.size());
 files.emplace(key,Bytes(a.begin()+off,a.begin()+off+len));
 }check(files.size()==n);return files;
}
Bytes pack(const Files& files,const Names& spelling,unsigned width){
 for(auto& f:files)width=std::max(width,unsigned((f.first.size()+4)/4*4));
 size_t stride=(width+28)/16*16,start=32+stride*files.size();Bytes a(start);
 memcpy(a.data(),"FPAC",4);put(a,4,start);put(a,12,files.size());put(a,16,1);put(a,20,width);
 unsigned i=0;for(auto& f:files){
 size_t pos=32+i*stride;memcpy(&a[pos],spelling.at(f.first).data(),f.first.size());
 put(a,pos+width,i++);put(a,pos+width+4,a.size()-start);put(a,pos+width+8,f.second.size());
 a.insert(a.end(),f.second.begin(),f.second.end());a.resize((a.size()+15)/16*16);
 }
 put(a,8,a.size());a.resize(a.size()+16);return a; // shipped archives carry 16 bytes after the pack
}
void save(const fs::path& dest,const std::string& virt,Bytes a){
 auto name=assetName(virt);auto out=dest/name,part=dest/(name+".part");crypt(a.data(),a.size(),name);
 // Written under a temporary name, so an interrupted run never leaves a broken archive.
 std::ofstream o(part,std::ios::binary);o.write((char*)a.data(),a.size());o.close();
 if(!o){std::error_code e;fs::remove(part,e);throw std::runtime_error("Cannot write to the spritefilter folder. Is the disk full?");}
 fs::rename(part,out);
}
struct Job{std::string id;bool img;};
std::string build(const fs::path& assets,const fs::path& dest,const Job& job){
 std::string file="char_"+job.id+(job.img?"_img.pac":"_vri.pac");
 Names spelling;unsigned low=0,high=0;auto source=load(assets,"data/char/"+file);
 auto files=unpack(source,spelling,&low);auto hi=unpack(load(assets,"data/char2x/"+file),spelling,&high);
 Names exSpelling;auto extra=unpack(load(assets,"data/char2x_add_ex/"+file),exSpelling);
 // Every supplemental image already exists in the 1x set. Only gradient layers
 // (not palette sprites, which would be drawn at 2x) go into the supplement.
 Files keep;if(!job.img)for(auto& f:extra){auto& e=f.second;if(!(get(e,32)&&get(e,36)&&get(e,24)==536936705&&get(e,28)==32))keep.insert(f);}
 Bytes supplement=pack(keep,exSpelling,4);
 if(job.img){auto ex=unpack(load(assets,"data/char2x_add_ex/"+file),spelling);for(auto& f:ex)hi[f.first]=std::move(f.second);}
 size_t old=files.size();
 for(auto& f:hi)if(!files.count(f.first)){
 auto& b=f.second;
 if(job.img||(get(b,32)&&get(b,36)&&get(b,24)==536936705&&get(b,28)==32)){int e=reduce(b);if(e)throw std::runtime_error(file+": "+f.first+" reduce error "+std::to_string(e));}
 files.emplace(f.first,std::move(b));
 }
 size_t added=files.size()-old;
 if(added)save(dest,"data/char/"+file,pack(files,spelling,job.img?(old?low:high):0));
 save(dest,"data/char_add_ex/"+file,std::move(supplement)); // last: marks this set as complete
 return file+" 1x="+std::to_string(old)+" added="+std::to_string(added);
}
const char fighters[]=
 "baz bce bes bha bhz biz bjb bjn bma bmk bno bnt bny bph bpt "
 "brc brg bsu btg pad pag pak pbc pce pel pka pku pla pmi pna "
 "pyo pyu uak uca ugo uhi uhy uli ume umi uor use uva uwa uyu ";
int run(){
 wchar_t self[32768];GetModuleFileNameW(nullptr,self,32768);
 fs::path game=fs::path(self).parent_path(),assets=game/"asset",dest=game/"spritefilter";
 if(!fs::exists(game/"BBTAG.exe")||!fs::is_directory(assets)){std::cerr<<"Put BuildSprites.exe in the game folder, next to BBTAG.exe.\n";return 2;}
 fs::create_directory(dest);std::vector<Job> jobs;
 for(size_t i=0;i+3<sizeof fighters;i+=4){std::string id(fighters+i,3);jobs.push_back({id,true});jobs.push_back({id,false});}
 auto marker=[&](const Job& j){std::string file="char_"+j.id+(j.img?"_img.pac":"_vri.pac");
  return dest/assetName("data/char_add_ex/"+file);};
 std::mutex m;std::atomic<size_t> next{0};std::atomic<bool> bad{false};size_t done=0;
 // Each worker can hold a few hundred MB of sprites, so keep the pool small.
 unsigned n=std::max(1u,std::min(4u,std::thread::hardware_concurrency()/2));std::vector<std::thread> pool;
 for(unsigned t=0;t<n;t++)pool.emplace_back([&]{
  for(size_t i;!bad&&(i=next++)<jobs.size();)try{
   std::string s=fs::exists(marker(jobs[i]))?"already built":build(assets,dest,jobs[i]);
   std::lock_guard<std::mutex> l(m);std::cout<<++done<<"/90 "<<s<<std::endl;
  }catch(const std::exception& e){bad=true;std::lock_guard<std::mutex> l(m);std::cerr<<e.what()<<std::endl;}
 });
 for(auto& t:pool)t.join();
 std::cout<<(bad?"Failed. The game's own files are unchanged.\n":"Done. Start the game from Steam.\n");
 return bad?1:0;
}
int wmain(){
 int r;try{r=run();}catch(const std::exception& e){std::cerr<<e.what()<<"\n";r=1;}
 // Keep the window open when started by double-click.
 DWORD pid;if(GetConsoleProcessList(&pid,1)==1){std::cout<<"Press Enter to close.";std::cin.get();}
 return r;
}
