#pragma once
#include <stdint.h>
namespace aquarium {
constexpr int W=320,H=240,N=6;
struct Fish { float x,y,vx,phase; uint16_t color; };
class Scene {
public:
 Fish fish[N]; float time=0;
 Scene(); void step(float dt); void draw(uint16_t* pixels) const;
};
}
