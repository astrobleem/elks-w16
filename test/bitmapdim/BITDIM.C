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

int PASCAL WinMain(HINSTANCE h,HINSTANCE prev,LPSTR cmd,int show)
{
 int rc=check_bitmap_dimension();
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
