layout(location=0) in vec3 pos;
layout(location=1) in vec4 tint;
layout(location=2) in vec2 gameUV;
uniform mat4 mvp,world;
uniform vec4 region,extent,param,camera;
out vec2 uv;
out vec4 vertexColor;
out float fogAmount;
void main(){
 vec4 clip=mvp*vec4(pos,1.);
 uv=(floor(gameUV*region.zw+.5)-region.xy+4.)/extent.xy;
 vertexColor=tint;
 // Same distance fog as the game's sprite shader.
 fogAmount=0.;
 if(param.y>.1){float f=min(1.,length((world*vec4(pos,1.)).xyz-camera.xyz)/param.y);fogAmount=f*f;}
#ifdef NATIVE
 gl_Position=vec4(2.*uv-1.,0.,1.);
#else
 gl_Position=clip;
#endif
}
