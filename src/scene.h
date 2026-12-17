#pragma once
#include <stdint.h>
namespace aquarium {
constexpr int W=320,H=240,N=6,MAX_FOOD=12;
struct Fish { float x,y,vx,phase,vy,hunger; uint16_t color; };
struct Food { float x,y; bool active; };
class Scene {
public:
 Fish fish[N]; Food food[MAX_FOOD]{}; float time=0; uint32_t meals=0;
 Scene(); void step(float dt); void draw(uint16_t* pixels) const;
 void setDaylight(float value);
 bool feed(float x,float y);
private:
 float daylight = 1.0f;
 float daylightTarget = 1.0f;
};
}
