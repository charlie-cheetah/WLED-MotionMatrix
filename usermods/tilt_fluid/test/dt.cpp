#define FLUID_HOT
#include "../fluid_core.h"
#include <cstdio>
#include <vector>
using namespace tiltfluid;
int bad=0; int main(){ for(float g:{200.f,400.f}) for(float fill:{.35f,.6f}) for(float dt:{.0012f,.003f,.006f,.012f,.018f,.024f,.03f,.036f,.042f,.05f,.06f}){
 auto z=Fluid::sizesFor(64,64,.6f); std::vector<uint8_t> a(z.state),b(z.grid),c(z.ink); Fluid f; f.attach(a.data(),b.data(),c.data(),64,64,.6f,1); f.fillBottom(f.countForFill(fill));
 int worst=9999; float want=fill*4096; double rest=0;int rn=0;
 float dirs[6][2]={{0,1},{1,0},{0,-1},{2.5f,-2.5f},{-1,0},{0,1}};
 for(auto&d:dirs){ int n=int(2.5f/dt); for(int i=0;i<n;i++){ f.step({dt,d[0]*g,d[1]*g,.975f,.1f,1.5f,15}); f.render(1);
   if(i>n/2){int l=0; for(int k=0;k<4096;k++) l+=f.pixel(k).level>127; if(l<worst)worst=l; }
   if(i>n*3/4&&&d==&dirs[5]){float q=0;for(int k=0;k<f.hd->count;k++){float x=f.vx[k]+f.hd->ax,y=f.vy[k]+f.hd->ay;q+=x*x+y*y;} rest+=sqrt(q/f.hd->count);rn++;}}}
 if(100*worst/want<85) {bad++; printf("BAD ");} printf("g %.0f fill %.2f dt %.4f: worst volume %3.0f%%, rest rms %.1f\n",g,fill,dt,100*worst/want,rest/rn);}  printf("dt sweep: %d bad\n",bad); return bad; }
