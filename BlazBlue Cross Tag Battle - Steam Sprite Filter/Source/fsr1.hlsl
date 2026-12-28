// FidelityFX FSR 1 for D3D9 (see FSR-LICENSE.txt). Operate on premultiplied
// coverage to avoid color fringing where a fighter meets transparent pixels.
float4 tapAt(float2 pixel) {
    float4 t = tex2Dlod(image,float4((pixel+.5)*metrics.xy,0,0));
    return t; // SMAA input is already premultiplied
}
float lum(float4 s) { return dot(s.rgb,float3(.5,1,.5))+.25*s.a; }
float3 direction(float w,float up,float left,float mid,float right,float down) {
    float2 a=float2(left,up), b=float2(right,down);
    float2 grad=b-a;
    float2 rate=saturate(abs(grad)/max(max(abs(mid-a),abs(b-mid)),1e-6));
    return w*float3(grad,dot(rate,rate));
}
float kernel(float2 xy,float2 axis,float2 shape,float lobe) {
    float2 v=float2(dot(xy,axis),dot(xy,float2(-axis.y,axis.x)))*shape;
    float d=min(dot(v,v),rcp(lobe));
    float win=.4*d-1, sinc=lobe*d-1;
    return (1.5625*win*win-.5625)*sinc*sinc;
}
float4 easu(float2 uv:TEXCOORD0):COLOR0 {
    float2 p=uv*metrics.zw-.5, t=floor(p), f=p-t;
    float4 a=tapAt(t+float2(0,-1)),b=tapAt(t+float2(1,-1));
    float4 c=tapAt(t+float2(-1,0)),d=tapAt(t),e=tapAt(t+float2(1,0)),g=tapAt(t+float2(2,0));
    float4 h=tapAt(t+float2(-1,1)),i=tapAt(t+float2(0,1)),j=tapAt(t+1),k=tapAt(t+float2(2,1));
    float4 l=tapAt(t+float2(0,2)),m=tapAt(t+float2(1,2));
    float3 v=direction((1-f.x)*(1-f.y),lum(a),lum(c),lum(d),lum(e),lum(i))
            +direction(f.x*(1-f.y),lum(b),lum(d),lum(e),lum(g),lum(j))
            +direction((1-f.x)*f.y,lum(d),lum(h),lum(i),lum(j),lum(l))
            +direction(f.x*f.y,lum(e),lum(i),lum(j),lum(k),lum(m));
    float norm=dot(v.xy,v.xy);
    float2 axis=norm<1.0/32768.0 ? float2(1,0) : v.xy*rsqrt(norm);
    float strength=.25*v.z*v.z;
    float2 shape=lerp(float2(1,1),float2(rcp(max(abs(axis.x),abs(axis.y))),.5),strength);
    float lobe=lerp(.5,.21,strength);
    float4 total=0; float denom=0;
    #define ACC(X,Y,C) {float wt=kernel(float2(X,Y)-f,axis,shape,lobe);total+=wt*C;denom+=wt;}
    ACC(0,-1,a) ACC(1,-1,b)
    ACC(-1,0,c) ACC(0,0,d) ACC(1,0,e) ACC(2,0,g)
    ACC(-1,1,h) ACC(0,1,i) ACC(1,1,j) ACC(2,1,k)
    ACC(0,2,l) ACC(1,2,m)
    float4 color=clamp(total/max(denom,1e-5),min(min(d,e),min(i,j)),max(max(d,e),max(i,j)));
    return float4(min(color.rgb,color.a),color.a);
}
float4 rcas(float2 uv:TEXCOORD0):COLOR0 {
    float2 dx=float2(metrics.x,0),dy=float2(0,metrics.y);
    float4 mid=tex2D(image,uv);
    float4 u=tex2D(image,uv-dy),d=tex2D(image,uv+dy),l=tex2D(image,uv-dx),r=tex2D(image,uv+dx);
    clip(mid.a-.5/255);
    float3 lo=min(min(u.rgb,d.rgb),min(l.rgb,r.rgb));
    float3 hi=max(max(u.rgb,d.rgb),max(l.rgb,r.rgb));
    float3 limit=max(-lo/max(4*hi,.0009765625),(1-hi)/min(4*lo-4,-.0009765625));
    float4 levels=float4(lum(u),lum(d),lum(l),lum(r));
    float2 high=max(levels.xy,levels.zw),low=min(levels.xy,levels.zw);
    float y=lum(mid);
    float range=max(y,max(high.x,high.y))-min(y,min(low.x,low.y));
    float noise=saturate(abs(dot(levels,.25)-y)/max(range,.0009765625));
    float w=clamp(max(limit.r,max(limit.g,limit.b)),-.1875,0)*.5*(1-.5*noise);
    float3 result=(mid.rgb+w*(u.rgb+d.rgb+l.rgb+r.rgb))/(1+4*w);
    return float4(clamp(result,0,mid.a),mid.a);
}
