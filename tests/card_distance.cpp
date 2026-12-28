// The arrow and padding are deliberately nonzero. Even invalid input must
// preserve them, and rendering a shorter number must leave no old strokes.
#include "f15_card_distance.hpp"
#include <kombi_defs.hpp>
#include <cassert>
#include <climits>
#include <cstdio>

namespace {
using namespace cp::kombi;
const int bytes=286*150*4;
unsigned char guard[bytes+2],saved[bytes+2];
unsigned char *const image=guard+1;

const unsigned char *at(int x,int y) { return image+4*(286*y+x); }

// Count disconnected columns to ensure even the narrowest glyphs remain
// separate. The decimal point occupies its own column group at the baseline.
void checkRow(const char *text,int top,int bottom,int peak) {
  size_t groups=0;
  bool in=false,solid=false,smooth=false;
  int start=279,end=0;
  for (int x=148;x<279;++x) {
    bool lit=false;
    for (int y=top;y<bottom;++y) {
      const unsigned char *p=at(x,y);
      assert(p[0]==p[1] && p[1]==p[2] && p[2]<=peak);
      assert(p[3]==(p[0] ? 255 : 0));
      if (!p[0]) continue;
      lit=true;
      if (p[0]==peak) solid=true;
      else smooth=true;
      assert(groups<std::strlen(text));
      if (text[groups]=='.') assert(y>=75);
    }
    if (lit) {
      if (!groups && !in) start=x;
      end=x;
    }
    if (in && !lit) ++groups;
    in=lit;
  }
  assert(!in && groups==std::strlen(text));
  assert(start+end>=425 && start+end<=427 && smooth && solid);
}

void render(const char *text,int unit,const char *suffix) {
  assert(f15card::paint_distance(text,unit,image));
  assert(guard[0]==0x55 && guard[bytes+1]==0x55);
  for (int y=0;y<150;++y) for (int x=0;x<286;++x) {
    const unsigned char *p=at(x,y);
    if (y<20 || y>120 || x<148 || x>278)
      assert(p[0]==0x55 && p[1]==0x55 && p[2]==0x55 && p[3]==0x55);
    else if (y>=85 && y<90) assert(!p[0] && !p[1] && !p[2] && !p[3]);
  }
  checkRow(text,20,85,255);
  checkRow(suffix,90,121,192);
}

void numerals() {
  // Probe five horizontal slices through each original outline.
  const char *landmarks[]={
    ".#.#.##.##.#.#.", ".#.##..#..#.###", ".###.#....#.###", "##...#.##..#.#.",
    "....#.#..###...", "####..#.#..#.#.", ".#.#..#.##.#.#.", "###....#..#....",
    ".#.#.#####.#.#.", ".#.#.##.#....#."
  };
  for (int i=0;i<10;++i) {
    const char digit[]={char('0'+i),0};
    render(digit,U_M,"m");
    int n=0;
    for (int y : {27,40,54,67,80}) for (int x : {198,213,228})
      assert((at(x,y)[0]>127)==(landmarks[i][n++]=='#'));
  }
}

void units() {
  struct UnitCase { int code; const char *name; int first,last; };
  const UnitCase units[]={
    {U_M,"m",202,224},{U_KM,"km",194,232},{U_YD,"yd",197,229},
    {U_MI,"mi",199,227},{U_FT,"ft",200,226}
  };
  for (const UnitCase& unit:units) {
    for (const char *n:{"0000","1.0","999.9","00.1","11","320","0.0","9"})
      render(n,unit.code,unit.name);
    bool left=false,right=false;
    for (int y=90;y<=120;++y) {
      if (at(unit.first,y)[3]) left=true;
      if (at(unit.last,y)[3]) right=true;
    }
    assert(left && right);
  }
  render("000.0",U_KM,"km");
  render("3",U_M,"m");
  std::memcpy(saved,guard,sizeof guard);
  std::memset(guard,0x55,sizeof guard);
  render("3",U_M,"m");
  assert(!std::memcmp(saved,guard,sizeof guard));
}

void reject() {
  // The drawing primitive itself has no fallback shape for a stray glyph.
  f15card::distance_detail::Pen pen={image,255,160,30,1,1,0,0};
  pen.draw('?');
  assert(!std::memcmp(saved,guard,sizeof guard));
  assert(!f15card::paint_distance(0,U_M,image));
  assert(!f15card::paint_distance("1",U_M,0));
  for (int unit:{INT_MIN,-1,2,6,INT_MAX})
    assert(!f15card::paint_distance("3",unit,image));
  for (const char *s:{""," ", ".5","5.","1..2","1.2.3","1.23","00000","123.45",
                       "11.1km","-4","12,5","5m","1234.5","3\n","\xff"}) {
    assert(!f15card::paint_distance(s,U_KM,image));
    assert(!std::memcmp(saved,guard,sizeof guard));
  }
}
} // namespace

int main() {
  std::memset(guard,0x55,sizeof guard);
  numerals();
  units();
  reject();
  std::puts("Distance and five units passed centring, outline, spacing and invalid-input checks.");
  return 0;
}
