#include <initializer_list>
#import <AppKit/AppKit.h>
int main(int argc,char** argv) {@autoreleasepool {
 if(argc!=2) return 2;
 NSString* folder=[NSString stringWithUTF8String:argv[1]];
 [[NSFileManager defaultManager] createDirectoryAtPath:folder withIntermediateDirectories:YES attributes:nil error:nil];
 for(int size: {16,32,64,128,256,512,1024}) {
  NSBitmapImageRep* bitmap=[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:size pixelsHigh:size bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
  NSGraphicsContext* context=[NSGraphicsContext graphicsContextWithBitmapImageRep:bitmap]; [NSGraphicsContext saveGraphicsState]; [NSGraphicsContext setCurrentContext:context];
  CGFloat s=size;
  NSBezierPath* shape=[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(s*.06,s*.06,s*.88,s*.88) xRadius:s*.20 yRadius:s*.20];
  NSGradient* gradient=[[NSGradient alloc] initWithStartingColor:[NSColor colorWithCalibratedRed:.10 green:.17 blue:.25 alpha:1] endingColor:[NSColor colorWithCalibratedRed:.06 green:.10 blue:.16 alpha:1]];
  [gradient drawInBezierPath:shape angle:-90];
  [[NSColor colorWithCalibratedRed:.38 green:.64 blue:.63 alpha:.45] setStroke]; shape.lineWidth=s*.009; [shape stroke];
  double heights[]={.20,.36,.27,.50,.32,.18};
  for(int i=0;i<6;++i) {
   [[NSColor colorWithCalibratedRed:.50+i*.035 green:.93 blue:.80+i*.02 alpha:1] setFill];
   CGFloat h=s*heights[i]; NSBezierPath* bar=[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(s*(.255+i*.078),s*.5-h*.5,s*.035,h) xRadius:s*.0175 yRadius:s*.0175]; [bar fill];
  }
  [NSGraphicsContext restoreGraphicsState];
  NSString* filename;
  if(size==16) filename=@"icon_16x16.png";
  else if(size==32) filename=@"icon_16x16@2x.png";
  else if(size==64) filename=@"icon_32x32@2x.png";
  else if(size==128) filename=@"icon_128x128.png";
  else if(size==256) filename=@"icon_128x128@2x.png";
  else if(size==512) filename=@"icon_256x256@2x.png";
  else filename=@"icon_512x512@2x.png";
  [[bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:[folder stringByAppendingPathComponent:filename] atomically:YES];
  if(size==32 || size==256 || size==512) [[bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:[folder stringByAppendingPathComponent:[NSString stringWithFormat:@"icon_%dx%d.png",size,size]] atomically:YES];
 }
 return 0;
}}
