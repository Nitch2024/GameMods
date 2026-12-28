#include <windows.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <initializer_list>
int main(){
 FILE* out=fopen("passes.h","w");
 for(auto entry:{"edges","weights","composite","straight","easu","rcas","decode","halfSprite","fighter","quad"}){
 ID3DBlob *bin=nullptr,*errors=nullptr;
 HRESULT hr=D3DCompileFromFile(entry[0]=='q'?L"quad.hlsl":L"passes.hlsl",nullptr,D3D_COMPILE_STANDARD_FILE_INCLUDE,entry,entry[0]=='q'?"vs_3_0":"ps_3_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&bin,&errors);
 if(errors){fprintf(stderr,"%s\n",(char*)errors->GetBufferPointer());errors->Release();}
 if(FAILED(hr))return 1;
 fprintf(out,"static const DWORD %sCode[]={",entry);
 for(unsigned k=0;k<bin->GetBufferSize()/4;k++)fprintf(out,"0x%08lx,",((DWORD*)bin->GetBufferPointer())[k]);
 fprintf(out,"};\n");printf("%s %u bytes\n",entry,(unsigned)bin->GetBufferSize());bin->Release();
 }
 fclose(out);
}





