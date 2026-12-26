#include "ColonySim/Defs.h"
#include "ColonySim/PlantLibrary.h"
#include <iostream>
using namespace colony;
int main(){DefDatabase db;std::vector<std::string> e;DefDatabase::loadDirectory("/home/user/rim3d/data",db,e);auto L=PlantLibrary::from(db);
std::string d;PlantSite s;float x,y,h;int a;unsigned long long seed;
while(std::cin>>d>>s.tempC>>s.rainMm>>s.wet>>s.fertility>>s.shade>>s.salt>>s.altitudeM>>x>>y>>a>>seed>>h){auto p=L.pick(d,s,x,y,PlantAge(a),seed,h);
if(!p.valid()){std::cout<<"-\n";continue;}auto&m=L.models()[p.model];auto&q=L.species()[p.species];std::cout<<q.id<<' '<<m.mesh<<' '<<p.scale<<' '<<int(q.attach)<<' '<<m.heightM<<' '<<m.radiusM<<'\n';}}
