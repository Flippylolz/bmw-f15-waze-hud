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

// A U-turn needs agreement between topology and a complete downward
// point. The small counterexample is why an upstream direction alone
// cannot establish the returning side.
void returning() {
    using namespace cp::kombi;
    for(bool right:{false,true}) for(bool split:{false,true}) {
        const int x=split ? 880 : 122, y=split ? 19 : 12;
        Banner b(right,split,8);
        b.returning(right,split);
        const auto ref=b.bytes;
        const cp::waze::FrameView f(b.data(),b.width,b.height,b.stride,cp::waze::FMT_BGRX);
        auto shape=[&](int left,int last,int first,int end,bool side) {
            return f15card::detail::return_shape(f,x+left,last-left,y+first,y+end,split ? 255 : 0,side);
        };
        assert(shape(14,104,18,96,right));
        assert(!shape(14,104,18,96,!right));
        // A plausible symbol touching any edge might be clipped.
        assert(!shape(14,104,21,96,right));
        assert(!shape(14,104,18,87,right));
        assert(!shape(right ? 36 : 25,104,18,96,right));
        assert(!shape(14,right ? 92 : 81,18,96,right));
        assert(!shape(14,104,18,62,right));

        // At two thirds size the pinned reader has returned the opposite
        // side in all four cases. Never trust a side without a full fit.
        Banner small=b;
        for(int j=18;j<96;++j) for(int i=14;i<104;++i) {
            const int a=58+(i-58)*3/2, c=54+(j-54)*3/2;
            auto p=small.data()+(y+j)*small.stride+4*(x+i);
            p[0]=p[1]=p[2]=(a>=14 && a<104 && c>=18 && c<96)
                ? b.data()[(y+c)*b.stride+4*(x+a)] : (split ? 255 : 0);
        }
        reject(small);

        // Mask the crest, either leg or the entire point. No fallback
        // to an ordinary arrow, a roundabout or the opposite U-turn.
        for(int row:{26,55,72,78}) {
            for(int j=row-4;j<=row+4;++j)
                std::memset(b.data()+(y+j)*b.stride+4*(x+14),split ? 255 : 0,4*90);
            assert(!shape(14,104,18,96,right));
            reject(b);
            std::copy(ref.begin(),ref.end(),b.bytes.begin());
        }
        // Extra strokes and saturated replacement pixels in the shaft.
        auto pixel=[&](int i,int j) { return b.data()+(y+j)*b.stride+4*(x+i); };
        std::memset(pixel(58,95),split ? 0 : 255,4);
        assert(!shape(14,104,18,98,right));
        std::copy(ref.begin(),ref.end(),b.bytes.begin());
        pixel(40,52)[0]=split ? 255 : 0;
        assert(!shape(14,104,18,96,right));
        std::copy(ref.begin(),ref.end(),b.bytes.begin());

        for(bool imperial:{false,true}) {
            if(imperial) b.miles(split);
            for(int offset:{0,10,19,37,55}) {
                if(bool(offset)!=split) continue;
                for(bool dark:{false,true}) {
                    if(!split && !dark) continue;
                    Banner moved;
                    std::fill(moved.bytes.begin(),moved.bytes.end(),128);
                    for(int j=0;j<(split ? 144 : 167);++j) for(int i=0;i<(split ? 542 : 487);++i) {
                        auto dst=moved.data()+((split ? offset : 12)+j)*moved.stride+4*(x+i);
                        const bool ink=(pixel(i,j)[0]==255)!=split;
                        dst[0]=dst[1]=dst[2]=dark ? (ink ? 245 : (split ? 48 : 0)) : (ink ? 0 : 255);
                    }
                    Reading out;
                    assert(read_banner(moved.data(),moved.width,moved.height,moved.stride,out));
                    assert(out.direction==(right ? DIR_UTURN_RIGHT : DIR_UTURN_LEFT));
                    assert(out.unit==(imperial ? U_MI : U_M) && out.layout==int(split));
                    assert(!out.exit_number && !std::strcmp(out.digits,"100"));
                }
            }
        }
    }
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

void four_digit_labels() {
    // Repeat the last zero, moving the unit with it. The native Dashboard
    // position at row 5 has no higher position that could clip the text.
    const Banner model(true,true);
    Banner b(true,true,64);
    std::fill(b.bytes.begin(),b.bytes.end(),128);
    for(int j=0;j<144;++j) {
        unsigned char* dst=b.data()+(5+j)*b.stride+4*880;
        const unsigned char* src=model.data()+(19+j)*model.stride+4*880;
        std::memcpy(dst,src,542*4);
        std::memcpy(dst+4*234,src+4*190,110*4);
    }
    // A six with the middle stroke obscured could be mistaken for a
    // middle zero lacking its upper right wall. Reject the disagreement.
    for(int j=46;j<58;++j)
        std::memset(b.data()+(5+j)*b.stride+4*(880+217),255,4*14);
    reject(b);
}

void competing_distances() {
    // When the second layout loses its symbol, the pinned reader can
    // still confirm the old card. The intact distance alone must veto it.
    for(int top:{0,5,19,37,55}) for(bool dark:{true,false}) {
        if(!top && !dark) continue;
        const int x=top ? 880 : 122, y=top ? top : 12;
        Banner b(true,!top,7),other(false,top!=0);
        if(top==5 || top==37) b.returning(true,false);
        const int bg=dark ? 0 : 255;
        for(int j=0;j<(top ? 144 : 167);++j) for(int i=0;i<(top ? 542 : 487);++i) {
            const int lum=other.data()[((top ? 19 : 12)+j)*other.stride+4*(x+i)];
            const bool ink=top ? lum==0 : lum==255;
            std::memset(b.data()+(y+j)*b.stride+4*(x+i),ink && i>=106 ? 255-bg : bg,3);
        }
        const cp::waze::FrameView frame(b.data(),1440,540,b.stride,cp::waze::FMT_BGRX);
        assert(f15card::detail::competing_distance(frame,top));
        reject(b);

        // A shifted row on its own cannot present a turn. A caption
        // below the row cannot withdraw an intact full-screen cue.
        if(top==5 && !dark) {
            Banner alone=b;
            for(int j=0;j<180;++j)
                std::memset(alone.data()+j*alone.stride+4*122,128,4*487);
            reject(alone);
            Banner caption=b;
            for(int j=28;j<96;++j)
                std::memset(caption.data()+(y+j)*caption.stride+4*(x+106),255,4*364);
            for(int j=0;j<37;++j)
                std::memcpy(caption.data()+(y+104+j)*caption.stride+4*(x+106),
                            other.data()+(19+34+j*49/37)*other.stride+4*(x+106),4*364);
            Reading out;
            assert(read_banner(caption.data(),1440,540,caption.stride,out));
            assert(out.layout==0 && out.direction==cp::kombi::DIR_UTURN_RIGHT);
        }
        for(int j=38;j<84;++j) for(int i=34;i<45;++i)
            std::memset(b.data()+(y+j)*b.stride+4*(x+i),dark ? 100 : 155,3);
        reject(b);
        if(top) continue;

        // Benign material at the same origin. A coloured edge, a
        // varying background or a small caption cannot prove a second row.
        auto pixel=[&](int i,int j) { return b.data()+(y+j)*b.stride+4*(x+i); };
        auto veto=[&]() { return f15card::detail::competing_distance(frame,0); };
        pixel(106,28)[0]=100;
        assert(!veto());
        std::memset(pixel(106,28),0,3);
        std::memset(pixel(122,28),60,3);
        assert(!veto());
        std::memset(pixel(122,28),0,3);
        const auto label=b.bytes;
        auto reset=[&]() { std::copy(label.begin(),label.end(),b.bytes.begin()); };
        auto erase=[&](int a,int last) {
            for(int j=28;j<96;++j) std::memset(pixel(a,j),0,4*(last-a));
        };
        erase(240,320); // No unit.
        assert(!veto());
        reset();
        erase(106,320);
        for(int j=28;j<96;++j)
            std::memcpy(pixel(118,j),other.data()+(y+j)*other.stride+4*(x+190),4*130);
        assert(!veto()); // Zero metres.
        reset();
        for(int j=35;j<82;++j) for(int i=110;i<113;++i) pixel(i,j)[1]=250;
        assert(!veto()); // Extra coloured stroke.
        erase(106,320);
        for(int j=42;j<82;++j) std::memset(pixel(119,j),255,4*5);
        assert(!veto()); // A vertical bar lacks the rest of the label.
        // Shift a tall stroke into each neighbouring band.
        erase(106,320);
        for(int j=50;j<88;++j) std::memset(pixel(119,j),255,4*5);
        assert(!veto());
        erase(106,320);
        for(int j=31;j<69;++j) std::memset(pixel(119,j),255,4*5);
        assert(!veto());
        for(int j=31;j<51;++j) std::memset(pixel(119,j),0,4*5);
        assert(!veto());
        Reading out;
        assert(read_banner(b.data(),1440,540,b.stride,out));
        assert(out.layout==1 && out.direction==7);
    }
}

void secondary_conflicts() {
    using namespace f15card::detail;
    using namespace cp::waze;
    for(const char* label:{"t00 m","t1 km","t.2 mi","t0 yd","t5 ft"})
        assert(partial_label(label));
    for(const char* label:{"","2 m","no","t. m","t20x","t21 min","x12000 m"})
        assert(!partial_label(label));

    // A y that reaches the bottom row is never evidence for publication.
    // The full height numeral and unit may still withdraw an older tile.
    Banner b(true,false);
    const FrameView f(b.data(),1440,540,b.stride,FMT_BGRX);
    auto pixel=[&](int i,int j) { return b.data()+(12+j)*b.stride+4*(122+i); };
    auto fill=[&](int left,int top,int w,int h,int value) {
        for(int j=top;j<top+h;++j) std::memset(pixel(left,j),value,4*w);
    };
    auto symbol=[&](bool empty) { return competing_symbol(f,142,30,0,empty); };
    auto veto=[&]() { return competing_distance(f,0); };
    for(int j=28;j<96;++j) for(int i=237;i<346;++i) {
        const int row=j-47,u=i-244;
        const bool fork=row>=0 && ((row<=32 && 5*u>=2*row && 5*u<2*row+50) ||
                                   (5*u>=125-2*row && 5*u<175-2*row) ||
                                   (row>=42 && u>=5 && u<11));
        const int a=i-302,h=j-65;
        const bool ring=a*a+h*h<=17*17 && a*a*100+h*h*49>=4900;
        const bool shaft=i>=310 && i<=319 && j>=35 && j<=82;
        std::memset(pixel(i,j),fork || ring || shaft ? 255 : 0,3);
    }
    assert(veto());
    reject(b);
    ParsedBanner row;
    row.dist_text="100";
    row.unit=cp::kombi::U_YD;
    fill(165,95,1,1,255);
    assert(!distance_evidence(f,228,40,364,0,row,32,DistanceUse::competing));
    fill(165,95,1,1,0);
    auto overlap=[&](bool old) {
        Banner combined(false,true);
        for(int j=0;j<167;++j)
            std::memcpy(combined.data()+(12+j)*combined.stride+4*122,pixel(0,j),4*487);
        if(!old) reject(combined);
        else {
            Reading out;
            assert(read_banner(combined.data(),1440,540,combined.stride,out));
            assert(out.layout==1 && out.direction==6);
        }
    };
    overlap(false);
    fill(20,18,84,78,0);
    assert(veto());
    assert(symbol(true) && !symbol(false));
    overlap(false);
    // Pause buttons are unrelated content beside a weaker label.
    fill(40,40,8,36,255);
    fill(60,40,8,36,255);
    assert(!veto());
    overlap(true);
    fill(20,18,84,78,0);
    fill(160,95,3,1,255);
    assert(!veto());

    // The compressed decimal passes only the veto threshold. The
    // equally compressed whole number cannot use the decimal exception.
    Banner label(true,false);
    label.miles(false);
    auto place=[&](bool decimal,int scale,int rise,int height) {
        for(int j=28;j<96;++j) for(int i=118;i<450;++i) {
            const int x=118+100*(i-118)/scale,y=35+100*(j-35-rise)/height;
            int p=0;
            if(y>=28 && y<96 && x<340) {
                if(decimal && x>=140 && x<160)
                    p=x>=146 && x<=154 && y>=73 && y<=81 ? 255 : 0;
                else {
                    const int col=x+(decimal && x>=160 ? 30 : 0);
                    p=label.data()[(12+y)*label.stride+4*(122+col)];
                }
            }
            std::memset(pixel(i,j),p,3);
        }
    };
    place(false,67,0,100);
    assert(!veto());
    place(true,67,0,100);
    assert(veto());
    reject(b);
    fill(111,35,3,44,80);
    assert(!veto());
    fill(111,35,3,44,0);
    place(false,100,15,78);
    assert(veto());
    fill(122,95,1,1,255);
    assert(!veto());

    Banner marked(false,false);
    std::copy(marked.bytes.begin(),marked.bytes.end(),b.bytes.begin());
    // Unresolved leading glyph. Never treat it as a digit.
    fill(118,28,27,68,0);
    fill(125,36,8,46,255);
    fill(118,46,24,8,255);
    fill(130,74,11,8,255);
    assert(veto());
    reject(b);
    overlap(false);
    fill(20,18,84,78,0);
    assert(!veto());
    overlap(true);
    fill(138,95,1,1,48);
    assert(!veto());

    const Banner pale(false,true);
    const FrameView inverted(pale.data(),1440,540,pale.stride,FMT_BGRX);
    assert(competing_symbol(inverted,900,37,255,false));
    for(bool right:{false,true}) {
        marked.returning(right,false);
        for(int j=18;j<96;++j) std::memcpy(pixel(20,j),marked.data()+(12+j)*marked.stride+4*142,4*84);
        assert(symbol(false));
    }
    fill(20,18,84,78,0);
    for(int j=31;j<77;++j) for(int i=25;i<73;++i) pixel(i,j)[1]=255;
    assert(!symbol(false));
    fill(20,18,84,78,0);
    fill(37,34,41,9,255);
    assert(!symbol(false));
    fill(37,34,9,40,255);
    assert(!symbol(false));
    fill(65,34,9,40,255);
    assert(symbol(false));
    fill(40,68,32,8,255);
    assert(!symbol(false));
    fill(20,18,84,78,0);
    fill(38,33,38,43,255);
    assert(!symbol(false));
    // Short, wide, solid or closed shapes are not enough.
    auto strokes=[&](int w,int h,int leg,int gap) {
        fill(20,18,84,78,0);
        fill(34,33,w,h,255);
        fill(34,33,leg,40,255);
        if(gap) fill(34+gap,33,leg,40,255);
        assert(!symbol(false));
    };
    strokes(20,6,6,0);
    strokes(40,18,7,0);
    strokes(40,7,4,16);
    strokes(40,7,2,34);
    fill(20,18,84,78,0);
    fill(37,34,8,40,255);
    fill(37,66,40,6,255);
    assert(!symbol(false));
}

void dashboard_transitions() {
    // Both positions can independently say "10 m" after a stripe hides
    // the centre of the last zero. Even an agreeing pair must stay blank.
    for(bool right:{false,true}) for(bool dark:{false,true}) {
        const Banner src(right,true),opposite(!right,true);
        const int bg=dark ? 0 : 255;
        auto card=[&](int top,bool previous=false) {
            Banner b;
            std::fill(b.bytes.begin(),b.bytes.end(),128);
            for(int y=0;y<144;++y) for(int x=880;x<1422;++x) {
                const int v=(previous ? opposite : src).data()[(y+19)*src.stride+4*x];
                std::memset(b.data()+(y+top)*b.stride+4*x,dark ? 255-v : v,3);
            }
            return b;
        };
        for(int top:{5,19,37,55}) {
            Banner clean=card(top);
            Reading o;
            assert(read_banner(clean.data(),1440,540,clean.stride,o));
            assert(o.direction==(right ? 7 : 6) && o.unit==3 && o.layout==1 &&
                   o.distance_m==100 && !std::strcmp(o.digits,"100"));
            for(int x:{1080,1082}) {
                Banner b=clean;
                for(int y=34;y<84;++y)
                    std::memset(b.data()+(y+top)*b.stride+4*x,bg,12*4);
                reject(b);
            }
            // A dim opposite turn superimposed during an animation.
            for(int y=25;y<93;++y) for(int x=908;x<972;++x) {
                const int offset=(y+19)*src.stride+4*x;
                if(src.data()[offset] && !opposite.data()[offset])
                    std::memset(clean.data()+(y+top)*clean.stride+4*x,dark ? 193 : 62,3);
            }
            reject(clean);
        }
        // A sweep leaves part of the old turn above the new icon window.
        Banner b=card(5,true);
        const Banner lower=card(55);
        std::copy(lower.bytes.begin()+62*b.stride,lower.bytes.end(),b.bytes.begin()+62*b.stride);
        reject(b);
    }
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
    bad=columns; bad[34]=span(6,49); assert(!turn_shape(bad)); // second stem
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
        assert(supported(p)==(d==DIR_LEFT || d==DIR_RIGHT || d==DIR_UTURN_LEFT || d==DIR_UTURN_RIGHT));
    }
    p=valid; p.arrival=true; assert(!supported(p));
    p=valid; p.valid=false; assert(!supported(p));
    p=valid; p.roundabout_exit=1; assert(!supported(p));
    p=valid; p.distance_m=0; assert(!supported(p));
    p=valid; p.dist_score=0.80f; assert(supported(p));
    p.dist_score=1.01f; assert(!supported(p));
    p.dist_score=std::numeric_limits<float>::quiet_NaN(); assert(!supported(p));
    p=valid; p.direction=DIR_LEFT; assert(!agree(valid,p));
    p=valid; p.layout=1; assert(!agree(valid,p));
    p=valid; p.arrival=true; assert(!agree(valid,p));
    p=valid; p.roundabout_exit=2; assert(!agree(valid,p));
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

void numeral_shapes() {
    using f15card::detail::numeral_shape;
    using f15card::detail::nearby_strokes;
    constexpr int h=f15card::detail::strip_height;
    // Fractional drawing positions can move a vertical stroke one pixel
    // either way. A two-column shift or missing row is different evidence.
    std::vector<unsigned char> centre(3*h,0),left(2*h,0),right(4*h,0);
    for(int j=5;j<55;++j) {
        centre[h+j]=left[j]=right[2*h+j]=1;
    }
    assert(nearby_strokes(centre,centre));
    assert(nearby_strokes(centre,left) && nearby_strokes(left,centre));
    assert(nearby_strokes(centre,right) && nearby_strokes(right,centre));
    assert(!nearby_strokes(right,left) && !nearby_strokes(left,right));
    right[2*h+25]=0;
    assert(!nearby_strokes(centre,right));
    left.resize(h);
    centre.resize(2*h);
    assert(nearby_strokes(centre,left)); // The final column lies past b's width.
    assert(!nearby_strokes(left,std::vector<unsigned char>(h,0)));
    std::vector<unsigned char> glyph(24*h,0);
    auto block=[&](int first,int last,int value) {
        for(int x=3;x<21;++x) for(int j=first;j<last;++j) glyph[x*h+j]=value;
    };
    auto hole=[&](int first,int last) {
        for(int x=7;x<17;++x) for(int j=first;j<last;++j) glyph[x*h+j]=0;
    };
    block(8,56,1);
    glyph[10*h+13]=0; // A pinhole alone cannot make a six or a zero.
    assert(numeral_shape('5',glyph) && !numeral_shape('6',glyph));
    assert(numeral_shape('4',glyph) && numeral_shape('.',glyph));
    hole(14,26);
    assert(numeral_shape('9',glyph) && !numeral_shape('0',glyph));
    assert(numeral_shape('9',glyph,true) && !numeral_shape('6',glyph,true));
    // A blank middle row disconnects the stroke below the upper loop.
    auto splitNine=glyph;
    for(int x=0;x<24;++x) splitNine[x*h+32]=0;
    assert(numeral_shape('9',splitNine) && !numeral_shape('9',splitNine,true));
    assert(!numeral_shape('5',glyph) && numeral_shape('4',glyph));
    hole(38,50);
    assert(numeral_shape('8',glyph) && !numeral_shape('3',glyph));
    block(14,26,1);
    assert(numeral_shape('6',glyph) && !numeral_shape('0',glyph));
    assert(numeral_shape('6',glyph,true) && !numeral_shape('9',glyph,true));
    // A clipped slashed zero can leave a single pocket rising too high.
    hole(28,50);
    assert(numeral_shape('6',glyph,true));
    hole(26,50);
    assert(numeral_shape('6',glyph) && !numeral_shape('6',glyph,true));
    hole(14,50);
    assert(numeral_shape('0',glyph) && !numeral_shape('8',glyph));
    assert(!numeral_shape('6',glyph,true) && !numeral_shape('9',glyph,true));
    // Break the left stroke. A pocket connected to the outside is open.
    for(int x=1;x<10;++x) glyph[x*h+23]=0;
    assert(!numeral_shape('0',glyph) && numeral_shape('3',glyph));

    // The Standard display adds a stroke check to the existing hole
    // check. A zero cut open on the left must not masquerade as a one.
    assert(numeral_shape('1',glyph));
    assert(!numeral_shape('1',glyph,true));
    assert(numeral_shape('1',centre,true));
    assert(!numeral_shape('1',right,true));
    // The visible part of a clipped loop can still cover 80% of a
    // column. A one needs a longer stem to confirm the same reading.
    auto sliver=centre;
    for(int y=47;y<55;++y) { sliver[h+y]=0; sliver[y]=1; }
    assert(numeral_shape('1',sliver) && !numeral_shape('1',sliver,true));

    // A clipped four may retain a solid stem and a projecting crossbar.
    std::vector<unsigned char> four(12*h,0);
    for(int y=6;y<56;++y) for(int x=5;x<9;++x) four[x*h+y]=1;
    assert(numeral_shape('1',four,true));
    auto gap=four;
    for(int x=0;x<12;++x) gap[x*h+36]=0;
    assert(!numeral_shape('1',gap,true));
    for(int y=36;y<41;++y) for(int x=9;x<12;++x) four[x*h+y]=1;
    assert(numeral_shape('1',four) && !numeral_shape('1',four,true));

    // A seven needs a flat top, unlike the rounded crown of a two.
    std::vector<unsigned char> seven(24*h,0);
    for(int y=8;y<51;++y) for(int x=0;x<24;++x) seven[x*h+y]=y<13 || x>=18;
    assert(numeral_shape('7',seven,true));
    for(int y=8;y<10;++y) for(int x=0;x<9;++x) seven[x*h+y]=0;
    assert(numeral_shape('7',seven) && !numeral_shape('7',seven,true));

    // A six carries ink near its right edge through the middle.
    std::vector<unsigned char> six(24*h,0);
    for(int x=3;x<21;++x) for(int y=8;y<56;++y)
        six[x*h+y]=x<7 || x>=17 || y<38 || y>50;
    assert(numeral_shape('6',six,true));
    // Allow a slight edge shift but reject the waist of a clipped eight.
    auto waist=six;
    for(int y=27;y<33;++y) for(int x=3;x<5;++x) waist[x*h+y]=0;
    assert(numeral_shape('6',waist,true));
    // Rotate the mask half a turn to exercise the right edge of a nine.
    std::vector<unsigned char> nine(waist.rbegin(),waist.rend());
    assert(numeral_shape('9',nine,true));
    for(int y=28;y<32;++y) for(int x=5;x<7;++x) waist[x*h+y]=0;
    assert(numeral_shape('6',waist) && !numeral_shape('6',waist,true));
    nine.assign(waist.rbegin(),waist.rend());
    assert(numeral_shape('9',nine) && !numeral_shape('9',nine,true));
    for(int x=17;x<21;++x) for(int y=28;y<36;++y) six[x*h+y]=0;
    assert(numeral_shape('6',six) && !numeral_shape('6',six,true));
    for(int x=0;x<24;++x) six[x*h+32]=0;
    assert(!numeral_shape('6',six,true));

    // Use a tight left bound, as in the actual distance strip.
    for(int y=8;y<56;++y) if(y!=23) glyph[y]=1;
    for(char digit:{'3','5'}) {
        auto stroke=glyph;
        if(digit=='3') {
            // The centre arm of a three ends partway across the glyph.
            for(int y=25;y<39;++y) for(int x=0;x<17;++x)
                stroke[x*h+y]=x>=7 && y>=29 && y<=35;
            // A three also turns inward on the right, unlike a clipped nine.
            for(int y=8;y<56;++y) if(y<28 || y>35)
                for(int x=21;x<24;++x) stroke[x*h+y]=1;
            auto straight=stroke;
            for(int y=28;y<36;++y) for(int x=21;x<24;++x) straight[x*h+y]=1;
            assert(numeral_shape('3',straight) && !numeral_shape('3',straight,true));
            for(int edge:{4,14}) {
                auto damaged=stroke;
                for(int y=29;y<=35;++y) for(int x=0;x<17;++x) damaged[x*h+y]=x>=edge;
                assert(numeral_shape(digit,damaged) && !numeral_shape(digit,damaged,true));
            }
        } else {
            auto rounded=stroke;
            for(int y=8;y<10;++y) for(int x=0;x<9;++x) rounded[x*h+y]=0;
            assert(numeral_shape(digit,rounded) && !numeral_shape(digit,rounded,true));
        }
        assert(numeral_shape(digit,stroke,true));
        auto shortTail=stroke;
        for(int y=40;y<56;++y) shortTail[y]=0;
        assert(!numeral_shape(digit,shortTail,true));
        for(bool top:{false,true}) {
            auto cut=stroke;
            for(int x=0;x<5;++x) for(int y=0;y<24;++y)
                cut[x*h+(top?y:y+40)]=0;
            assert(numeral_shape(digit,cut));
            assert(!numeral_shape(digit,cut,true));
        }
    }

    // Open only the bottom loop of an eight. A straight cut across the
    // left rim leaves the upper hole but no convincing tail for a nine.
    std::fill(glyph.begin(),glyph.end(),0);
    block(8,56,1);
    hole(14,26);
    hole(38,50);
    for(int x=0;x<10;++x) for(int y=36;y<56;++y) glyph[x*h+y]=0;
    assert(numeral_shape('9',glyph) && !numeral_shape('9',glyph,true));
    for(int x=6;x<10;++x) for(int y=50;y<56;++y) glyph[x*h+y]=1;
    assert(!numeral_shape('9',glyph,true)); // flat left edge
    for(int y=50;y<54;++y) glyph[6*h+y]=0;
    assert(!numeral_shape('9',glyph,true)); // sharp inward notch
    for(int y=40;y<56;++y) {
        const int edge=6+(55-y)/2;
        for(int x=0;x<21;++x) glyph[x*h+y]=x>=edge;
    }
    assert(numeral_shape('9',glyph,true));  // diagonal tail
    // A diagonal tail can coexist with the inward waist of an eight.
    auto indented=glyph;
    for(int y=30;y<34;++y) for(int x=17;x<21;++x) indented[x*h+y]=0;
    assert(numeral_shape('9',indented) && !numeral_shape('9',indented,true));
    auto pinched=glyph;
    for(int x=3;x<8;++x) for(int y=28;y<36;++y) pinched[x*h+y]=0;
    assert(numeral_shape('9',pinched) && !numeral_shape('9',pinched,true));
    auto broken=glyph;
    for(int x=0;x<24;++x) broken[x*h+45]=0;
    assert(!numeral_shape('9',broken,true)); // gap in the diagonal
    for(int y=40;y<56;++y) for(int x=0;x<21;++x)
        glyph[x*h+y]=x>6 || (x==6 && y==55);
    assert(!numeral_shape('9',glyph,true)); // nearly vertical tail
    for(int x=3;x<7;++x) for(int y=52;y<56;++y) glyph[x*h+y]=1;
    assert(numeral_shape('9',glyph,true));  // rounded tail
}

void unit_fragments() {
    for(bool split:{false,true}) for(bool right:{false,true}) {
        Banner b(right,split);
        const int x=(split ? 880 : 122)+305, y=(split ? 19 : 12)+81;
        // The clipped final letter in "mi" can leave a one-pixel-high
        // line after the m. The existing text parser still reports metres.
        std::memset(b.data()+y*b.stride+4*x,split ? 0 : 255,6*4);
        assert(parse(b).unit==cp::kombi::U_M);
        reject(b);
    }
}

void fading_labels() {
    for(bool split:{false,true}) for(bool right:{false,true}) {
        const Banner clean(right,split);
        const int x=(split ? 880 : 122)+118, y=(split ? 19 : 12)+28;
        const int bg=split ? 255 : 0;
        // Move the entire 100 m label to the right as if a leading 1
        // had been erased during an app switch. An otherwise complete
        // arrow, digits and unit can still agree on the wrong distance.
        Banner wiped=clean;
        for(int j=0;j<68;++j) {
            auto* p=wiped.data()+(y+j)*wiped.stride+x*4;
            std::memmove(p+28*4,p,200*4);
            std::memset(p,bg,28*4);
        }
        assert(parse(wiped).dist_text=="100");
        reject(wiped);
        // The i in "mi" fades or becomes colored while the reader still
        // sees a strong m. Cover both polarities and a broken i with dot.
        for(int level:{1,8,24,32,72,96,255}) {
            Banner suffix=clean;
            for(int j=8;j<54;++j) {
                if(j>=16 && j<22) continue;
                for(int i=0;i<7;++i) {
                    auto* p=suffix.data()+(y+j)*suffix.stride+4*(x+187+i);
                    std::memset(p,split ? 255-level : level,3);
                    if(level==255) p[0]=bg;
                }
            }
            assert(parse(suffix).unit==cp::kombi::U_M);
            reject(suffix);
        }
        // A faint uniform background or scattered compression noise in
        // the same columns has no coherent vertical stem.
        for(bool flat:{false,true}) {
            Banner noisy=clean;
            for(int j=0;j<68;++j) {
                int shade=flat ? 8 : 1+j%11;
                std::memset(noisy.data()+(y+j)*noisy.stride+4*(x+187),split ? 255-shade : shade,7*4);
            }
            Reading o;
            assert(read_banner(noisy.data(),1440,540,noisy.stride,o));
            assert(o.unit==cp::kombi::U_M && o.distance_m==100);
        }
        // A soft edge contiguous with the m is not a second character.
        // Move the same weak stem past a gap and it can be a fading i.
        Banner edge=clean;
        auto stripe=[&](int column,int level,int length) {
            for(int j=33;j<33+length;++j)
                std::memset(edge.data()+(y+j)*edge.stride+4*(x+180+column),split ? 255-level : level,3);
        };
        stripe(1,56,19);
        stripe(2,4,20);
        stripe(3,1,17);
        Reading o;
        assert(read_banner(edge.data(),1440,540,edge.stride,o));
        assert(o.unit==cp::kombi::U_M && o.distance_m==100);
        for(int i=4;i<=6;++i) stripe(i,1,17);
        reject(edge);
    }
}

void strokes() {
    // Test the independent column check apart from font recognition.
    // A wide empty section cannot stand in for a missing digit.
    using namespace cp::kombi;
    Banner b;
    std::fill(b.bytes.begin(),b.bytes.end(),0);
    const cp::waze::FrameView frame(b.data(),1440,540,b.stride,cp::waze::FMT_BGRX);
    ParsedBanner p;
    auto label=[&](const char* digits,int unit) {
        p.unit=unit; p.dist_text=digits;
        return f15card::detail::distance_evidence(frame,0,0,256,0,p);
    };
    auto mark=[&](int x) {
        for(int y=15;y<45;++y) std::memset(b.data()+y*b.stride+x*4,255,6*4);
    };
    auto zero=[&](int x) {
        for(int y=19;y<41;++y) std::memset(b.data()+y*b.stride+(x+2)*4,0,2*4);
    };
    for(int y=15;y<45;++y) b.data()[y*b.stride+48*4+1]=255; // saturated fleck
    mark(20); mark(31); mark(62);
    assert(!label("10",U_M)); // Three solid bars have no zero.
    zero(31);
    assert(label("10",U_M) && !label("100",U_M));
    mark(31);
    assert(label("11",U_M));
    std::memset(b.data()+16*b.stride+31*4,0,4);
    assert(label("11",U_M)); // One fractional edge pixel.
    std::memset(b.data()+16*b.stride+31*4,0,6*4);
    assert(!label("11",U_M)); // A missing row on either copy is ambiguous.
    mark(31);
    std::memset(b.data()+16*b.stride+20*4,0,6*4);
    assert(!label("11",U_M));
    mark(20);
    for(int j:{0,67}) {
        auto* edge=b.data()+j*b.stride+20*4;
        std::memset(edge,255,3*4);
        assert(!label("11",U_M));
        std::memset(edge,0,3*4);
    }
    // The right edge of a glyph may have a thin column. A separate
    // horizontal mark after the last unit is a different observation.
    for(int x:{26,68,71,72,73}) {
        std::memset(b.data()+10*b.stride+x*4,255,4);
        assert(label("11",U_M)==(x<73));
    }
    std::memset(b.data()+10*b.stride+25*4,0,(74-25)*4);
    mark(74); mark(82);
    assert(label("1.2",U_KM) && label("1.2",U_MI));
    zero(62);
    assert(label("110",U_YD) && label("110",U_FT));
    mark(126);
    assert(!label("1100",U_FT));

    // A broad gap before the last digit of km/mi can conceal a decimal.
    // Keep uniform letter spacing and the larger gap before a unit.
    for(int unit:{U_KM,U_MI}) {
        auto spaced=[&](int digits,int letters) {
            std::fill(b.bytes.begin(),b.bytes.end(),0);
            mark(20);
            mark(26+digits);
            mark(59);
            mark(65+letters);
            return label("11",unit);
        };
        assert(spaced(6,2));
        assert(!spaced(7,3));
        assert(!spaced(11,2));
        assert(spaced(7,4));
        assert(spaced(9,9));
    }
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
    returning();
    four_digit_labels();
    competing_distances();
    secondary_conflicts();
    dashboard_transitions();
    impostors(false);
    impostors(true);
    roundabout(false,false);
    roundabout(false,true);
    roundabout(true,false);
    roundabout(true,true);
    outlines();
    bad_frames();
    policy();
    numeral_shapes();
    unit_fragments();
    fading_labels();
    strokes();
    distances();
    std::puts("Waze banner reader: synthetic full-screen and dashboard checks passed.");
}
