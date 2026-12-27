// Original stroke lettering for the offline 286 x 150 BGRA guidance card.
#ifndef F15_CARD_DISTANCE_HPP
#define F15_CARD_DISTANCE_HPP

#include <algorithm>
#include <cmath>
#include <cstring>
#include "f15_turn.hpp"

namespace f15card {
// A damaged mile label may be indistinguishable from metres. The expected
// unit family must come from outside the card being checked.
inline bool matches_unit(int unit, bool metric) {
    if (metric) return unit == artwork::Metres || unit == artwork::Kilometres;
    return unit == artwork::Miles || unit == artwork::Feet || unit == artwork::Yards;
}

namespace distance_detail {

enum { Left=148,Right=279,Top=20,Bottom=121,Stroke=5,Gap=4 };

// Coordinates describe the centre of a round stroke. Use the brightest
// sample at joins so overlapping segments never fatten a curve. The preview
// displays against black and uses binary alpha, so coverage lives in RGB.
struct Pen {
  unsigned char *image;
  int light;
  float x,y,sx,sy,u,v;

  void move(float a,float b) { u=a; v=b; }

  void line(float a,float b) {
    const float x0=x+u*sx,y0=y+v*sy,x1=x+a*sx,y1=y+b*sy;
    const float dx=x1-x0,dy=y1-y0,r=(Stroke*sx+1)*0.5f;
    // A zero length line is the decimal point or the dot of the i.
    const float length2=std::max(dx*dx+dy*dy,0.0001f);
    const int left=std::max<int>(Left,int(std::min(x0,x1)-r));
    const int top=std::max<int>(Top,int(std::min(y0,y1)-r));
    const int right=std::min<int>(Right,1+int(std::max(x0,x1)+r));
    const int bottom=std::min<int>(Bottom,1+int(std::max(y0,y1)+r));
    for (int j=top;j<bottom;++j) for (int i=left;i<right;++i) {
      const float px=i+0.5f-x0,py=j+0.5f-y0;
      const float t=std::max(0.f,std::min(1.f,(px*dx+py*dy)/length2));
      const float ex=px-t*dx,ey=py-t*dy;
      const float coverage=std::min(1.f,r-std::sqrt(ex*ex+ey*ey));
      unsigned char *p=image+4*(286*j+i);
      const int level=int(coverage*light+0.5f);
      if (level>p[0]) {
        p[0]=p[1]=p[2]=static_cast<unsigned char>(level);
        p[3]=255;
      }
    }
    move(a,b);
  }

  void curve(float cx,float cy,float endX,float endY) {
    const float startX=u,startY=v;
    for (int step=1;step<=8;++step) {
      const float t=step/8.f,s=1-t;
      line(s*s*startX+2*s*t*cx+t*t*endX,s*s*startY+2*s*t*cy+t*t*endY);
    }
  }

  void oval(float cx,float cy,float rx,float ry) {
    move(cx,cy-ry);
    curve(cx+rx,cy-ry,cx+rx,cy);
    curve(cx+rx,cy+ry,cx,cy+ry);
    curve(cx-rx,cy+ry,cx-rx,cy);
    curve(cx-rx,cy-ry,cx,cy-ry);
  }

