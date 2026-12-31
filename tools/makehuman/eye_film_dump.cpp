#include "ColonySim/BodyLife.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Weather.h"
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
using namespace colony;
// one actor, a script by name; prints the pose at 24 fps
int main(int n,char**a){
 auto db=std::make_shared<DefDatabase>(); std::vector<std::string> e; DefDatabase::loadDirectory(COLONY_DATA_DIR,*db,e);
 SimSettings st; st.seed=5; st.mapSize=64; st.flatMap=true; st.startSecond=12*3600; Sim sim(st,db); sim.weather().force("Clear",48.0);
 BodyLife life(BodyLifeRules::read(*db)); Snapshot snap; std::vector<BodyLifeBody> b;
 auto add=[&](float x,float y){BodyLifeBody q; q.id=sim.things().spawn("Human",CellPos{(int)x,(int)y,0}); q.x=x;q.y=y; b.push_back(q);};
 int skip=atoi(a[2]); for(int i=0;i<skip;++i) add(5.5f+i,60.5f);
 size_t me=b.size(); add(20.5f,20.5f); size_t o=b.size(); add(atof(a[3]),atof(a[4])); sim.writeSnapshot(snap); for(auto&q:b) q.z=snap.find(q.id)->z;
 float secs=atof(a[5]); const char* mode=a[1]; b[o].eyeM=1.62f; auto& V=*const_cast<ThingView*>(snap.find(b[me].id));
 const float fps=24; int sub=5;
 for(int f=0;f<(int)(secs*fps);++f){ float t=f/fps;
  if(!strcmp(mode,"talk")) V.talkWith=t>0.8f? b[o].id:kNoEntity;
  if(!strcmp(mode,"walk")){ if(f==0){b[o].vy=1.35f;} }
  if(!strcmp(mode,"bang")&&f==(int)(1.6f*fps)) life.bang(b[me].x+4,b[me].y-5,b[me].z+1.2f,30,1.0f);
  auto& me_=b[me]; me_.clipYaw=1.3f*std::sin(t*1.1f+skip)+.6f*std::sin(t*2.3f); me_.clipPitch=.9f*std::sin(t*1.7f+1)-.5f*std::sin(t*.8f);
  for(int k=0;k<sub;++k){ for(auto&q:b){q.x+=q.vx/fps/sub;q.y+=q.vy/fps/sub;} life.update(sim,snap,b,1/fps/sub);}
  const auto&p=*life.poseOf(b[me].id); printf("%d,%s,%.2f,%.2f,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%.2f,%.2f,%.2f\n",f,lookWhyName(life.whyOf(b[me].id)),p.headYaw+me_.clipYaw,p.headPitch+me_.clipPitch,p.eyeYaw,p.eyePitch,p.eyeVerge,p.lidShut,p.lidWide,p.pupilFear,p.lean,p.duck,p.breath);
 }}
