#include "../src/scene.h"
#include <cstdio>
#include <vector>
int main(){aquarium::Scene s;std::vector<uint16_t> p(aquarium::W*aquarium::H);for(int i=0;i<100;i++)s.step(.033f);s.draw(p.data());FILE *f=fopen("preview/prototype.ppm","wb");if(!f)return 1;fprintf(f,"P6\n320 240\n255\n");for(auto c:p){unsigned char rgb[]={static_cast<unsigned char>(((c>>11)&31)*255/31),static_cast<unsigned char>(((c>>5)&63)*255/63),static_cast<unsigned char>((c&31)*255/31)};fwrite(rgb,1,3,f);}return fclose(f);}
