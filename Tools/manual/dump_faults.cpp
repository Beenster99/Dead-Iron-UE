#include "Fix/Faults.h"
#include "Fix/Diagnosis.h"
#include "Fix/FixSpec.h"
#include "Vehicle/VehicleSpec.h"
#include <cstdio>
using namespace DeadIronFix; using namespace DeadIronSim;
static std::string esc(const char*s){std::string o; if(!s) return o; for(;*s;++s){ if(*s=='"'||*s=='\\') o+='\\'; if(*s=='\n'){o+="\\n";continue;} o+=*s;} return o;}
int main(int argc,char**argv){
  std::string kind=argc>1?argv[1]:"scout";
  VehicleSpec Spec; std::string E;
  if(!VehicleSpec::LoadFile("Data/Sim/Vehicles/"+kind+".json",Spec,&E)){fprintf(stderr,"%s\n",E.c_str());return 1;}
  printf("{\"faults\":[\n"); bool first=true;
  for(const FaultDef&F:Faults()){
    printf("%s{\"id\":\"%s\",\"system\":%d,\"slot\":\"%s\",\"needs\":%d,\"what\":\"%s\",\"modelled\":%s,\"applies\":%s}\n",first?"":",",F.Id,(int)F.System,F.Slot?F.Slot:"",F.Needs,esc(F.What).c_str(),F.bModelled?"true":"false",FaultApplies(F,Spec)?"true":"false"); first=false;}
  printf("],\"diagnoses\":[\n"); first=true;
  for(const Diagnosis&D:Diagnoses()){
    printf("%s{\"fault\":\"%s\",\"name\":\"%s\",\"topic\":\"%s\",\"order\":%d,\"symptom\":\"%s\",\"cheat\":\"%s\",\"steps\":[",first?"":",",D.Fault,esc(D.Name).c_str(),D.Topic,D.Order,esc(D.Symptom).c_str(),esc(D.Cheat).c_str());
    for(size_t i=0;i<D.Steps.size();++i) printf("%s\"%s\"",i?",":"",esc(D.Steps[i]).c_str());
    printf("]}\n"); first=false;}
  printf("]}\n");
}
