/* Independently authored Win16 clipboard viewer witness; no host clipboard. */
#include <windows.h>
static HFILE f;
static HWND viewers[3],next[3];
static int draw[3],chain[3],norder,bad,read_expected,chain_response;
static int order[32];
static const char classname[]="LocalClipboardView";
static void text(const char*s){_lwrite(f,s,lstrlen(s));}
static void value(DWORD v){char b[10];int i;b[0]=' ';b[9]=0;
 for(i=8;i>0;i--){b[i]="0123456789ABCDEF"[(unsigned)v&15];v>>=4;}text(b);}
static void row(const char*s,DWORD a,DWORD b,DWORD c){text(s);value(a);value(b);value(c);text("\r\n");}
static int which(HWND w){int i;for(i=0;i<3;i++)if(viewers[i]==w)return i;return -1;}
static int read_text(void){HGLOBAL h;LPSTR p;int ok;
 h=(HGLOBAL)GetClipboardData(CF_TEXT);if(!h||(p=GlobalLock(h))==NULL)return 0;
 ok=!lstrcmp(p,"view");GlobalUnlock(h);return ok;}
LRESULT CALLBACK __export ViewProc(HWND w,UINT msg,WPARAM wp,LPARAM lp)
{
 int i=which(w);
 if(i<0)return DefWindowProc(w,msg,wp,lp);
 if(msg==WM_DRAWCLIPBOARD){
  if(norder>=32){bad|=1;return 0;}
  row("DRAW_PARAMS",(DWORD)i,wp==GetClipboardOwner(),!lp);
  if(wp!=GetClipboardOwner()||lp)bad|=1;
  order[norder++]=i;draw[i]++;
  if(!OpenClipboard(w)){bad|=2;return 0;}
  if(read_expected&&(!read_text()||GetClipboardOwner()!=viewers[0]))bad|=4;
  if(!CloseClipboard())bad|=8;
  if(next[i])SendMessage(next[i],msg,wp,lp);
  return 0;
 }
 if(msg==WM_CHANGECBCHAIN){
  chain[i]++;
  if(HIWORD(lp))bad|=16;
  if(next[i]==(HWND)wp){next[i]=(HWND)LOWORD(lp);return chain_response;}
  if(next[i])return SendMessage(next[i],msg,wp,lp);
  return 0;
 }
 return DefWindowProc(w,msg,wp,lp);
}
int PASCAL WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR cmd,int show)
{
 WNDCLASS wc;HGLOBAL h;LPSTR p;int i,before,ret,rc=10,errors=0;
 MSG msg;DWORD tick;
 (void)prev;(void)cmd;(void)show;
 f=_lcreat("CLIPVIEW.LOG",0);if(f==HFILE_ERROR)return 9;
 wc.style=0;wc.lpfnWndProc=ViewProc;wc.cbClsExtra=0;wc.cbWndExtra=0;wc.hInstance=inst;
 wc.hIcon=NULL;wc.hCursor=LoadCursor(0,IDC_ARROW);wc.hbrBackground=(HBRUSH)GetStockObject(WHITE_BRUSH);
 wc.lpszMenuName=NULL;wc.lpszClassName=classname;
 if(!RegisterClass(&wc))goto done;
 for(i=0;i<3;i++){
  viewers[i]=CreateWindow(classname,"Clipboard view",WS_OVERLAPPEDWINDOW,10+i*36,10+i*36,160,90,
                          NULL,NULL,inst,NULL);
  if(!viewers[i])goto done;
 }
 rc=11;if(GetClipboardViewer())goto done;
 next[0]=SetClipboardViewer(viewers[0]);
 next[1]=SetClipboardViewer(viewers[1]);
 next[2]=SetClipboardViewer(viewers[2]);
 row("REGISTER",next[0]==0,next[1]==viewers[0],next[2]==viewers[1]);
 row("DRAW_INITIAL",draw[0],draw[1],draw[2]);
 row("HEAD_INITIAL",GetClipboardViewer()==viewers[2],norder,bad);
 rc=12;if(next[0]||next[1]!=viewers[0]||next[2]!=viewers[1]||GetClipboardViewer()!=viewers[2]||norder!=3||bad)goto done;
 before=norder;rc=13;
 if(!OpenClipboard(viewers[0])||!EmptyClipboard())goto done;
 h=GlobalAlloc(GMEM_MOVEABLE,5);if(!h)goto done;
 p=GlobalLock(h);if(!p)goto done;
 lstrcpy(p,"view");GlobalUnlock(h);
 read_expected=1;
 if(!SetClipboardData(CF_TEXT,h))goto done;
 row("BEFORE_CLOSE",norder-before,GetClipboardOwner()==viewers[0],GlobalSize(h)>0);
 if(norder!=before||GetClipboardOwner()!=viewers[0]||!GlobalSize(h))goto done;
 ret=CloseClipboard();row("CLOSE",ret,norder-before,bad);
 if(norder>=before+3)row("DELIVERY_ORDER",order[before],order[before+1],order[before+2]);
 rc=14;if(!ret||bad||norder!=before+3||order[before]!=2||order[before+1]!=1||order[before+2]!=0)goto done;
 ret=OpenClipboard(viewers[1]);if(ret)ret=CloseClipboard();
 row("UNCHANGED_CLOSE",ret,norder-before,GetClipboardOwner()==viewers[0]);
 rc=15;if(!ret||norder!=before+3)goto done;
 ret=ChangeClipboardChain(viewers[1],next[1]);row("REMOVE_MIDDLE",ret,next[2]==viewers[0],chain[2]);
 rc=16;if(ret||next[2]!=viewers[0]||chain[2]!=1)goto done;
 ret=ChangeClipboardChain(viewers[2],next[2]);row("REMOVE_HEAD",ret,GetClipboardViewer()==viewers[0],chain[0]);
 rc=17;if(ret!=1||GetClipboardViewer()!=viewers[0])goto done;
 ret=ChangeClipboardChain(viewers[0],next[0]);row("REMOVE_LAST",ret,!GetClipboardViewer(),chain[0]);
 rc=18;if(ret!=1||GetClipboardViewer())goto done;
 next[0]=next[1]=next[2]=0;
 next[0]=SetClipboardViewer(viewers[0]);next[1]=SetClipboardViewer(viewers[1]);chain_response=7;
 ret=ChangeClipboardChain(viewers[0],next[0]);row("CALLBACK_RESULT",ret,!next[1],chain[1]);
 rc=19;if(ret!=7||next[1]!=0)goto done;
 ret=ChangeClipboardChain(viewers[1],next[1]);row("REMOVE_LAST_2",ret,!GetClipboardViewer(),bad);
 rc=20;if(ret!=1||GetClipboardViewer()||bad)goto done;
 for(i=0;i<3;i++)ShowWindow(viewers[i],SW_SHOW);
 tick=GetTickCount();while(GetTickCount()-tick<2000UL)
  while(PeekMessage(&msg,0,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessage(&msg);}
 DestroyWindow(viewers[0]);viewers[0]=0;
 ret=OpenClipboard(viewers[1]);if(!ret){rc=21;goto done;}
 row("OWNER_GONE",!GetClipboardOwner(),read_text(),IsClipboardFormatAvailable(CF_TEXT));
 if(GetClipboardOwner()||!read_text())errors++;
 CloseClipboard();
 row("COMPLETE",errors,bad,!GetClipboardViewer());rc=errors?22:0;
 done:
 row("RESULT",rc,norder,bad);
 for(i=0;i<3;i++)if(viewers[i])DestroyWindow(viewers[i]);
 _lclose(f);return rc;
}
