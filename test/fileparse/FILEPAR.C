#include <windows.h>
#include <string.h>
int PASCAL WinMain(HINSTANCE h,HINSTANCE p,LPSTR l,int s)
{
 static const char absname[]="C:\\W16NEW.TXT";
 OFSTRUCT info;HFILE f;char tail[2];
 (void)h;(void)p;(void)l;(void)s;
 OpenFile(absname,&info,OF_DELETE);
 memset(&info,0,sizeof info);
 if(OpenFile("W16NEW.TXT",&info,OF_EXIST)!=HFILE_ERROR ||
    info.nErrCode!=2 || lstrcmp(info.szPathName,absname))return 1;
 f=OpenFile("",&info,OF_REOPEN|OF_CREATE);
 if(f==HFILE_ERROR)return 2;
 if(_lwrite(f,"abc",3)!=3)return 3;
 if(_llseek(f,601L,0)!=601L || _lwrite(f,"",0)!=0 ||
    _llseek(f,0L,1)!=601L || _llseek(f,0L,2)!=601L ||
    _llseek(f,599L,0)!=599L || _lread(f,tail,2)!=2 || tail[0] || tail[1] ||
    _lclose(f)==HFILE_ERROR)return 7;
 f=OpenFile(absname,&info,OF_READ);
 if(f==HFILE_ERROR||_lclose(f)==HFILE_ERROR)return 4;
 if(OpenFile("ABSENT\\W16NEW.TXT",&info,OF_PARSE)!=HFILE_ERROR || !info.nErrCode)return 5;
 if(OpenFile(absname,&info,OF_DELETE)==HFILE_ERROR)return 6;
 return 0;
}
