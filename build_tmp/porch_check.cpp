#include "tilemap.h"
#include "collision.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#undef main
#undef assert
#define assert(v) do {if(!(v)){fprintf(stderr,"line %d: %s\n",__LINE__,#v);exit(1);}}while(0)
#include "../src/town_houses.inc"
// Each porch: its house's room, the front wall's left and right edges, its foot's row, the door's left.
struct Porch { const char* name; int room,x0,xc,foot,door; };
static const Porch PORCHES[]={{"first",0,8,71,95,32},{"green",2,5,80,111,16},{"blue",4,6,64,95,16},{"tall red",6,6,66,127,16}};
static Tilemap map;
static int shut_y;
// The porch with its stairs shut: from the deck, nothing may be reached but the deck and the door's step.
static bool shut(const void* m,float px,float py){return py>=shut_y||tilemap_pixel_solid(m,px,py);}
static int check(const Porch& p) {
 const TownHouse* h=nullptr; for(const TownHouse& t:TOWN_HOUSES) if(t.interior==p.room) h=&t;
 assert(h);
 memset(map.overlay,0,sizeof map.overlay);
 const int ox=h->x*TILE_SIZE, oy=h->y*TILE_SIZE, front=p.foot+8;
 for(int y=0;y<h->h;y++) for(int x=0;x<h->w;x++) map.overlay[h->y+y][h->x+x]=TILE_TOWN0_BASE+(h->row+y)*256+h->col+x;
 map.doors[0]={h->door_x,h->door_y,1,p.room}; map.num_doors=1;
 assert((h->door_x-h->x)*16==p.door&&(h->door_y-h->y)*16+15==p.foot);
 auto solid=[&](int x,int y){return tilemap_pixel_solid(&map,ox+x*2+1,oy+y*2+1);};
 for(int r=0;r<8;r++){
  int left=p.door-(r<3?4:r<6?6:8),y=front+1+r;
  for(int x=0;x<=p.xc-8;x++) if(solid(x,y)!=(x<left||x>=left+((r==1||r==2)?11:12))){fprintf(stderr,"%s stair %d %d\n",p.name,x,y);return 1;}
  y=p.foot+1+r; left=std::max(p.x0-1-r,0);
  assert(solid(left,y)&&solid(p.xc-r,y));
  for(int x=left+1;x<p.xc-r;x++) if(solid(x,y)){fprintf(stderr,"%s deck %d %d\n",p.name,x,y);return 1;}
 }
 for(int x=p.x0;x<=p.xc;x++) if(x<p.door||x>=p.door+16) assert(solid(x,p.foot));
 float x=ox+p.door*2-14,y=oy+(p.foot+23)*2-34;
 auto move=[&](float dx,float dy){assert(move_feet(&map,&x,&y,dx,dy,tilemap_pixel_solid));};
 move(0,-36);
 assert(fabsf(y-(oy+(p.foot+5)*2-34))<0.01f);
 assert(tilemap_door_at(&map,x+14,y+34)<0);
 move(18,0);
 move(0,-5);
 assert(tilemap_door_at(&map,x+14,y+34)==0);
 static bool seen[340][260]; static int q[340*260][2]; int n=0; memset(seen,0,sizeof seen);
 auto push=[&](float fx,float fy){int i=(int)lroundf(fx-ox)+40,j=(int)lroundf(fy-oy)+20;
  assert(i>=0&&i<260&&j>=0&&j<340); if(!seen[j][i]){seen[j][i]=true;q[n][0]=i-40;q[n][1]=j-20;n++;}};
 shut_y=oy+(front+1)*2;
 push(ox+p.door*2-14,oy+(p.foot+5)*2-34);
 const float steps[]={1,2.5f,5,15}; float far_l=999,far_r=0;
 for(int k=0;k<n;k++) for(float st:steps) for(int dy=-1;dy<=1;dy++) for(int dx=-1;dx<=1;dx++){
  float fx=ox+q[k][0],fy=oy+q[k][1];
  if(!can_occupy(&map,fx,fy,shut)) continue;
  float l=(fx+HB_X1-ox)/2,r=(fx+HB_X2-ox)/2,t=(fy+HB_Y1-oy)/2,b=(fy+HB_Y2-oy)/2;
  far_l=std::min(far_l,l);far_r=std::max(far_r,r);
  if(!(b<front+1&&t>=p.foot-5&&l>=p.x0+p.foot-b&&l>=1&&r<=p.xc+1&&(t>=p.foot+1||(l>=p.door&&r<p.door+16)))){fprintf(stderr,"%s: off the porch: x %.1f-%.1f y %.1f-%.1f\n",p.name,l,r,t,b);return 1;}
  move_feet(&map,&fx,&fy,dx*st,dy*st,shut); push(fx,fy);
 }
 fprintf(stderr,"%s walked x %.1f to %.1f\n",p.name,far_l,far_r);
 assert(far_l<=7&&far_r>=p.xc-8);                    // the deck is walked end to end
 printf("%s: %d places on the porch (x %.1f to %.1f), none off it.\n",p.name,n,far_l,far_r);
 return 0;
}
int main() {
 int bad=0; for(const Porch& p:PORCHES) bad|=check(p);
 if(!bad) puts("Stair edges, decks, player movement and doorways passed.");
 return bad;
}
