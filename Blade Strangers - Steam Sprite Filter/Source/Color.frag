uniform sampler2D A,B;
uniform vec4 M,D,fog,region;
uniform int alphaTexture;
in vec4 vertexColor;
in float fogAmount;
out vec4 color;
void main(){
 ivec2 src=ivec2(gl_FragCoord.xy)+ivec2(region.xy)-4;
 vec4 c=texelFetch(A,src,0);
 if(alphaTexture!=0)c.a*=textureLod(B,(vec2(src)+.5)/vec2(textureSize(A,0)),0.).x;
 c*=vertexColor*M;
 c.rgb=mix(c.rgb+D.rgb,fog.rgb,fog.a*fogAmount);
 c=clamp(c,0.,1.);
 color=vec4(c.rgb*c.a,c.a);
}
