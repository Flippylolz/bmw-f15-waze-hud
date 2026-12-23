// Optional macOS-only image test. Core Text draws local fonts into memory.
// No captures, font files, templates from the reader or output images.
#include "banner_fixture.hpp"
#include "f15_read_banner.hpp"
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
using f15card_test::Banner;
constexpr int width=352, height=68;
enum Cut { Clean, LeftEdge, MissingMiddle, LastRow };

void require(bool ok) {
    if(!ok) {
        std::fputs("Could not render a local Core Text test input.\n",stderr);
        std::exit(2);
    }
}

// Fix the baseline and spacing in native pixels. Glyph outlines come from
// the indicated local font. The renderer must never substitute another face.
void render(unsigned char* image,CFStringRef name,const std::string& text,
            int cap,bool smooth,Cut cut,int target) {
    CTFontRef font=CTFontCreateWithName(name,100,nullptr);
    require(font);
    CFStringRef actual=CTFontCopyPostScriptName(font);
    require(actual && CFEqual(actual,name));
    CFRelease(actual);
    CGColorSpaceRef grey=CGColorSpaceCreateDeviceGray();
    require(grey);
    CGContextRef ctx=CGBitmapContextCreate(image,width,height,8,width,grey,kCGImageAlphaNone);
    CGColorSpaceRelease(grey);
    require(ctx);
    CGContextSetShouldAntialias(ctx,smooth);
    CGContextSetGrayFillColor(ctx,1,1);
    const auto capHeight=CTFontGetCapHeight(font);
    require(capHeight>0);
    const float sy=cap/capHeight, sx=0.90f*sy;
    int x=0,x0=0,x1=0;
    for(std::size_t n=0;n<text.size();++n) {
        if(text[n]==' ') { x+=15; continue; }
        UniChar c=text[n];
        CGGlyph glyph;
        require(CTFontGetGlyphsForCharacters(font,&c,&glyph,1));
        CGPathRef path=CTFontCreatePathForGlyph(font,glyph,nullptr);
        require(path);
        const CGRect box=CGPathGetPathBoundingBox(path);
        const int end=int(std::round(x+box.size.width*sx));
        require(end<width);
        const auto matrix=CGAffineTransformMake(sx,0,0,sy,x-box.origin.x*sx,14);
        CGPathRef transformed=CGPathCreateCopyByTransformingPath(path,&matrix);
        require(transformed);
        CGContextAddPath(ctx,transformed);
        CGContextFillPath(ctx);
        CGPathRelease(transformed);
        CGPathRelease(path);
        if(int(n)==target) { x0=x; x1=end; }
        x=end+5;
    }
    CGContextRelease(ctx);
    CFRelease(font);
    if(cut==Clean) return;
    require(x1>x0+5);
    for(int y=0;y<height;++y) for(int col=x0;col<x1;++col) {
        if((cut==LeftEdge && col<x0+5) ||
           (cut==MissingMiddle && col>=x0+5 && col<x1-5 && std::abs(y-(54-cap/2))<6) ||
           (cut==LastRow && y<53)) image[y*width+col]=0;
    }
}

int total=0,exact=0,wrong=0;
void check(CFStringRef face,const std::string& number,int cap,bool smooth,
           Cut cut=Clean,int target=0) {
    const bool miles=cut==LastRow;
    const std::string text=number+(miles?" mi":" m");
    unsigned char image[width*height]={};
    render(image,face,text,cap,smooth,cut,target);
    for(bool right:{false,true}) {
        Banner b(right,true);
        for(int y=0;y<height;++y) for(int x=0;x<width;++x) {
            unsigned char* dst=b.data()+(19+28+y)*b.stride+4*(880+118+x);
            dst[0]=dst[1]=dst[2]=255-image[y*width+x];
        }
        ++total;
        f15card::Reading r;
        if(!f15card::read_banner(b.data(),1440,540,b.stride,r)) continue;
        if(r.layout==1 && r.direction==(right?7:6) && r.digits==number &&
           r.unit==(miles?cp::kombi::U_MI:cp::kombi::U_M)) { ++exact; continue; }
        ++wrong;
        std::fprintf(stderr,"%s at %d px, cut %d, read %s (unit %d)\n",
                     text.c_str(),cap,int(cut),r.digits,r.unit);
    }
}
} // namespace

int main() {
    for(bool smooth:{false,true}) for(int cap:{42,48}) {
        for(auto face:{CFSTR("Arial-BoldMT"),CFSTR("HelveticaNeue-Bold")}) {
            for(const char* label:{"30","80","100","130","300","350","600","930","1000","1039"})
                check(face,label,cap,smooth);
            for(const char* label:{"1060","1090"}) check(face,label,cap,smooth,MissingMiddle,2);
            for(const char* label:{"1","10","1000"})
                check(face,label,cap,smooth,LastRow,int(std::strlen(label))+2);
        }
    }
    // A clipped 6 can resemble a 5 even when the average OCR score is high.
    check(CFSTR("Verdana-Bold"),"360",48,true,LeftEdge,1);
    check(CFSTR("Verdana-Bold"),"600",42,true,LeftEdge,0);
    std::printf("Local typefaces %d cases, %d exact, %d blank, %d wrong\n",
                total,exact,total-exact-wrong,wrong);
    return total!=244 || !exact || wrong;
}
