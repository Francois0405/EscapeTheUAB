#include "src/platform/android/QuestControllerGuide.h"
#include <array>
#include <cmath>
#include <vector>

namespace entornvgi::platform::android {
namespace {
constexpr char kVertex[] = R"(#version 300 es
layout(location=0) in vec3 p; layout(location=1) in vec4 c;
uniform mat4 vp; out vec4 color;
void main(){ gl_Position=vp*vec4(p,1.0); color=c; }
)";
constexpr char kFragment[] = R"(#version 300 es
precision mediump float; in vec4 color; out vec4 outColor;
void main(){ outColor=color; }
)";
GLuint Compile(GLenum type,const char* src){ GLuint s=glCreateShader(type); glShaderSource(s,1,&src,nullptr); glCompileShader(s); GLint ok=0; glGetShaderiv(s,GL_COMPILE_STATUS,&ok); if(ok) return s; glDeleteShader(s); return 0; }
using Color=glm::vec4;
void Ellipsoid(std::vector<float>& out,const glm::mat4& world,glm::vec3 center,glm::vec3 scale,Color color){
	constexpr int slices=10,stacks=6;
	auto point=[&](int x,int y){ float u=float(x)/slices*6.28318530718f,v=-1.57079632679f+float(y)/stacks*3.14159265359f; glm::vec3 q=world*glm::vec4(center+glm::vec3(std::cos(v)*std::cos(u)*scale.x,std::sin(v)*scale.y,std::cos(v)*std::sin(u)*scale.z),1); return std::array<float,7>{q.x,q.y,q.z,color.r,color.g,color.b,color.a}; };
	for(int y=0;y<stacks;++y) for(int x=0;x<slices;++x){ auto a=point(x,y),b=point(x+1,y),c=point(x+1,y+1),d=point(x,y+1); for(const auto* v:{&a,&b,&c,&a,&c,&d}) out.insert(out.end(),v->begin(),v->end()); }
}
}
bool QuestControllerGuide::EnsureResources(){
	if(program_) return true; if(failed_) return false;
	GLuint vs=Compile(GL_VERTEX_SHADER,kVertex),fs=Compile(GL_FRAGMENT_SHADER,kFragment); if(!vs||!fs){if(vs)glDeleteShader(vs);if(fs)glDeleteShader(fs);failed_=true;return false;}
	program_=glCreateProgram();glAttachShader(program_,vs);glAttachShader(program_,fs);glLinkProgram(program_);glDeleteShader(vs);glDeleteShader(fs);GLint ok=0;glGetProgramiv(program_,GL_LINK_STATUS,&ok);if(!ok){glDeleteProgram(program_);program_=0;failed_=true;return false;}
	viewProjectionLocation_=glGetUniformLocation(program_,"vp");glGenVertexArrays(1,&vao_);glGenBuffers(1,&vbo_);glBindVertexArray(vao_);glBindBuffer(GL_ARRAY_BUFFER,vbo_);glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,7*sizeof(float),nullptr);glEnableVertexAttribArray(1);glVertexAttribPointer(1,4,GL_FLOAT,GL_FALSE,7*sizeof(float),reinterpret_cast<void*>(3*sizeof(float)));glBindVertexArray(0);return true;
}
void QuestControllerGuide::Draw(const glm::mat4& vp,const std::array<glm::mat4,2>& poses,const std::array<bool,2>& tracked,int step){
	if((!tracked[0]&&!tracked[1])||!EnsureResources())return; std::vector<float> v;v.reserve(18000);
	const Color shell(.20f,.23f,.26f,1),grip(.09f,.105f,.12f,1),muted(.31f,.34f,.36f,1),hi(1,.72f,.20f,1);
	for(int side=0;side<2;++side){if(!tracked[side])continue;float m=side==0?-1.f:1.f;const auto& p=poses[side];
		Ellipsoid(v,p,{0,.012f,0},{.050f,.027f,.052f},shell); Ellipsoid(v,p,{0,-.062f,.008f},{.025f,.066f,.022f},grip);
		Ellipsoid(v,p,{m*.025f,.027f,-.030f},{.020f,.009f,.020f},muted); Ellipsoid(v,p,{m*.025f,.035f,-.030f},{.010f,.006f,.010f},(step==0&&side==0)||(step==1&&side==1)?hi:muted);
		for(int n=0;n<2;++n)for(int b=0;b<2;++b){bool active=(step==2||step==4||step==5)&&side==1&&n==0&&b==0;Ellipsoid(v,p,{m*(.012f+.021f*n),.032f,.018f+.020f*b},{.008f,.006f,.008f},active?hi:muted);}
		Ellipsoid(v,p,{0,.030f,.054f},{.030f,.010f,.012f},(step==2||step==4||step==5)&&side==1?hi:muted);
		Ellipsoid(v,p,{m*.043f,-.005f,.004f},{.012f,.021f,.023f},step==3&&side==1?hi:grip);
		if(side==0)Ellipsoid(v,p,{-.025f,.029f,.010f},{.009f,.005f,.009f},muted);
	}
	if(v.empty())return;glUseProgram(program_);glUniformMatrix4fv(viewProjectionLocation_,1,GL_FALSE,&vp[0][0]);glBindVertexArray(vao_);glBindBuffer(GL_ARRAY_BUFFER,vbo_);glBufferData(GL_ARRAY_BUFFER,GLsizeiptr(v.size()*sizeof(float)),v.data(),GL_STREAM_DRAW);glEnable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);glDrawArrays(GL_TRIANGLES,0,GLsizei(v.size()/7));glBindVertexArray(0);
}
void QuestControllerGuide::Release(){if(vbo_){glDeleteBuffers(1,&vbo_);vbo_=0;}if(vao_){glDeleteVertexArrays(1,&vao_);vao_=0;}if(program_){glDeleteProgram(program_);program_=0;}}
} // namespace entornvgi::platform::android
