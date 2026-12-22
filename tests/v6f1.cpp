// Synthetic HUD cards only. Check the original glyph landmarks, mirrors,
// opacity and bounds independently of any distance or route provider.
#include "f15_v6f1.hpp"
#include <cassert>
#include <climits>
#include <cstdio>

namespace {
using namespace cp::kombi;
const int bytes=286*150*4;
unsigned char guarded[bytes+2],previous[bytes];
unsigned char *const image=guarded+1;

int pixel(int x,int y) { return image[4*(286*y+x)]; }

void draw(int direction,int ordinal=0,bool valid=true) {
  memset(guarded,0x55,sizeof guarded);
  assert(f15card::render_v6f1(direction,ordinal,image)==valid);
  assert(guarded[0]==0x55 && guarded[bytes+1]==0x55);
  bool white=false;
  for (int y=0;y<150;++y) for (int x=0;x<286;++x) {
    const unsigned char *p=image+4*(286*y+x);
    assert(p[0]==p[1] && p[1]==p[2]);
    if (p[3]) {
      assert(valid && x>=40 && x<140 && y>=20 && y<120);
      assert(p[3]==255 && (p[0]==128 || p[0]==255));
      if (p[0]==255) white=true;
    } else assert(!p[0]);
  }
  assert(white==valid);
}

void turns() {
  draw(DIR_STRAIGHT);
  assert(pixel(89,27)==255 && pixel(90,119)==255 && !pixel(83,119) && !pixel(96,119));
  draw(DIR_DESTINATION);
  assert(pixel(90,54)==128 && pixel(89,105)==255 && !pixel(89,119));
  struct Pair { int left,right,tipX,tipY,stem; };
  const Pair pairs[]={
    {DIR_HALF_LEFT,DIR_HALF_RIGHT,123,33,65},
    {DIR_TIGHT_LEFT,DIR_TIGHT_RIGHT,130,91,55},
    {DIR_LEFT,DIR_RIGHT,132,54,51},
    {DIR_UTURN_LEFT,DIR_UTURN_RIGHT,114,115,66},
    {DIR_HIGHWAY_OUT_L,DIR_HIGHWAY_OUT_R,125,33,68},
    {DIR_FORK_LEFT,DIR_FORK_RIGHT,128,28,86}
  };
  for (const Pair& p:pairs) {
    draw(p.right);
    assert(pixel(p.tipX,p.tipY)==255 && pixel(p.stem,110)==255);
    memcpy(previous,image,bytes);
    draw(p.left);
    for (int y=20;y<120;++y) for (int x=40;x<140;++x)
      assert(pixel(x,y)==previous[4*(286*y+179-x)]);
  }
}

// Sample each segment independently to catch incorrect or mirrored ordinals.
void checkDigit(int x,int digit) {
  const int segments[]={63,6,91,79,102,109,125,7,127,111};
  const int dx[]={7,13,13,7,1,1,7},dy[]={2,6,16,20,16,6,11};
  for (int i=0;i<7;++i)
    assert(pixel(x+dx[i],24+dy[i])==((segments[digit]&(1<<i)) ? 255 : 0));
}

void circles() {
  struct Sector { int direction,tipX,tipY,slot; };
  // The pinned drawing shortens sharp exits for the entry stem. Its
  // CCW U-turn and tight-left pictograms share the same exit silhouette.
  const Sector sectors[]={
    {DIR_ROUNDABOUT_CCW_STR,89,23,44}, {DIR_ROUNDABOUT_CCW_HR,121,36,44},
    {DIR_ROUNDABOUT_CCW_R,133,70,114}, {DIR_ROUNDABOUT_CCW_TR,127,91,114},
    {DIR_ROUNDABOUT_CCW_UTURN,52,91,44}, {DIR_ROUNDABOUT_CCW_TL,52,91,44},
    {DIR_ROUNDABOUT_CCW_L,46,70,44}, {DIR_ROUNDABOUT_CCW_HL,58,36,114}
  };
  for (const Sector& s:sectors) {
    draw(s.direction);
    assert(pixel(s.tipX,s.tipY)==255);
    memcpy(previous,image,bytes);
    for (int n=1;n<=19;++n) {
      draw(s.direction,n);
      for (int y=20;y<120;++y) for (int x=40;x<140;++x) {
        const int before=previous[4*(286*y+x)];
        if (x>=s.slot && x<s.slot+22 && y>=24 && y<47) assert(!before);
        else assert(pixel(x,y)==before);
      }
      if (n>=10) assert(pixel(s.slot+1,36)==255);
      checkDigit(s.slot+(n>=10 ? 7 : 3),n%10);
    }
  }
}

void unsupported() {
  assert(!f15card::render_v6f1(DIR_LEFT,0,0));
  for (int direction : {INT_MIN,-1,0,11,12,13,14,15,24,25,26,27,30,31,32,33,34,35,36,39,INT_MAX})
    draw(direction,0,false);
  draw(DIR_ROUNDABOUT_CW,3,false);
  draw(DIR_ROUNDABOUT_CCW,2,false);
  draw(DIR_RIGHT,1,false);
  for (int n : {INT_MIN,-1,20,INT_MAX}) draw(DIR_ROUNDABOUT_CCW_R,n,false);
}
} // namespace

int main() {
  turns();
  circles();
  unsupported();
  std::puts("V6F1 preview passed 22 glyph directions, ordinal checks and full-canvas withdrawal.");
  return 0;
}
