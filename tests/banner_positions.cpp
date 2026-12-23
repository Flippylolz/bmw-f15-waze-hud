// Optional synthetic experiment. No files, external images or target device.
#include "banner_fixture.hpp"
#include "f15_card.h"
#include "f15_read_banner.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <map>
#include <string>

namespace {
using f15card_test::Banner;
constexpr int positions[]={5,19,37,55};
struct Count { int total=0, shown=0; };
std::map<std::string,Count> counts;

bool check(const Banner& b,const std::string& group,int right,int metres=100,bool split=true) {
    auto& count=counts[group];
    ++count.total;
    f15card::Reading o;
    if(!f15card::read_banner(b.data(),1440,540,b.stride,o)) return false;
    assert(metres && o.direction==(right ? 7 : 6) && o.layout==split && !o.exit_number);
    assert(o.unit==3 && o.distance_m==metres && std::to_string(metres)==o.digits);
    ++count.shown;
    return true;
}

void put(Banner& b,int x,int y,int c) {
    unsigned char* p=b.data()+4*(880+x)+y*b.stride;
    p[0]=p[1]=p[2]=static_cast<unsigned char>(c);
}

bool ink(const Banner& b,int x,int y) {
    return x>=0 && x<542 && y>=0 && y<144 && !b.data()[4*(880+x)+(19+y)*b.stride];
}

void pair(Banner& b,int right,int metres,bool expected);

void dashboard(int dir,int y,bool dark) {
    const Banner model[]={Banner(false,true),Banner(true,true)};
    Banner b(true,true);
    int bg=dark ? 0 : 255,fg=255-bg;
    auto restore=[&]() {
        for(int j=0;j<210;++j) for(int i=0;i<542;++i)
            put(b,i,j,j>=y && j<y+144 ? (ink(model[dir],i,j-y) ? fg : bg) : 128);
    };
    restore();
    assert(check(b,"clean",dir));

    // Stripes may cross empty space. Accept the correct result or a blank.
    auto masks=[&](const std::vector<unsigned char>& saved,bool arrow,
                   int x1,int step,int metres,const char* group) {
        int x0=arrow ? 28 : 118,y0=arrow ? 25 : 34,y1=arrow ? 93 : 84;
        for(bool vertical:{true,false})
            for(int pos=vertical ? x0 : y0;pos<(vertical ? x1 : y1);pos+=step)
                for(int w:{1,3,7,12}) {
                    auto stripe=[&](bool masked) {
                        for(int j=vertical ? y0 : pos;j<(vertical ? y1 : pos+w);++j)
                            for(int i=vertical ? pos : x0;i<(vertical ? pos+w : x1);++i)
                                put(b,i,y+j,masked ? bg : saved[(y+j)*b.stride+4*(880+i)]);
                    };
                    stripe(true);
                    check(b,group,dir,metres);
                    stripe(false);
                }
    };

    // Reuse the same 1, 0 and m shapes. Alter the character count,
    // unit spacing and position of a stripe across any individual zero.
    int metres=1;
    for(int zeros=0;zeros<=3;++zeros,metres*=10) for(int gap:{-4,0,4}) {
        restore();
        const int unit=249+44*(zeros-2)+gap;
        for(int j=0;j<144;++j) for(int i=146;i<542;++i) {
            bool active=i<146+44*zeros && ink(model[dir],146+(i-146)%44,j);
            if(i>=unit && i<unit+51) active=ink(model[dir],i-unit+249,j);
            put(b,i,y+j,active ? fg : bg);
        }
        const bool ok=check(b,"metres_"+std::to_string(metres),dir,metres);
        assert(ok || metres==1000);
        if(metres==1000) pair(b,dir,metres,ok);
        const auto saved=b.bytes;
        if(!gap && metres==100) {
            masks(saved,true,92,2,100,"arrow_mask");
            masks(saved,false,300,2,100,"text_mask");
        }
        if(!gap && metres==1000) masks(saved,false,344,4,1000,"long_mask");
        for(int n=0;n<zeros;++n) for(int off:{-8,-4,0}) for(int w:{7,12,16}) {
            int x=165+44*n+off;
            for(int j=34;j<84;++j) for(int i=x;i<x+w;++i) put(b,i,y+j,bg);
            check(b,"split_digit",dir,0);
            for(int j=34;j<84;++j) for(int i=x;i<x+w;++i)
                put(b,i,y+j,saved[(y+j)*b.stride+4*(880+i)]);
        }
    }

    // Recombine the two independent digit shapes. A reader that assumes
    // every four-digit label is 1000 m will fail on all seven alternatives.
    for(int code=1;code<8;++code) for(int gap:{4,6,9,12}) for(int shade:{fg,dark ? 205 : 50}) {
        restore();
        for(int j=34;j<84;++j) for(int i=118;i<300;++i) put(b,i,y+j,bg);
        int x=118,value=1;
        auto glyph=[&](int from,int width) {
            for(int j=34;j<84;++j) for(int i=0;i<width;++i)
                if(ink(model[dir],from+i,j)) put(b,x+i,y+j,shade);
            x+=width;
        };
        glyph(118,22);
        for(int n=0;n<3;++n) {
            const int one=(code>>n)&1;
            x+=gap;
            glyph(one ? 118 : 146,one ? 22 : 39);
            value=value*10+one;
        }
        x+=20;
        glyph(249,51);
        assert(check(b,"mixed_metres",dir,value));
    }

    // Superimpose opposite arrows, then wipe between them. Keep only
    // transitions where at least one third of each arrow is visible.
    for(int z:positions) {
        for(int shift:{-12,0,12}) for(int alpha:{255,193}) {
            restore();
            for(int j=0;j<144;++j) for(int i=0;i<542;++i) {
                if(z+j<y || z+j>=y+144) put(b,i,z+j,bg);
                if(i>=28 && i<92 && ink(model[1-dir],i,j))
                    put(b,i+shift,z+j,ink(model[dir],i+shift,z+j-y) ? fg : (dark ? alpha : 255-alpha));
            }
            check(b,"two_arrows",dir,0);
        }
        if(z<y) continue;
        for(int cut=y+30;cut<z+88;cut+=3) for(bool text:{false,true}) {
            int upper=0,lower=0,all=0;
            for(int j=0;j<144;++j) for(int i=28;i<92;++i) {
                if(ink(model[dir],i,j)) { ++all; upper+=(j+y<cut); }
                lower+=ink(model[1-dir],i,j) && j+z>=cut;
            }
            if(3*upper<all || 3*lower<all) continue;
            restore();
            for(int j=y;j<z+144;++j) for(int i=0;i<542;++i) {
                bool bottom=j>=cut && (text || i<110);
                put(b,i,j,ink(model[bottom ? 1-dir : dir],i,j-(bottom ? z : y)) ? fg : bg);
            }
            check(b,text ? "wipe_both" : "wipe_icon",dir,0);
        }
    }
}

// Check the public SDK too. Each pair uses a fresh test session and a
// static scene at two generated instants. Verify every published pixel
// against the 100 m references from banner_session.cpp or the 1000 m
// reference pixels the original reader already produced at Dashboard y=19.
void pair(Banner& b,int right,int metres,bool expected) {
    static uint64_t session=0;
    static f15_card card;
    ++session;
    assert(f15_card_open(&card,session));
    f15_card_frame f{session,50,73,1,1,1,1440,540,uint32_t(b.stride)};
    auto first=f15_card_push(&card,90,&f,b.data(),b.size()).display;
    assert(!first.bgra && first.event==(expected ? F15_READ_NONE : F15_READ_CLEAR));
    f.route_ms+=333;
    f.captured_ms+=333;
    b.bytes[3]^=0x40; // unused X byte
    auto r=f15_card_push(&card,417,&f,b.data(),b.size()).display;
    if(expected) {
        assert(r.event==F15_READ_BITMAP && r.expires_ms==1583 && r.bgra);
        uint32_t hash=2166136261u;
        for(int i=0;i<F15_READ_BYTES;++i) hash=(hash^r.bgra[i])*16777619u;
        const uint32_t reference=metres==1000 ? (right ? 0xab3e4057u : 0x589f46d7u)
                                              : (right ? 0xc03faaacu : 0xa90d232cu);
        assert(hash==reference);
        assert(f15_card_tick(&card,1583).display.clear);
    } else assert(r.event==F15_READ_CLEAR && !r.bgra);
    f15_card_stop(&card,F15_READ_END);
}

void variations() {
    unsigned total=0;
    for(int right:{0,1}) for(int y:{12,19,37,55,5}) for(int light=0;light<1+(y!=12);++light) {
        const bool dash=y!=12;
        Banner original(right,dash);
        int sx=dash ? 880 : 122,sy=dash ? 19 : 12,w=dash ? 542 : 487,h=dash ? 144 : 167;
        auto stroke=[&](int i,int j) {
            if(i<0 || j<0 || i>=w || j>=h) return false;
            return (original.bytes[(j+sy)*original.stride+(sx+i)*4]>127)!=dash;
        };
        for(int dx:{-3,0,3}) for(int dy:{-2,0,2}) for(int a:{0,1,2}) for(int noise:{0,6,12}) {
            Banner b(right,dash,64);
            std::fill(b.bytes.begin(),b.bytes.end(),128);
            uint32_t seed=1301+total++;
            for(int j=0;j<h;++j) for(int i=0;i<w;++i) {
                int f=stroke(i,j)*(8-2*a)+a*(stroke(i-1,j)+stroke(i,j-1));
                seed=1664525u*seed+1013904223u;
                int n=int((seed>>7)%(1+noise*2))-noise;
                int c=24+26*(light ? 8-f : f)+n;
                unsigned char* dst=&b.bytes[(y+j+dy)*b.stride+4*(sx+i+dx)];
                dst[0]=uint8_t(c+3); dst[1]=uint8_t(c); dst[2]=uint8_t(c-2); dst[3]=uint8_t(seed>>24);
            }
            const bool expected=check(b,"pairs",right,100,dash);
            assert(expected || a!=0);
            pair(b,right,100,expected);
        }
    }
    assert(total==1458);
}
} // namespace

int main() {
    for(int dir:{0,1}) for(int y:positions) for(bool dark:{false,true}) dashboard(dir,y,dark);
    variations();
    int total=0;
    for(const auto& item:counts) {
        const auto& c=item.second;
        total+=c.total;
        std::printf("%-14s %5d cases %5d exact %5d blank\n",item.first.c_str(),c.total,c.shown,c.total-c.shown);
    }
    assert(total==12744+2592+192+1458+4480+896);
}
