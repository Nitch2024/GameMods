// FidelityFX FSR 1 for GLSL (see FSR-LICENSE.txt). Works on premultiplied color
// to avoid fringes where a fighter meets transparent pixels. EASU and RCAS run
// together in the draw that puts the sprite on screen.
uniform sampler2D A;
in vec2 uv;
out vec4 color;

vec4 tapAt(vec2 p){return texelFetch(A,clamp(ivec2(p),ivec2(0),textureSize(A,0)-1),0);}
float lum(vec4 s){return dot(s.rgb,vec3(.5,1.,.5))+.25*s.a;}
vec3 direction(float w,float up,float left,float mid,float right,float down){
 vec2 a=vec2(left,up),b=vec2(right,down),grad=b-a;
 vec2 rate=clamp(abs(grad)/max(max(abs(mid-a),abs(b-mid)),1e-6),0.,1.);
 return w*vec3(grad,dot(rate,rate));
}
float lanczos(vec2 xy,vec2 axis,vec2 shape,float lobe){
 vec2 v=vec2(dot(xy,axis),dot(xy,vec2(-axis.y,axis.x)))*shape;
 float d=min(dot(v,v),1./lobe);
 float win=.4*d-1.,sinc=lobe*d-1.;
 return (1.5625*win*win-.5625)*sinc*sinc;
}
vec4 easu(vec2 at){
 vec2 p=at*vec2(textureSize(A,0))-.5,t=floor(p),f=p-t;
 vec4 a=tapAt(t+vec2(0,-1)),b=tapAt(t+vec2(1,-1));
 vec4 c=tapAt(t+vec2(-1,0)),d=tapAt(t),e=tapAt(t+vec2(1,0)),g=tapAt(t+vec2(2,0));
 vec4 h=tapAt(t+vec2(-1,1)),i=tapAt(t+vec2(0,1)),j=tapAt(t+vec2(1,1)),k=tapAt(t+vec2(2,1));
 vec4 l=tapAt(t+vec2(0,2)),m=tapAt(t+vec2(1,2));
 vec3 v=direction((1.-f.x)*(1.-f.y),lum(a),lum(c),lum(d),lum(e),lum(i))
       +direction(f.x*(1.-f.y),lum(b),lum(d),lum(e),lum(g),lum(j))
       +direction((1.-f.x)*f.y,lum(d),lum(h),lum(i),lum(j),lum(l))
       +direction(f.x*f.y,lum(e),lum(i),lum(j),lum(k),lum(m));
 float norm=dot(v.xy,v.xy);
 vec2 axis=norm<1./32768.?vec2(1,0):v.xy*inversesqrt(norm);
 float strength=.25*v.z*v.z;
 vec2 shape=mix(vec2(1),vec2(1./max(abs(axis.x),abs(axis.y)),.5),strength);
 float lobe=mix(.5,.21,strength);
 vec4 total=vec4(0);float denom=0.;
#define ACC(X,Y,C) {float w=lanczos(vec2(X,Y)-f,axis,shape,lobe);total+=w*C;denom+=w;}
 ACC(0,-1,a) ACC(1,-1,b)
 ACC(-1,0,c) ACC(0,0,d) ACC(1,0,e) ACC(2,0,g)
 ACC(-1,1,h) ACC(0,1,i) ACC(1,1,j) ACC(2,1,k)
 ACC(0,2,l) ACC(1,2,m)
 vec4 o=clamp(total/max(denom,1e-5),min(min(d,e),min(i,j)),max(max(d,e),max(i,j)));
 return vec4(min(o.rgb,o.aaa),o.a);
}
void main(){
 vec2 dx=dFdx(uv),dy=dFdy(uv);
 vec4 mid=easu(uv);
 vec4 u=easu(uv-dy),d=easu(uv+dy),l=easu(uv-dx),r=easu(uv+dx);
 vec3 lo=min(min(u.rgb,d.rgb),min(l.rgb,r.rgb)),hi=max(max(u.rgb,d.rgb),max(l.rgb,r.rgb));
 vec3 limit=max(-lo/max(4.*hi,1./1024.),(1.-hi)/min(4.*lo-4.,-1./1024.));
 vec4 levels=vec4(lum(u),lum(d),lum(l),lum(r));
 float y=lum(mid),top=max(max(levels.x,levels.y),max(levels.z,levels.w)),low=min(min(levels.x,levels.y),min(levels.z,levels.w));
 float noise=clamp(abs(dot(levels,vec4(.25))-y)/max(max(y,top)-min(y,low),1./1024.),0.,1.);
 float w=clamp(max(limit.r,max(limit.g,limit.b)),-.1875,0.)*.55*(1.-.5*noise);
 vec3 pix=(mid.rgb+w*(u.rgb+d.rgb+l.rgb+r.rgb))/(1.+4.*w);
 color=vec4(clamp(pix/max(mid.a,1./255.),0.,1.),mid.a);
}
