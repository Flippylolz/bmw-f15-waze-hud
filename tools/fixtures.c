/* Synthetic test inputs, drawn locally with Core Graphics and Core Text.
 * These are invented directions and schematic roads, not screenshots or routes.
 * Rebuilding is optional. The cross-platform tests use the included raw frames.
 */
#include "../src/f15_private_file.h"
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
enum {W=288,H=150};
static void colour(CGContextRef c,unsigned rgb) {
  double r=(rgb>>16)/255.,g=((rgb>>8)&255)/255.,b=(rgb&255)/255.;
  CGContextSetRGBFillColor(c,r,g,b,1); CGContextSetRGBStrokeColor(c,r,g,b,1);
}
static void rect(CGContextRef c,int x,int y,int w,int h,unsigned rgb) {
  colour(c,rgb); CGContextFillRect(c,CGRectMake(x,H-y-h,w,h));
}
static void line(CGContextRef c,int x,int y,int x2,int y2,int w,unsigned rgb) {
  colour(c,rgb); CGContextSetLineWidth(c,w); CGContextBeginPath(c);
  CGContextMoveToPoint(c,x,H-y);CGContextAddLineToPoint(c,x2,H-y2); CGContextStrokePath(c);
}
static void text(CGContextRef c,int x,int y,const char *s,int size,unsigned ink,int bold) {
  CTFontRef font=CTFontCreateWithName(bold?CFSTR("HelveticaNeue-Bold"):CFSTR("HelveticaNeue-Medium"),size,NULL);
  CFStringRef txt=CFStringCreateWithCString(NULL,s,kCFStringEncodingUTF8);
  const void* keys[]={kCTFontAttributeName,kCTForegroundColorFromContextAttributeName};
  const void* vals[]={font,kCFBooleanTrue};
  CFDictionaryRef a=CFDictionaryCreate(NULL,keys,vals,2,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
  CFAttributedStringRef attr=CFAttributedStringCreate(NULL,txt,a);
  CTLineRef t=CTLineCreateWithAttributedString(attr);
  colour(c,ink); CGContextSetTextMatrix(c,CGAffineTransformIdentity); CGContextSetTextPosition(c,x,H-y);
  CTLineDraw(t,c); CFRelease(t);CFRelease(attr);CFRelease(a);CFRelease(txt);CFRelease(font);
}
static int make(const char *file, int night, int turn, const char* distance,const char* road) {
  static unsigned char p[H][W][4];
  CGColorSpaceRef space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  if (!space) return 1;
  CGContextRef c=CGBitmapContextCreate(p,W,H,8,4*W,space,kCGImageAlphaPremultipliedFirst|kCGBitmapByteOrder32Little);
  if (!c) { CGColorSpaceRelease(space); return 1; }
  rect(c,0,0,W,H,night?0x233349:0xd9e1eb);
  unsigned minor=night?0x384d68:0xf9fcff;
  for(int x=-40;x<380;x+=41)line(c,x,-5,x-58,163,3,minor);
  for(int y=-20;y<165;y+=34)line(c,-5,y,300,y+46,3,minor);
  line(c,-20,32,308,151,12,minor);line(c,52,170,213,3,12,minor);
  line(c,150,155,170,101,12,0x3545a0);line(c,170,101,295,72,12,0x3545a0);
  line(c,150,155,170,101,7,0x8173ff);line(c,170,101,295,72,7,0x8173ff);
  colour(c,0xffffff);CGContextFillEllipseInRect(c,CGRectMake(144,11,29,29));
  colour(c,0x2764e3);CGContextFillEllipseInRect(c,CGRectMake(147,14,23,23));
  colour(c,0xffffff);CGContextBeginPath(c);CGContextMoveToPoint(c,161,34);
  CGContextAddLineToPoint(c,151,19);CGContextAddLineToPoint(c,159,22);
  CGContextAddLineToPoint(c,164,18);CGContextClosePath(c);CGContextFillPath(c);
  if(turn) {
    CGPathRef bg=CGPathCreateWithRoundedRect(CGRectMake(3,H-66,282,63),12,12,NULL);
    colour(c,0x090b0f);CGContextAddPath(c,bg);CGContextFillPath(c);CGPathRelease(bg);
    int sx=turn>0?24:49, ex=turn>0?54:19;
    CGContextSetLineCap(c,kCGLineCapRound);CGContextSetLineJoin(c,kCGLineJoinRound);
    line(c,sx,51,sx,26,6,0xffffff);line(c,sx,26,ex,26,6,0xffffff);
    line(c,ex,26,ex-turn*11,15,6,0xffffff);line(c,ex,26,ex-turn*11,37,6,0xffffff);
    text(c,73,32,distance,26,0xffffff,1);text(c,74,54,road,16,0xd1e4f8,0);
  }
  CGContextFlush(c); CGContextRelease(c); CGColorSpaceRelease(space);
  FILE *fp=f15_open_private(file,0); if(!fp) return 2;
  size_t len=fwrite(p,1,sizeof p,fp); if(fclose(fp)) return 3;
  return len!=sizeof p;
}
int main(void) {
  return make("fixtures/approach.bgra",0,1,"450 m","Łazienkowska") ||
         make("fixtures/near.bgra",0,1,"250 m","Łazienkowska") ||
         make("fixtures/turn.bgra",1,1,"50 m","Łazienkowska") ||
         make("fixtures/next.bgra",1,-1,"180 m","Żurawia") ||
         make("fixtures/empty.bgra",0,0,"","");
}
