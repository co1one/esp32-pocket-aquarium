#include "../src/scene.h"
#include <cassert>
#include <vector>
int main(){aquarium::Scene s;std::vector<uint16_t> pixels(aquarium::W*aquarium::H);float x=s.fish[0].x;s.step(0.1f);assert(s.fish[0].x>x);for(int i=0;i<10000;i++)s.step(.1f);for(auto f:s.fish)assert(f.x>=18&&f.x<=302);s.draw(pixels.data());assert(pixels[0]!=pixels.back());}
