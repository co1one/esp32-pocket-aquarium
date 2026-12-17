#include "scene.h"
#include <math.h>
namespace aquarium {
static uint16_t rgb(int r,int g,int b){return ((r>>3)<<11)|((g>>2)<<5)|(b>>3);}
Scene::Scene(){const uint16_t colors[]={0xfaa9,0xff58,0x5e7c,0xed7b,0xcdf8,0xfe94};for(int i=0;i<N;i++)fish[i]={float(30+i*46),float(75+(i%3)*37),float(i%2? -12-i:12+i),float(i),colors[i]};}
void Scene::step(float dt){if(dt<0) return;if(dt>0.1f)dt=0.1f;time+=dt;for(auto &f:fish){f.phase+=dt*3;f.x+=f.vx*dt;f.y+=sinf(f.phase*.3f)*dt*2;if(f.x<18){f.x=18;f.vx=fabsf(f.vx);}if(f.x>302){f.x=302;f.vx=-fabsf(f.vx);}}}
static void rect(uint16_t*p,int x,int y,int w,int h,uint16_t c){for(int j=y;j<y+h;j++)for(int i=x;i<x+w;i++)if(i>=0&&i<W&&j>=0&&j<H)p[j*W+i]=c;}
void Scene::draw(uint16_t*p)const{for(int y=0;y<H;y++)for(int x=0;x<W;x++){int d=y; p[y*W+x]=y>207?rgb(213,198,156):rgb(110-d/5,202-d/5,211-d/7);}for(int i=0;i<12;i++){int x=i*30+5;int h=20+(i*13)%35;for(int j=0;j<h;j+=4)rect(p,x+(int)(sinf(time*1.2f+j*.08f+i)*4),207-j,4,5,rgb(57,139+i*3,120));}for(int i=0;i<12;i++){int x=(i*73+17)%W;int y=200-(int)(fmodf(time*(9+i%4)+i*31,190));rect(p,x+(int)(sinf(time+i)*3),y,3,3,rgb(205,240,235));}for(const auto &f:fish){int x=(int)f.x,y=(int)f.y,dir=f.vx>0?1:-1;int tail=(int)(sinf(f.phase)*3);rect(p,x-10,y-6,20,12,f.color);rect(p,x-7,y-9,14,18,f.color);rect(p,x-dir*15,y-4+tail,7,8,f.color);rect(p,x+dir*5,y-4,3,3,rgb(42,63,70));rect(p,x+dir*4,y-5,1,1,0xffff);}}
}
