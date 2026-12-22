// Optional synthetic experiment. No production transform or capture input.
#include "banner_fixture.hpp"
#include "f15_read_banner.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <cstring>

namespace {
using f15card_test::Banner;
using f15card::Reading;

struct Picture {
    int w,h;
    std::vector<unsigned char> data;
    Picture(int width,int height)
        : w(width),h(height),data(static_cast<std::size_t>(w)*h*4,128) {}
    explicit Picture(const Banner& b) : w(b.width),h(b.height),data(b.bytes) {}

    int gray(int x,int y) const { return data[(y*w+x)*4]; }

    // Sample the monochrome synthetic card at pixel centres. Outside
    // the image use the same mid-grey as the synthetic background.
    unsigned char sample(double x,double y,bool linear) const {
        if(x<-.5 || y<-.5 || x>=w-.5 || y>=h-.5) return 128;
        if(!linear) return gray(int(x+.5),int(y+.5));
        x=std::max(0.,x); y=std::max(0.,y);
        const int x0=int(x),y0=int(y),x1=std::min(w-1,x0+1),y1=std::min(h-1,y0+1);
        const double u=x-x0,v=y-y0;
        const double a=(1-u)*gray(x0,y0)+u*gray(x1,y0);
        const double b=(1-u)*gray(x0,y1)+u*gray(x1,y1);
        return static_cast<unsigned char>((1-v)*a+v*b+.5);
    }

    bool read(Reading& out) const { return f15card::read_banner(&data[0],w,h,w*4,out); }
};

enum Mode { Stretch, Fit, TopFit, Crop };

struct Transform {
    double sx,sy,ox,oy;
    Transform(int w,int h,int mode) : sx(w/1440.),sy(h/540.) {
        if(mode==Fit || mode==TopFit) sx=sy=std::min(sx,sy);
        if(mode==Crop) sx=sy=std::max(sx,sy);
        ox=(w-1440*sx)/2;
        oy=mode==TopFit ? 0 : (h-540*sy)/2;
    }

    void apply(const Picture& src,Picture& dest,bool linear,bool inverse) const {
        for(int y=0;y<dest.h;++y) for(int x=0;x<dest.w;++x) {
            double u=(inverse ? (x+.5)*sx+ox : (x+.5-ox)/sx)-.5;
            double v=(inverse ? (y+.5)*sy+oy : (y+.5-oy)/sy)-.5;
            unsigned char *p=&dest.data[4*(y*dest.w+x)];
            p[0]=p[1]=p[2]=src.sample(u,v,linear);
            p[3]=255;
        }
    }
};

template<class T> bool expected(const T& p,int right,int split) {
    return p.layout==split && p.direction==6+right && p.unit==3 && p.distance_m==100;
}

struct Result {
    int correct,wrong,blank;
    void count(bool accepted,bool match) {
        if(!accepted) ++blank;
        else if(match) ++correct;
        else ++wrong;
    }
    void parser(const Picture& b,int right,int split) {
        using namespace cp::waze;
        const ParsedBanner p=parseFrame(FrameView(&b.data[0],b.w,b.h,b.w*4,FMT_BGRX));
        count(p.valid && p.dist_score>=0.80f,expected(p,right,split));
    }
};

void check(int w,int h,int mode,bool experiment) {
    const Transform t(w,h,mode);
    Picture small(w,h),restored(1440,540);
    Result direct={},resized={},guarded={};
    for(int right=0;right<2;++right) for(int split=0;split<2;++split) {
        const Picture full(Banner(right,split,0));
        Reading out;
        assert(full.read(out) && expected(out,right,split));
        if(!experiment) {
            // Present a real scaled card in the fast regression test too.
            t.apply(full,small,true,false);
            assert(!small.read(out) && !out.direction && !out.digits[0]);
            continue;
        }
        for(int linear=0;linear<2;++linear) {
            t.apply(full,small,linear,false);
            assert(!small.read(out)); // a plausible picture must still be rejected
            direct.parser(small,right,split);
            t.apply(small,restored,linear,true);
            resized.parser(restored,right,split);
            const bool accepted=restored.read(out);
            guarded.count(accepted,expected(out,right,split));
        }
    }
    if(experiment) {
        const char *names[]={"stretch","fit","top-fit","crop"};
        std::printf("%dx%d %-7s %d/%d/%d  %d/%d/%d  %d/%d/%d\n",w,h,names[mode],
            direct.correct,direct.wrong,direct.blank,resized.correct,resized.wrong,resized.blank,
            guarded.correct,guarded.wrong,guarded.blank);
    }
}
} // namespace

int main(int argc,char **argv) {
    const bool experiment=argc==2 && !std::strcmp(argv[1],"--experiment");
    if(argc!=1 && !experiment) return 2;
    if(experiment) std::puts("Correct/wrong/blank per 8. Parser >=0.80 direct, restored, then guarded restored.");
    const int sizes[][2]={{900,540},{800,480},{750,480},{711,480}};
    for(unsigned i=0;i<sizeof(sizes)/sizeof(sizes[0]);++i)
        for(int mode=experiment ? Stretch : TopFit;mode<=(experiment ? Crop : TopFit);++mode)
            check(sizes[i][0],sizes[i][1],mode,experiment);
    std::puts("Native synthetic turns and non-native input rejection passed.");
}
