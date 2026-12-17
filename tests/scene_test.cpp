#include "../src/scene.h"
#include <cassert>
#include <cmath>
#include <vector>
int main(){using namespace aquarium;Scene s;std::vector<uint16_t> pixels(W*H);float x=s.fish[0].x;s.step(.1f);assert(s.fish[0].x>x);assert(!s.feed(-1,10));for(int i=0;i<MAX_FOOD;i++)assert(s.feed(100,20));assert(!s.feed(100,20));float time=s.time;s.step(NAN);assert(s.time==time);for(int i=0;i<10000;i++)s.step(.1f);for(auto f:s.fish){assert(f.x>=18&&f.x<=302);assert(f.y>=35&&f.y<=195);assert(std::isfinite(f.x));}s.draw(pixels.data());assert(pixels[0]!=pixels.back());Scene eating;float hunger=eating.fish[0].hunger;assert(eating.feed(eating.fish[0].x,eating.fish[0].y));eating.step(.01f);assert(!eating.food[0].active);assert(eating.fish[0].hunger<hunger);}