  // The ten numerals share a 28-unit cap height. Letters sit on the
  // same baseline with a lower x-height and a descender for y.
  void draw(char c) {
    switch (c) {
      case '0':
        move(8,0); curve(16,0,16,9); line(16,19); curve(16,28,8,28);
        curve(0,28,0,19); line(0,9); curve(0,0,8,0); break;
      case '1':
        move(0,6); line(7,0); line(7,28); move(0,28); line(14,28); break;
      case '2':
        move(0,6); curve(1,0,8,0); curve(16,0,16,7); curve(16,11,11,16);
        line(0,28); line(16,28); break;
      case '3':
        move(0,4); curve(2,0,8,0); curve(15,0,15,7); curve(15,14,7,14);
        curve(16,14,16,21); curve(16,28,8,28); curve(2,28,0,24); break;
      case '4':
        move(13,28); line(13,0); line(0,19); line(16,19); break;
      case '5':
        move(15,0); line(2,0); line(1,13); curve(5,11,8,11);
        curve(16,11,16,19); curve(16,28,8,28); curve(2,28,0,24); break;
      case '6':
        move(13,0); curve(0,3,0,19); oval(8,19,8,9); break;
      case '7':
        move(0,0); line(16,0); line(4,28); break;
      case '8':
        oval(8,6.5f,7,6.5f); oval(8,20.5f,8,7.5f); break;
      case '9':
        move(3,28); curve(16,25,16,9); oval(8,9,8,9); break;
      case '.':
        move(0,28); line(0,28); break;
      case 'm':
        move(0,28); line(0,10); move(0,17); curve(0,10,6,10);
        curve(12,10,12,17); line(12,28); move(12,17);
        curve(12,10,18,10); curve(24,10,24,17); line(24,28); break;
      case 'k':
        move(0,0); line(0,28); move(0,22); line(12,10); move(5,17); line(13,28); break;
      case 'i':
        move(0,1); line(0,1); move(0,10); line(0,28); break;
      case 'y':
        move(0,10); line(7,28); move(14,10); line(6,31); curve(4,36,0,36); break;
      case 'd':
        oval(7,19,7,9); move(14,0); line(14,28); break;
      case 'f':
        move(3,28); line(3,7); curve(3,0,10,0); move(0,10); line(9,10); break;
      case 't':
        move(3,3); line(3,22); curve(3,28,10,28); move(0,10); line(9,10); break;
    }
  }
};

inline int width(char c) {
  switch (c) {
    case '.': case 'i': return 0;
    case 'f': case 't': return 10;
    case 'k': return 13;
    case '1': case 'd': case 'y': return 14;
    case 'm': return 24;
    default: return 16;
  }
}

inline void row(unsigned char *image,const char *label,int light,float y,float scale) {
  int span=-Gap;
  for (const char *c=label;*c;++c) span+=width(*c)+Stroke+Gap;
  // Condense only longer strings. Keep the cap height and baseline fixed.
  const float sx=std::min(scale,127.f/span);
  Pen pen={image,light,(Left+Right-(span-Stroke)*sx)*0.5f,y,sx,scale,0,0};
  for (const char *c=label;*c;++c) {
    pen.draw(*c);
    pen.x+=(width(*c)+Stroke+Gap)*sx;
  }
}

} // namespace distance_detail

// Accept only one to four ASCII digits, optionally with one final decimal
// place. Validate the entire label before touching any part of the card.
inline bool paint_distance(const char *digits,int unit,unsigned char *bgra) {
  if (!digits || !bgra) return false;
  const char *suffix;
  switch (unit) {
    case artwork::Metres: suffix="m"; break;
    case artwork::Kilometres: suffix="km"; break;
    case artwork::Yards: suffix="yd"; break;
    case artwork::Miles: suffix="mi"; break;
    case artwork::Feet: suffix="ft"; break;
    default: return false;
  }

  char text[6]={};
  unsigned n=0,count=0,point=0;
  while (digits[n]) {
    if (n==5) return false;
    const char c=digits[n];
    if (c=='.') {
      if (!n || point) return false;
      point=n;
    } else {
      if (c<'0' || c>'9' || ++count>4) return false;
    }
    text[n++]=c;
  }
  if (!count || (point && n!=point+2)) return false;

  using namespace distance_detail;
  for (int y=Top;y<Bottom;++y) std::memset(bgra+4*(286*y+Left),0,4*(Right-Left));
  row(bgra,text,255,27.f,1.9f);
  row(bgra,suffix,192,92.f,0.74f);
  return true;
}

} // namespace f15card
#endif
