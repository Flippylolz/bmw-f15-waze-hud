// Native synthetic pixels only. No file, device or application input.
#include "f15_read_banner.hpp"
#include "banner_fixture.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace {
using f15card_test::Banner;
using f15card::Reading;
using f15card::read_banner;
using cp::waze::ParsedBanner;

ParsedBanner parse(const Banner& b) {
    return cp::waze::parseFrame(cp::waze::FrameView(b.data(),b.width,b.height,b.stride,cp::waze::FMT_BGRX));
}

void reject(const unsigned char *data,int width,int height,int stride) {
    Reading out={7,1,3,200,1,"999.9"};
    assert(!read_banner(data,width,height,stride,out));
    assert(!out.direction && !out.exit_number && !out.unit && !out.distance_m && !out.layout);
    for(std::size_t i=0;i<sizeof(out.digits);++i) assert(!out.digits[i]);
}

void reject(const Banner& b) { reject(b.data(),b.width,b.height,b.stride); }

void accept(bool right,bool split,int padding) {
    Banner b(right,split,padding);
    const std::vector<unsigned char> original=b.bytes;
    Reading out;
    assert(read_banner(b.data(),b.width,b.height,b.stride,out));
    assert(out.direction==(right ? 7 : 6) && out.exit_number==0 && out.layout==(split ? 1 : 0));
    assert(out.unit==3 && out.distance_m==100 && !std::strcmp(out.digits,"100"));
    assert(b.bytes==original);
}

void dark_dashboard(bool right) {
    const Banner original(right,true);
    Banner b;
    std::memset(b.data(),128,b.size());
    // Test a lower dashboard position, muted contrast and unused X bytes.
    for(int y=0;y<144;++y) for(int x=880;x<1422;++x) {
        unsigned char *p=b.data()+(y+55)*b.stride+4*x;
        p[0]=p[1]=p[2]=original.data()[(y+19)*original.stride+4*x] ? 60 : 243;
        p[3]=0;
    }
    b.data()[90*b.stride+4*935]=255; // a saturated fleck outside the arrow
    Reading out;
    assert(read_banner(b.data(),b.width,b.height,b.stride,out));
    assert(out.layout==1 && out.direction==(right ? 7 : 6) && out.distance_m==100);
}

// Each impostor occupies the real icon area beside a readable 100 m label.
// Several of these pass both the upstream direction and distance tests.
enum Shape { Square,Tall,Wide,Disk,Oval,Flat,Diamond,Side,Up,Down,Diagonal,
             Ring,Plus,Elbow,Tee,Cee,Cross,Checks,Count };

bool inside(int shape,int x,int y,int r) {
    const int a=std::abs(x),b=std::abs(y),d=x*x+y*y;
    const bool box=a<=r && b<=r;
    switch(shape) {
    case Square:   return box;
    case Tall:     return box && a<=r/2;
    case Wide:     return box && b<=r/2;
    case Disk:     return d<=r*r;
    case Oval:     return d+3*x*x<=r*r;
    case Flat:     return d+3*y*y<=r*r;
    case Diamond:  return a+b<=r;
    case Side:     return a<=r && 2*b<=r-x;
    case Up:       return b<=r && 2*a<=r+y;
    case Down:     return b<=r && 2*a<=r-y;
    case Diagonal: return std::abs(x+y)<=6 && std::abs(x-y)<=2*r;
    case Ring:     return d<=r*r && d>=(r-5)*(r-5);
    case Plus:     return box && (a<=4 || b<=4);
    case Elbow:    return box && (x<=7-r || y<=7-r);
    case Tee:      return box && (a<=3 || y<=7-r);
    case Cee:      return box && (x<=7-r || b>=r-7);
    case Cross:    return box && std::abs(a-b)<=4;
    default:       return box && a>3 && b>3;
    }
}

void impostors(bool split) {
    Banner b(true,split,7);
    const int cx=split ? 880 : 122, cy=split ? 19 : 12;
    for(int shape=0;shape<Count;++shape) for(int r=10;r<=30;r+=4) for(int sign=-1;sign<=1;sign+=2) {
        for(int y=18;y<96;++y) for(int x=14;x<104;++x) {
            unsigned char *p=b.data()+(cy+y)*b.stride+4*(cx+x);
            p[0]=p[1]=p[2]=inside(shape,sign*(x-58),y-57,r)!=split ? 255 : 0;
        }
        reject(b);
    }
}

f15card::detail::Column span(int top,int bottom) {
    f15card::detail::Column c;
    for(int y=top;y<=bottom;++y) c.add(y);
    return c;
}

// The reader distinguishes a narrow roundabout entry from a compact
// downwards exit by measuring eight rows. Neither is an ordinary turn.
void roundabout(bool split, bool arrow) {
    Banner b(true,split,7);
    const int cx=split ? 880 : 122, cy=split ? 19 : 12;
    for(int y=18;y<96;++y) for(int x=14;x<104;++x) {
        const int dx=x-58,dy=y-50;
        const int d=dx*dx+dy*dy;
        const bool ring=d>=100 && d<=225;
        const int radius=arrow && dy>=26 ? std::min(5,32-dy) : 3;
        const bool stem=dy>=10 && dy<=32 && std::abs(dx)<=radius;
        unsigned char *p=b.data()+(cy+y)*b.stride+4*(cx+x);
        p[0]=p[1]=p[2]=(ring || stem)!=split ? 255 : 0;
    }
    const ParsedBanner p=parse(b);
    assert(p.valid && p.direction==(arrow ? cp::kombi::DIR_ROUNDABOUT_CCW_UTURN :
                                          cp::kombi::DIR_ROUNDABOUT_CCW));
    reject(b);
}

