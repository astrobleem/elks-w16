#include <windows.h>

static int check_bitmap_dimension(void)
{
 HBITMAP b=CreateBitmap(9,2,1,1,0);
 HBITMAP other=CreateBitmap(9,2,1,1,0);
 BITMAP object;
 int rc=0;
 if(!b||!other)rc=1;
 else if(GetBitmapDimension(b)||GetBitmapDimension(other))rc=2;
 else if(SetBitmapDimension(b,121,222))rc=3;
 else if(GetBitmapDimension(b)!=MAKELONG(121,222)||GetBitmapDimension(other))rc=4;
 else if(SetBitmapDimension(b,32767,2)!=MAKELONG(121,222))rc=5;
 else if(GetBitmapDimension(b)!=MAKELONG(32767,2))rc=6;
 else if(GetObject(b,sizeof(object),&object)!=sizeof(object)||
         object.bmWidth!=9||object.bmHeight!=2)rc=7;
 if(b)DeleteObject(b);
 if(other)DeleteObject(other);
 return rc;
}

static int check_bitmap_indirect(void)
{
 unsigned char bits[8]={0x80,0x80,0x55,0x66,0x01,0x00,0x77,0x88};
 unsigned char copied[8];
 BITMAP input,object;
 HBITMAP b;
 int n,rc=0;
 input.bmType=0;input.bmWidth=9;input.bmHeight=2;input.bmWidthBytes=4;
 input.bmPlanes=1;input.bmBitsPixel=1;input.bmBits=bits;
 b=CreateBitmapIndirect(&input);
 if(!b)return 8;
 if(GetObject(b,sizeof(object),&object)!=sizeof(object)||
    object.bmWidth!=9||object.bmHeight!=2||object.bmWidthBytes!=4||
    object.bmPlanes!=1||object.bmBitsPixel!=1)rc=9;
 else if(GetBitmapBits(b,8,copied)!=8)rc=10;
 else for(n=0;n<8;n++)if(copied[n]!=bits[n]){rc=11;break;}
 DeleteObject(b);
 return rc;
}

int PASCAL WinMain(HINSTANCE h,HINSTANCE prev,LPSTR cmd,int show)
{
 int rc=check_bitmap_dimension();
 if(!rc)rc=check_bitmap_indirect();
 (void)h;(void)prev;(void)cmd;(void)show;
#ifdef STOCK_REFERENCE
 {
  HFILE f=_lcreat("C:\\BITDIM.TXT",0);
  char result[8];
  wsprintf(result,"%d\r\n",rc);
  if(f!=HFILE_ERROR){_lwrite(f,result,lstrlen(result));_lclose(f);}
  ExitWindows(0,0);
 }
#endif
 return rc;
}
