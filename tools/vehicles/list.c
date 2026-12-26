#include "events.c"
int main(void){ fmt_install* in=fmt_install_open(DATA_DIR "/game"); events_load(in); for(const row* r=next("AIRiderVehicle",NULL);r;r=next("AIRiderVehicle",r)){ int id=integer(r,"AIVehicleId",-1), m=ai_model(id); printf("%d %d %d %s\n",id,type_of_model(m),m,factory_of(type_of_model(m))?factory_of(type_of_model(m)):"-"); } return 0; }
void say(const char*f,...){}
