// At which tilt does a level bed of sand start to flow? It has to depend on the grip.
// The standard headers come first, because private is opened only to place the grains by hand.
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include <cstdio>
#include <cmath>
#include <vector>
#define private public
#include "../sand_core.h"
#undef private
using namespace tiltsand;
int main(){ int bad=0; for(int H:{32,64}) for(float grip:{0.f,.2f,.5f,.8f}){ printf("  64x%d grip %.1f lets go at:",H,grip);
 for(int sgn:{-1,1}) for(int seed=1;seed<4;seed++){ int W=64; std::vector<uint32_t>a(Sand::stateSize(W,H,.6f)/4+1),b(Sand::workSize(W,H,.6f)/4+1); Sand s;
  auto fr=[&](float gx,float gy,float g){ s=Sand(); s.attach((uint8_t*)a.data(),(uint8_t*)b.data(),W,H,.6f,seed*77); s.adjustCount(W*H*.35f,.0233f); s.step({.0233f,gx,gy,250,g,0,true}); };
  s.attach((uint8_t*)a.data(),(uint8_t*)b.data(),W,H,.6f,seed*77); int n=0;
  for(int y=H-1;y>=0&&n<int(W*H*.35f);y--)for(int x=0;x<W&&n<int(W*H*.35f);x++,n++){ s.px[n]=x<<8|128; s.py[n]=y<<8|128; s.vx[n]=s.vy[n]=0; s.rest[n]=1; s.color[n]=0; }
  s.hd->count=n; s=Sand(); s.attach((uint8_t*)a.data(),(uint8_t*)b.data(),W,H,.6f,seed*77);
  auto cx=[&]{ double m=0;int n=0; for(int y=0;y<H;y++)for(int x=0;x<W;x++) if(s.grainAt(x,y)>=0){m+=x;n++;} return m/n; };
  const double c0=cx(); int at=-1; for(int d=0;d<90&&at<0;d+=2){ for(int i=0;i<80;i++) fr(sgn*sinf(d*.01745f),cosf(d*.01745f),grip); if(fabs(cx()-c0)>1.0) at=d; } printf(" %d",at);
  const float want=asinf(.24f+.62f*grip)*57.3f; if(at<want-14||at>want+8){ bad++; printf("(BAD)"); } } puts(""); }
 printf("level bed: %d bad\n",bad); return bad>0; }