void outlines() {
    using f15card::detail::Column;
    using f15card::detail::turn_shape;
    std::vector<Column> columns(48,span(18,24));
    const Column stem=span(18,49);
    std::fill(columns.begin(),columns.begin()+8,stem);
    for(int x=32;x<48;++x) columns[x]=span(21-(49-x),21+(49-x));
    assert(turn_shape(columns));
    assert(!turn_shape(std::vector<Column>(92,stem)));
    assert(!turn_shape(std::vector<Column>(24,stem)));
    std::vector<Column> bad=columns;
    bad[0].ink-=3; assert(!turn_shape(bad)); // broken stem
    bad=columns; bad[2]=span(28,49); assert(!turn_shape(bad));
    bad=columns; bad[2]=span(1,14); assert(!turn_shape(bad));
    bad=columns; std::fill(bad.begin(),bad.begin()+8,span(0,49)); assert(!turn_shape(bad));
    bad=columns; std::fill(bad.begin(),bad.begin()+17,stem); assert(!turn_shape(bad));
    bad=columns; bad[22]=span(21,22); assert(!turn_shape(bad));
    bad[22]=span(13,24); assert(!turn_shape(bad));
    bad[22]=span(18,29); assert(!turn_shape(bad));
    bad=columns; std::fill(bad.begin()+32,bad.end(),span(8,24)); assert(!turn_shape(bad));
    bad=columns; bad.back()=span(17,25); assert(!turn_shape(bad)); // clipped tip
}

void bad_frames() {
    Banner b;
    reject(0,b.width,b.height,b.stride);
    reject(b.data(),288,150,1152);
    reject(b.data(),b.width,539,b.stride);
    reject(b.data(),b.width,b.height,5759);
    reject(b.data(),b.width,b.height,65537);

    b.paint(false,true); // Simultaneous left and right cards during transition.
    assert(parse(b).valid);
    reject(b);
    b=Banner();
    for(int y=40;y<96;++y) std::memset(b.data()+y*b.stride+270*4,0,5*4);
    ParsedBanner damaged=parse(b);
    assert(damaged.valid && damaged.dist_score<0.80f);
    reject(b); // a damaged digit still matched upstream

    b=Banner();
    for(int y=30;y<108;++y) std::memset(b.data()+y*b.stride+140*4,0,90*4);
    reject(b); // distance with no icon
    for(int y=45;y<94;++y) std::memset(b.data()+y*b.stride+165*4,255,16*4);
    ParsedBanner bar=parse(b);
    assert(bar.valid && bar.direction==cp::kombi::DIR_STRAIGHT);
    reject(b); // a solid bar is not evidence of straight-ahead guidance
    std::memset(b.data(),0,b.size());
    reject(b);
}

void policy() {
    using namespace cp::kombi;
    using f15card::detail::supported;
    using f15card::detail::agree;
    const ParsedBanner valid=parse(Banner());
    ParsedBanner p=valid;
    for(int d=0;d<=39;++d) {
        p.direction=d;
        p.arrival=d==DIR_DESTINATION;
        assert(supported(p)==(d==6 || d==7));
    }
    p=valid; p.arrival=true; assert(!supported(p));
    p=valid; p.roundabout_exit=1; assert(!supported(p));
    p=valid; p.distance_m=0; assert(!supported(p));
    p=valid; p.dist_score=0.80f; assert(supported(p));
    p.dist_score=1.01f; assert(!supported(p));
    p.dist_score=std::numeric_limits<float>::quiet_NaN(); assert(!supported(p));
    p=valid; p.direction=DIR_LEFT; assert(!agree(valid,p));
    p=valid; p.unit=U_FT; assert(!agree(valid,p));
    p=valid; p.distance_m=90; assert(!agree(valid,p));
    p=valid; p.dist_text="0100"; assert(!agree(valid,p));
}

bool matches(const char *digits,int unit,int metres) {
    ParsedBanner p;
    p.dist_text=digits;
    p.unit=unit;
    p.distance_m=metres;
    return f15card::detail::distance_matches(p);
}

void distances() {
    using namespace cp::kombi;
    assert(matches("1",U_M,1));
    assert(matches("1500",U_M,1500));
    assert(matches("2000",U_KM,2000000));
    assert(matches("9999",U_MI,16091791));
    assert(matches("0.2",U_KM,200));
    assert(matches("123.4",U_MI,198593));
    assert(matches("100",U_YD,91));
    assert(matches("100",U_FT,30));
    assert(!matches("1.2",U_KM,1000)); // locale-dependent truncation
    assert(!matches("1.2",U_MI,1609));
    assert(!matches("2001",U_KM,2001000));
    assert(!matches("1501",U_M,1501));
    assert(!matches("150",U_M,15));
    assert(!matches("1.0",U_FT,1));
    assert(!matches("10",2,10));
    const char *invalid[]={"","0","00","01","01.0","0.0",".1","1.","1.23","1..","-1","+1",
                           "1x","1,0"," 1","12345","1234.5"};
    for(std::size_t i=0;i<sizeof(invalid)/sizeof(invalid[0]);++i)
        assert(!matches(invalid[i],U_KM,1000));
}
} // namespace

int main() {
    accept(true,false,0);
    accept(false,false,7);
    accept(true,true,64);
    accept(false,true,65536-5760);
    dark_dashboard(false);
    dark_dashboard(true);
    impostors(false);
    impostors(true);
    roundabout(false,false);
    roundabout(false,true);
    roundabout(true,false);
    roundabout(true,true);
    outlines();
    bad_frames();
    policy();
    distances();
    std::puts("Waze banner reader: synthetic full-screen and dashboard checks passed.");
}
