// Offline F15 6WA V6F1 symbol preview. No text, transport or retained frame.
#ifndef F15_V6F1_HPP
#define F15_V6F1_HPP

#include <algorithm>
#include <string.h>
#include <hudshapes.h>
#include <kombi_defs.hpp>

namespace f15card {

// Supply 286 x 150 tightly packed BGRA pixels. A failed render withdraws the
// whole previous card. The caller adds any distance and unit after success.
inline bool render_v6f1(int direction,int exit_number,unsigned char *bgra) {
  using namespace cp::kombi;
  using namespace hud::glyph;
  if (!bgra) return false;
  memset(bgra,0,286*150*4);
  hud::Shape shape={};
  if (direction>=DIR_ROUNDABOUT_CCW_STR && direction<=DIR_ROUNDABOUT_CCW_HL) {
    // Only the eight directional CCW sectors carry an exit bearing. Use
    // the pinned U-turn drawing and never infer roads from the exit count.
    if (exit_number<0 || exit_number>19) return false;
    const int angles[]={0,45,90,135,hud::kRbUturn,-135,-90,-45};
    static_assert(sizeof angles/sizeof *angles==DIR_ROUNDABOUT_CCW_HL-DIR_ROUNDABOUT_CCW_STR+1,
                  "Review the directional roundabout sectors");
    hud::roundabout(shape,angles[direction-DIR_ROUNDABOUT_CCW_STR],0,0);
    if (exit_number) {
      // The pinned sectors always leave one upper corner free. Reserve
      // room for the widest ordinal and two pixels of clearance.
      int x=74;
      for (unsigned i=0;i<shape.n;++i) {
        if (hud::rectHits(shape,i,72,22,98,49)) { x=144; break; }
      }
      hud::number(shape,exit_number,x+(22-hud::numberWidth(exit_number))/2,24);
    }
  } else {
    if (exit_number) return false;
    switch (direction) {
      case DIR_STRAIGHT:
        hud::addGlyph(shape,kArrowstraight,kArrowstraightN); break;
      case DIR_HALF_LEFT: case DIR_HALF_RIGHT:
        hud::addGlyph(shape,kArrowslightright,kArrowslightrightN,direction==DIR_HALF_LEFT); break;
      case DIR_TIGHT_LEFT: case DIR_TIGHT_RIGHT:
        hud::addGlyph(shape,kArrowsharpright,kArrowsharprightN,direction==DIR_TIGHT_LEFT); break;
      case DIR_LEFT: case DIR_RIGHT:
        hud::addGlyph(shape,kArrowright,kArrowrightN,direction==DIR_LEFT); break;
      case DIR_UTURN_LEFT: case DIR_UTURN_RIGHT:
        hud::addGlyph(shape,kCircularReturn,kCircularReturnN,direction==DIR_UTURN_LEFT); break;
      case DIR_DESTINATION:
        hud::addGlyph(shape,kDestination,kDestinationN); break;
      case DIR_HIGHWAY_OUT_L: case DIR_HIGHWAY_OUT_R:
        hud::addGlyph(shape,kOfframp,kOfframpN,direction==DIR_HIGHWAY_OUT_L); break;
      case DIR_FORK_LEFT: case DIR_FORK_RIGHT:
        hud::addGlyph(shape,kFork,kForkN,direction==DIR_FORK_LEFT); break;
      default: return false;
    }
  }

  // Map the original 6WA artwork to (40,20)-(140,120). Doubled coordinates
  // let the integer polygon test sample pixel centres symmetrically.
  const hud::Box box={40*2,20*2,140*2,120*2};
  for (unsigned i=0;i<shape.n;++i) {
    hud::Pt *p=shape.p[i];
    hud::mapBox(p,shape.k[i],box);
    int left=140,right=40,top=120,bottom=20;
    for (unsigned j=0;j<shape.k[i];++j) {
      left=std::min(left,p[j].x/2);
      right=std::max(right,p[j].x/2);
      top=std::min(top,p[j].y/2);
      bottom=std::max(bottom,p[j].y/2);
    }
    const unsigned char tone=shape.t[i] ? 128 : 255;
    for (int y=std::max(top,20);y<std::min(bottom,120);++y) {
      for (int x=std::max(left,40);x<std::min(right,140);++x) {
        if (!hud::inside(shape,i,x*2+1,y*2+1)) continue;
        unsigned char *pixel=bgra+4*(286*y+x);
        pixel[0]=pixel[1]=pixel[2]=tone;
        pixel[3]=255;
      }
    }
  }
  return true;
}

} // namespace f15card
#endif
