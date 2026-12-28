#define SMAA_HLSL_3 1
#define SMAA_PRESET_ULTRA 1
float4 metrics : register(c0);
#define SMAA_RT_METRICS metrics
#include "SMAA.hlsl"
sampler2D image : register(s0);
sampler2D aux : register(s1);
sampler2D searchMap : register(s2);
// Include coverage in local contrast detection so dark hair and outlines are
// detected even where the transparent clear color has identical RGB.
float difference(float4 a, float4 b) {
    float4 d=abs(a-b);
    return max(max(d.r,d.g),max(d.b,d.a));
}
float4 edges(float2 uv:TEXCOORD0):COLOR0 {
    float4 o[3]; SMAAEdgeDetectionVS(uv,o);
    float4 c=tex2D(image,uv), l=tex2D(image,o[0].xy), t=tex2D(image,o[0].zw);
    float2 d=float2(difference(c,l),difference(c,t));
    float2 farD=float2(difference(c,tex2D(image,o[1].xy)),difference(c,tex2D(image,o[1].zw)));
    float2 back=float2(difference(c,tex2D(image,o[2].xy)),difference(c,tex2D(image,o[2].zw)));
    float2 local=max(max(farD,back),d);
    float2 e=step(SMAA_THRESHOLD,d)*step(max(local.x,local.y),SMAA_LOCAL_CONTRAST_ADAPTATION_FACTOR*d);
    return float4(e,0,0);
}
float4 weights(float2 uv:TEXCOORD0):COLOR0 {
    float2 pix;float4 o[3];SMAABlendingWeightCalculationVS(uv,pix,o);
    float4 w=SMAABlendingWeightCalculationPS(uv,pix,o,image,aux,searchMap,0); return w+0.65*w*saturate(1-2*w);
}
float4 composite(float2 uv:TEXCOORD0):COLOR0 {
    float4 o;SMAANeighborhoodBlendingVS(uv,o);
    return SMAANeighborhoodBlendingPS(uv,o,image,aux);
}
float4 straight(float2 uv:TEXCOORD0):COLOR0 {
    float4 c=tex2D(image,uv);
    clip(c.a-0.5/255.0);
    return float4(saturate(c.rgb/max(c.a,1.0/255.0)),c.a);
}
#include "fsr1.hlsl"
float4 atlasSize : register(c3); float4 rect : register(c1);
float4 tint : register(c2);
float4 decode(float2 uv:TEXCOORD0):COLOR0 {
 float2 pos=uv*metrics.zw+rect.xy;
 float i=tex2D(image,pos/atlasSize.xy).a;
 float4 c=tex2D(aux,float2(i*.99995,.5));
 if(i<.001 || any(pos<rect.xy+2) || any(pos>=rect.zw-2))return 0;
 return float4(c.rgb*c.a,c.a);
}
float4 fighter(float2 uv:TEXCOORD0,float4 vertex:COLOR0):COLOR0 {
 float2 local=(uv*atlasSize.xy+atlasSize.zw-rect.xy)*metrics.xy;
 float4 c=easu(local);
 clip(c.a-.5/255);
 return saturate(float4(c.rgb/c.a,c.a)*vertex+tint);
}



// Average actual premultiplied colors, never palette indices.
// rect.xy/zw are the unpadded source boundaries in atlas texels.
float4 fetchColor(float2 p){
 float index=tex2Dlod(image,float4((p+.5)/atlasSize.xy,0,0)).a;
 float4 c=tex2Dlod(aux,float4(index*.99995,.5,0,0));
 return float4(c.rgb*c.a,c.a)*step(.001,index);
}
float4 halfSprite(float2 uv:TEXCOORD0):COLOR0 {
 float2 dst=floor(uv*metrics.zw)-2;
 float2 p=rect.xy+2*dst;
 if(any(dst<0)||any(p>=rect.zw))return 0;
 float2 q=min(p+1,rect.zw-1);
 return .25*(fetchColor(p)+fetchColor(q)+fetchColor(float2(p.x,q.y))+fetchColor(float2(q.x,p.y)));
}
