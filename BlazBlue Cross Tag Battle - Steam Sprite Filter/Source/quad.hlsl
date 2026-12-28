float4 rowX:register(c0),rowY:register(c1),rowZ:register(c2),invW:register(c3),invH:register(c4);
void quad(float3 pos:POSITION0,float2 st:TEXCOORD0,float4 col:COLOR0,out float4 p:POSITION0,out float2 uv:TEXCOORD0,out float4 color:COLOR0){
 float4 v=float4(pos,1);
 p=float4(2*(dot(v,rowX)-.5)*invW.x-1,1-2*(dot(v,rowY)-.5)*invH.x,dot(v,rowZ),1);
 uv=st*float2(1,-1);color=col;
}
