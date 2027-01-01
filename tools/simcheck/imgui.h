#pragma once
#include <cfloat>
struct ImVec2{float x,y;ImVec2(){}ImVec2(float,float){}};struct ImVec4{float x,y,z,w;ImVec4(){}ImVec4(float,float,float,float){}explicit ImVec4(const ImVec2&){}};
typedef unsigned int ImU32,ImGuiID;typedef int ImGuiWindowFlags,ImGuiTableFlags,ImGuiCond,ImGuiCol,ImGuiStyleVar;typedef void*ImTextureID;
struct ImGuiListClipper{int DisplayStart,DisplayEnd;void Begin(int,float=-1.0f);bool Step();void End();};
