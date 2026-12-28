/* Shared Win16/DOS file APIs. Guest handles are never ELKS descriptors. DOS C: is rooted
 * at the task's working directory; paths cannot escape through .. or links. */
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>
#include "w16.h"
#if W16_NATIVE_OVL == 4 && !defined(W16_HOST)
#define k_lopen w16_doc_k_lopen
#define k_lcreat w16_doc_k_lcreat
#define k_lclose w16_doc_k_lclose
#define k_lread w16_doc_k_lread
#define k_lwrite w16_doc_k_lwrite
#define k_llseek w16_doc_k_llseek
#define k_OpenFile w16_doc_k_OpenFile
#define k_GetTempFileName w16_doc_k_GetTempFileName
#define k_GetWindowsDirectory w16_doc_k_GetWindowsDirectory
#define k_GetDriveType w16_doc_k_GetDriveType
#define k_GetTempDrive w16_doc_k_GetTempDrive
#endif

/* The default DOS job file table has 20 entries. Reserve 0..4 for
 * standard devices and return only task-local file handles 5..19, so the
 * Win16 HFILE and DOS CRT handle can refer to the same ordinary file. */
#define FILES 15
#define FILE_BASE 5
#define PATHLEN 124
#if W16_SELFLOAD
#define OFSTRUCT_SIZE 128       /* Windows 2.x programs reserve szPathName[120] */
#else
#define OFSTRUCT_SIZE 136
#endif
static struct { int fd; u8 used,dirty; } files[FILES];
static char dos_cwd[PATHLEN];
static u16 last_dos_error;
static u8 last_dos_locus;

/* DOS extended error is task state, not libc errno (which may have changed
 * during later USER/GDI calls). Preserve the last actual file/DOS failure. */
void files_reset_dos_error(void){last_dos_error=last_dos_locus=0;}
void files_record_dos_error(u16 error,u16 locus)
{
    if(error){last_dos_error=error;last_dos_locus=(u8)locus;}
}
u16 files_extended_error(u16 *class_action,u16 *locus)
{
    u16 detail;
    switch(last_dos_error){
    case 0: detail=0;break;
    case 2:case 3: detail=0x0803;break; /* Win3/DOS: not found, ask user */
    case 5: detail=0x0303;break;        /* no permission, ask user */
    case 1:case 6:case 12:case 87: detail=0x0704;break; /* application, abort */
    default: detail=0x0d04;break;       /* unclassified, abort rather than retry */
    }
    *class_action=detail;*locus=(u16)last_dos_locus<<8;
    return last_dos_error;
}
static u16 dos_error(void);
static u16 file_error(u16 code,u16 locus)
{
    files_record_dos_error(code,locus);
    return 0xffff;
}
static u16 file_errno(u16 locus){return file_error(dos_error(),locus);}


static int far_range(u16 seg,u16 off,u16 n)
{
    return (seg||off) && (u32)off+n<=0x10000UL &&
           ((u32)seg<<4)+off+n<=0x100000UL;
}
static int read_name(u16 seg,u16 off,char *out)
{
    u16 i;
    for(i=0;i<PATHLEN;i++) {
        if(!far_range(seg,off,i+1)) break;
        out[i]=rd8(seg,off+i);
        if(!out[i]) return 0;
    }
    errno=EINVAL; return -1;
}
static int fold_equal(const char *a,const char *b)
{
    for(;*a&&*b;a++,b++) {
        unsigned char x=*a,y=*b;
        if(x>='a'&&x<='z') x-=32;
        if(y>='a'&&y<='z') y-=32;
        if(x!=y) return 0;
    }
    return *a==*b;
}
/* Resolve every existing component without following symbolic links. Exact
 * spelling wins; ambiguous case-fold matches fail rather than choose a file. */
static int local_path(const char *input,char *out,int allow_new)
{
    char component[PATHLEN],match[PATHLEN],parent[PATHLEN],joined[PATHLEN];
    const char *p=input;
    unsigned used=0;
    int drive=0;
    out[0]=0;
    if(p[0] && p[1]==':') {
        if(p[0]!='c'&&p[0]!='C') { errno=ENODEV; return -1; }
        p+=2;drive=1;
    }
    if(*p=='/'&&!drive) { errno=EACCES; return -1; }
    if(*p!='/'&&*p!='\\' && dos_cwd[0]) {
        if(strlen(dos_cwd)+strlen(p)+2>PATHLEN) { errno=ENAMETOOLONG;return -1; }
        strcpy(joined,dos_cwd);strcat(joined,"/");strcat(joined,p);p=joined;
    }
    while(*p=='/'||*p=='\\') p++;
    while(*p) {
        unsigned n=0;
        DIR *dir; struct dirent *entry; struct stat st;
        int matches=0,exact=0,last;
        while(*p && *p!='/' && *p!='\\') {
            unsigned char c=*p++;
            if(c<32 || c==':' || c=='*' || c=='?' || n+1>=sizeof(component)) {
                errno=EINVAL; return -1;
            }
            component[n++]=c;
        }
        component[n]=0;
        while(*p=='/'||*p=='\\') p++;
        last=!*p;
        if(!strcmp(component,"..")) { errno=EACCES; return -1; }
        if(!strcmp(component,".")) continue;
        if(!n || component[n-1]==' ' || component[n-1]=='.') { errno=EINVAL; return -1; }
        strcpy(parent,used?out:".");
        dir=opendir(parent);
        if(!dir) return -1;
        while((entry=readdir(dir))!=0) {
            if(!fold_equal(entry->d_name,component)) continue;
            if(!strcmp(entry->d_name,component)) {
                strcpy(match,component);exact=1;break;
            }
            if(strlen(entry->d_name)>=sizeof(match)) { matches=2; continue; }
            strcpy(match,entry->d_name);matches++;
        }
        closedir(dir);
        if(!exact && matches>1) { errno=EEXIST; return -1; }
        if(!exact && !matches) {
            if(!last || allow_new!=1) { errno=last?ENOENT:ENOTDIR; return -1; }
            strcpy(match,component);
        }
        n=strlen(match);
        if(used+n+(used?1:0)>=PATHLEN) { errno=ENAMETOOLONG; return -1; }
        if(used) out[used++]='/';
        memcpy(out+used,match,n+1);used+=n;
        if(lstat(out,&st)==0) {
            if(S_ISLNK(st.st_mode) || (last&&allow_new==3?
                !(S_ISREG(st.st_mode)||S_ISDIR(st.st_mode)):
                (last&&allow_new!=2?!S_ISREG(st.st_mode):!S_ISDIR(st.st_mode)))) {
                errno=EACCES; return -1;
            }
        } else if(errno!=ENOENT || !last || allow_new!=1) return -1;
    }
    if(!used) { if(allow_new==2||allow_new==3){strcpy(out,".");return 0;} errno=EINVAL; return -1; }
    return 0;
}
/* Shared dialog directory state. Never change the host process directory.
 * A leading C:\ path is rooted at launch; all subsequent relative file APIs
 * use this verified logical directory. The caller owns PATHLEN-byte buffers. */
int files_directory(const char *input,char *out,int change)
{
    char absolute[PATHLEN],next[PATHLEN],component[PATHLEN];
    const char *p=input;unsigned used=0,n;
    if(p[0]&&p[1]==':'){if(p[0]!='c'&&p[0]!='C')return -1;p+=2;}
    if(*p!='/'&&*p!='\\'){strcpy(next,dos_cwd);used=strlen(next);}else next[0]=0;
    while(*p){
        while(*p=='/'||*p=='\\')p++;
        n=0;while(*p&&*p!='/'&&*p!='\\'){
            if(n+1>=PATHLEN)return -1;
            component[n++]=*p++;
        }
        component[n]=0;if(!n||!strcmp(component,"."))continue;
        if(!strcmp(component,"..")){
            while(used&&next[used-1]!='/')used--;
            if(used)used--;
            next[used]=0;continue;
        }
        if(used+n+2>=PATHLEN)return -1;
        if(used)next[used++]='/';
        memcpy(next+used,component,n+1);used+=n;
    }
    if(used+4>PATHLEN)return -1;
    strcpy(absolute,"C:\\");strcat(absolute,next);
    if(local_path(absolute,out,2))return -1;
    if(change)strcpy(dos_cwd,!strcmp(out,".")?"":out);
    return 0;
}
void files_directory_label(char *out)
{
    unsigned i;strcpy(out,"C:\\");strcat(out,dos_cwd);
    for(i=3;out[i];i++)if(out[i]=='/')out[i]='\\';
}

/* DOS AH=47: a 64-byte ASCIIZ relative directory, without drive/root prefix. */
u16 files_getcwd(u16 drive,u16 seg,u16 off)
{
    char path[64];unsigned i,n=strlen(dos_cwd);
    if(drive!=0 && drive!=3)return 15; /* invalid drive */
    if(n>=sizeof(path))return 3; /* cannot represent this path in DOS buffer */
    if(!far_range(seg,off,n+1))return 87;
    for(i=0;i<n;i++)path[i]=dos_cwd[i]=='/'?'\\':dos_cwd[i];
    path[n]=0;fcopy_out(seg,off,path,n+1);return 0;
}

static int file_index(u16 handle)
{
    unsigned i=(unsigned)(handle-FILE_BASE);
    return i<FILES && files[i].used?(int)i:-1;
}
/* AH=44h/00h applies to our guest file-handle table, never a native
 * descriptor. Bit 6 means no bytes written since opening, bit 7 a character
 * device. Only stdout/stderr are real virtual DOS log-output devices here;
 * do not claim DOS CON input, AUX, PRN, raw mode or device-driver IOCTLs. */
u16 files_device_info(u16 handle,u16 *info)
{
    int i;
    if(handle==1||handle==2){*info=0x0082;return 0;}
    i=file_index(handle);
    if(i<0)return 6;
    *info=(files[i].used&4)?2:0x0042; /* ordinary confined local C: */
    return 0;
}
static int new_handle(const char *path,int flags)
{
    int i,fd; struct stat st;
    for(i=0;i<FILES && files[i].used;i++);
    if(i==FILES) { errno=EMFILE; return -1; }
    /* DOS read-only remains effective even when ELKS runs us as root.
     * Check before O_TRUNC, not after it has destroyed existing contents. */
    if((flags&(O_WRONLY|O_RDWR|O_TRUNC)) && !lstat(path,&st) && !(st.st_mode&0222)) {
        errno=EACCES;return -1;
    }
    fd=open(path,flags,0600);
    if(fd<0) return -1;
    if(fstat(fd,&st)<0 || !S_ISREG(st.st_mode)) {
        close(fd);errno=EACCES;return -1;
    }
    files[i].fd=fd;files[i].used=1|((flags&(O_WRONLY|O_RDWR))?2:0)|((flags&O_WRONLY)?0:8);files[i].dirty=(flags&(O_CREAT|O_TRUNC))!=0;
    return FILE_BASE+i;
}
static int access_mode(u16 mode)
{
    if((mode&3)==3 || (mode&~0x0073u) || (mode&0x70)>0x40) {
        errno=EINVAL;return -1;
    }
    return (mode&3)==0?O_RDONLY:(mode&3)==1?O_WRONLY:O_RDWR;
}
void files_shutdown(void)
{
    int i,dirty=0;
    for(i=0;i<FILES;i++) if(files[i].used) {
        dirty|=files[i].dirty;close(files[i].fd);files[i].used=0;
    }
    if(dirty)sync();
}
u16 files_close(u16 handle)
{
    int i=file_index(handle),e;
    if(i<0)return 6;
    e=close(files[i].fd);files[i].used=0;
    if(!e && files[i].dirty)sync();
    files[i].dirty=0;
    if(e<0)return dos_error();
    if(last_dos_error)last_dos_locus=1; /* real DOS close updates locus */
    return 0;
}
u32 k_lclose(u16 ss,u16 ap)
{
    u16 error=files_close(AW(0));
    return error?file_error(error,1):0;
}
u32 k_lopen(u16 ss,u16 ap)
{
    char name[PATHLEN],path[PATHLEN];
    int mode=access_mode(AW(0)),h;
    if(mode<0)return file_error(12,1);
    if(read_name(AW(4),AW(2),name))return file_errno(1);
    if(local_path(name,path,0))return file_errno(2);
    h=new_handle(path,mode);return h<0?file_errno(2):(u16)h;
}
u32 k_lcreat(u16 ss,u16 ap)
{
    char name[PATHLEN],path[PATHLEN];int h;
    if(AW(0))return file_error(87,1);
    if(read_name(AW(4),AW(2),name))return file_errno(1);
    if(local_path(name,path,1))return file_errno(2);
    h=new_handle(path,O_RDWR|O_CREAT|O_TRUNC);return h<0?file_errno(2):(u16)h;
}
/* The Win16 API and direct DOS call use one actual descriptor position and
 * access mode. Return status separately from the unsigned byte count, since
 * a 65535-byte DOS read/write is representable without setting carry. */
u16 files_transfer(u16 handle,u16 seg,u16 off,u16 count,int writing,u16 *done)
{
    unsigned char buf[256];
    int i=file_index(handle);
    *done=0;
    if(i<0)return 6;
    if(count && !far_range(seg,off,count))return 87;
    if(!(files[i].used&(writing?2:8)))return 5;
    if(!count && writing) {
        struct stat st;long pos,end;int fd=files[i].fd;u16 failure=31;
        pos=lseek(fd,0L,SEEK_CUR);
        if(pos<0||fstat(fd,&st))return dos_error();
        end=(long)st.st_size;
        if(end<0||pos<end)return 5; /* stock ELKS cannot shrink an open file */
        if(pos==end)return 0;
        if((unsigned long)(pos-end)>65536UL)return 87;
        if(lseek(fd,end,SEEK_SET)!=end){lseek(fd,pos,SEEK_SET);return 5;}
        memset(buf,0,sizeof(buf));
        while(end<pos){
            u16 n=pos-end>(long)sizeof(buf)?sizeof(buf):(u16)(pos-end);
            int got=write(fd,buf,n);
            if(got<0&&errno==EINTR)continue;
            if(got<=0){if(got<0)failure=dos_error();break;}
            files[i].dirty=1;files[i].used|=4;end+=got;
        }
        if(lseek(fd,pos,SEEK_SET)!=pos)return dos_error();
        return end==pos?0:failure;
    }
    while(*done<count) {
        u16 n=(u16)(count-*done)>256u?256u:(u16)(count-*done);
        int got;
        if(writing) fcopy_in(buf,seg,off+*done,n);
        got=writing?write(files[i].fd,buf,n):read(files[i].fd,buf,n);
        if(got<0) { if(errno==EINTR) continue; return *done?0:dos_error(); }
        if(!got) break;
        if(writing){files[i].dirty=1;files[i].used|=4;}
        if(!writing) fcopy_out(seg,off+*done,buf,got);
        *done+=got;
        if(got<n) break;
    }
    return 0;
}
static u32 transfer(u16 ss,u16 ap,int writing)
{
    u16 done,error=files_transfer(AW(6),AW(4),AW(2),AW(0),writing,&done);
    return error?file_error(error,1):done;
}
u32 k_lread(u16 ss,u16 ap) { return transfer(ss,ap,0); }
u32 k_lwrite(u16 ss,u16 ap) { return transfer(ss,ap,1); }
u16 files_seek(u16 handle,i32 offset,u16 whence,u32 *position)
{
    int i=file_index(handle);long result;
    if(i<0)return 6;
    if(whence>2)return 87;
    result=lseek(files[i].fd,(long)offset,whence);
    if(result<0)return dos_error();
    if((unsigned long)result>0x7fffffffUL)return 87;
    *position=(u32)result;return 0;
}
u32 k_llseek(u16 ss,u16 ap)
{
    u32 position;u16 error=files_seek(AW(6),(i32)AL(2),AW(0),&position);
    if(error){file_error(error,1);return 0xffffffffUL;}
    return position;
}
static u16 dos_error(void)
{
    switch(errno) {
    case ENOENT:return 2;
    case ENOTDIR:return 3;
    case ENFILE:case EMFILE:return 4; /* kernel-wide or task-local file table full */
    case EACCES:case EPERM:return 5;
    case EBADF:return 6;
    case ENOMEM:return 8;
    case ENODEV:return 15;
    case EXDEV:return 17;
    case EROFS:return 19;
    case EIO:return 31;
    case EEXIST:return 80;
    case ENOSPC:return 112;
    default:return 87;
    }
}
/* A Win16 task's only mapped drive is C:. DOS AH=3B changes its logical
 * cwd, never the ELKS process cwd; failed changes leave the old value intact. */
u16 files_chdir(u16 seg,u16 off)
{
 char name[PATHLEN],native[PATHLEN];
 if(read_name(seg,off,name)||!name[0]||files_directory(name,native,0)||strlen(native)>=64)return 3;
 strcpy(dos_cwd,!strcmp(native,".")?"":native);return 0;
}
/* AH=43 supports real native read-only and directory attributes. Minix has
 * no hidden/system/archive metadata; requests to set those fail explicitly.
 * Directory/volume bits are immutable, never synthesized by chmod. */
u16 files_attributes(u16 seg,u16 off,u16 set,u16 *attr)
{
 char name[PATHLEN],native[PATHLEN];struct stat st;mode_t mode;
 if(set>1)return 1;
 if(read_name(seg,off,name)||!name[0])return 3;
 if(local_path(name,native,3)||lstat(native,&st)) {
  if(errno==ENOENT)return 2;
  return errno==EACCES||errno==EPERM?5:3;
 }
 if(!set){*attr=(S_ISDIR(st.st_mode)?0x10:0)|((st.st_mode&0222)?0:1);return 0;}
 if(*attr&~1u)return 5;
 mode=st.st_mode&07777;
 mode=(*attr&1)?mode&~0222:mode|0200;
 return chmod(native,mode)?5:0;
}
static int remove_file(const char *path)
{
 struct stat st;
 if(lstat(path,&st))return -1;
 if(!(st.st_mode&0222)){errno=EACCES;return -1;}
 return unlink(path);
}
/* Shared by OpenFile(OF_DELETE) and the DLL's DOS3Call AH=41 helper. */
u16 files_unlink(u16 seg,u16 off)
{
    char name[PATHLEN],path[PATHLEN];
    if(read_name(seg,off,name) || local_path(name,path,0) || remove_file(path)<0)
        return dos_error();
    return 0;
}

static u16 rename_error(int e,int target)
{
    if(e==EXDEV||e==ENODEV)return 17;
    if(e==ENOTDIR)return 3;
    if(e==ENOENT)return target?3:2;
    return 5; /* DOS access denied includes preexisting destination */
}
/* DOS AH=56, closed ordinary files only, within mapped C:. Link is
 * non-overwriting, and an unlink failure leaves the old bytes intact. */
u16 files_rename(u16 oldseg,u16 oldoff,u16 newseg,u16 newoff)
{
    char name[PATHLEN],old[PATHLEN],next[PATHLEN];struct stat st,other;int i,e;
    if(read_name(oldseg,oldoff,name)||local_path(name,old,0))return rename_error(errno,0);
    if(lstat(old,&st))return rename_error(errno,0);
    if(!S_ISREG(st.st_mode)||!(st.st_mode&0222))return 5;
    for(i=0;i<FILES;i++)if(files[i].used){
        if(fstat(files[i].fd,&other))return 5;
        if(other.st_dev==st.st_dev&&other.st_ino==st.st_ino)return 5;
    }
    if(read_name(newseg,newoff,name)||local_path(name,next,1))return rename_error(errno,1);
    if(!lstat(next,&other))return 5;
    if(errno!=ENOENT)return rename_error(errno,1);
    if(link(old,next))return rename_error(errno,0);
    if(unlink(old)){
        e=errno;
        /* Remove only the link to the original inode which was just made. */
        if(!lstat(next,&other)&&other.st_dev==st.st_dev&&other.st_ino==st.st_ino)unlink(next);
        sync();return rename_error(e,0);
    }
    sync();return 0;
}

/* OpenFile(name,OFSTRUCT*,style); OFSTRUCT is 136 Win16 bytes. */
u32 k_OpenFile(u16 ss,u16 ap)
{
    u16 style=AW(0),off=AW(2),seg=AW(4),err=0;
    char name[PATHLEN],path[PATHLEN];
    int h=-1,mode,parsed=0;
    unsigned j;
    if(!far_range(seg,off,OFSTRUCT_SIZE))return file_error(87,1);
    if(style&0x8000) {
        if(read_name(seg,off+8,name)) goto failed;
    } else if(read_name(AW(8),AW(6),name)) goto failed;
    if((style&0x048c) || ((style&0x70)>0x40) ||
       ((style&0x1000)&&(style&(0x200|0x4000)))) { errno=EINVAL;goto failed; }
    if(local_path(name,path,(style&(0x1000|0x100|0x4000))!=0)) goto failed;
    parsed=1;
    if(style&0x100) { h=0;goto result; } /* OF_PARSE */
    if(style&0x200) { h=remove_file(path)<0?-1:0; if(h<0)goto failed;goto result; }
    mode=access_mode(style&0x73);
    if(mode<0)goto failed;
    h=new_handle(path,style&0x1000?O_RDWR|O_CREAT|O_TRUNC:mode);
    if(h<0)goto failed;
    if(style&0x4000) { int k=file_index(h);close(files[k].fd);files[k].used=0; }
    goto result;
failed:
    err=dos_error();
    files_record_dos_error(err,2);
    /* OF_EXIST still reports a valid qualified candidate when the leaf
       is absent; a later explicit _lcreat may choose to create it. */
    if(!parsed || err!=2 || !(style&0x4000))path[0]=0;
result:
    fzero(seg,off,OFSTRUCT_SIZE);wr8(seg,off,OFSTRUCT_SIZE);wr8(seg,off+1,1);
    wr16(seg,off+2,err);
    if(path[0]) {
        wr8(seg,off+8,'C');wr8(seg,off+9,':');wr8(seg,off+10,'\\');
        for(j=0;path[j];j++) wr8(seg,off+11+j,path[j]=='/'?'\\':path[j]);
    }
    return h<0?0xffff:(u16)h;
}

/* Win16 numbers drives from A:=0. The confined virtual C: volume is
 * local/fixed; no other DOS drive is mapped (Win16 unknown-drive result 0). */
u32 k_GetDriveType(u16 ss,u16 ap)
{ return ap<=0xfffeu && AW(0)==2 ? 3 : 0; }

/* Win16 returns AL=drive letter, AH=':', DX=1. The only mapped drive is C. */
u32 k_GetTempDrive(u16 ss,u16 ap)
{
    (void)ss;(void)ap;
    return 0x00013a43UL;
}
/* GetTempFileName(drive,prefix,unique,out): unique zero reserves the file,
 * nonzero only formats its name. Numeric DOS drive 3 names C:, including
 * the high-bit forced-drive form used by Win16. All files stay in mapped C:. */
u32 k_GetTempFileName(u16 ss,u16 ap)
{
    static u16 sequence=1;
    const char hex[]="0123456789ABCDEF";
    char prefix[PATHLEN],name[16],path[PATHLEN];
    u16 off=AW(0),seg=AW(2),unique=AW(4),drive=AW(10)&0x7f;
    unsigned tries,n;
    if((drive && drive!=3 && drive!='C' && drive!='c') || !far_range(seg,off,15)) return 0;
    if(AW(6)||AW(8)) { if(read_name(AW(8),AW(6),prefix)) return 0; }
    else strcpy(prefix,"TM");
    strcpy(name,"C:\\~TM0000.TMP");
    for(n=0;n<2 && prefix[n];n++) {
        unsigned char c=prefix[n];
        if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_')) return 0;
        name[4+n]=c>='a'&&c<='z'?c-32:c;
    }
    for(tries=0;tries<256;tries++) {
        u16 number=unique?unique:sequence++;
        int fd;
        if(!sequence) sequence=1;
        if(!number) number=1;
        for(n=0;n<4;n++) name[6+n]=hex[(number>>(12-4*n))&15];
        if(unique) { fcopy_out(seg,off,name,15); return number; }
        if(local_path(name,path,1)) { if(errno==EEXIST) continue; return 0; }
        fd=open(path,O_RDWR|O_CREAT|O_EXCL,0600);
        if(fd>=0) {
            close(fd);fcopy_out(seg,off,name,15);return number;
        }
        if(errno!=EEXIST) return 0;
    }
    return 0;
}

/* When a Windows directory is configured, both a bare private
 * profile name and that directory's qualified DOS path refer to it. */
int files_private_profile(const char *input, char *out, int write)
{
 char dir[PATHLEN], actual[PATHLEN], candidate[PATHLEN];
 const char *configured=getenv("W16WINDIR"), *p, *base=input;
 unsigned n, ext=0;
 for(p=input;*p;p++)if(*p=='/'||*p=='\\')base=p+1;
 for(p=base,n=0;*p;p++,n++) {
     unsigned char c=*p;
     if(c=='.'){if(ext||!n||n>8)return -1; ext=n+1; continue;}
     if(!((c>='0'&&c<='9')||(c>='A'&&c<='Z')||(c>='a'&&c<='z')||c=='_'||c=='-'))return -1;
 }
 if(!n||(!ext&&n>8)||(ext&&(n==ext||n-ext>3)))return -1;
 if(!configured||!*configured) {
     if(base!=input)return -1;
     for(n=0;base[n];n++)out[n]=(base[n]>='A'&&base[n]<='Z')?base[n]+32:base[n];
     out[n]=0;return 0;
 }
 if(strlen(configured)<3||configured[1]!=':'||
    (configured[2]!='\\'&&configured[2]!='/')||
    files_directory(configured,dir,0))return -1;
 if(base!=input) {
     unsigned prefix=base-input;
     if(prefix<3||prefix>=sizeof(candidate)||input[1]!=':'||
        (input[2]!='\\'&&input[2]!='/'))return -1;
     memcpy(candidate,input,prefix);candidate[prefix]=0;
     if(files_directory(candidate,actual,0)||strcmp(actual,dir))return -1;
 }
 n=strlen(dir);
 if(n+strlen(base)+5>sizeof(candidate))return -1;
 strcpy(candidate,"C:\\");strcat(candidate,dir);strcat(candidate,"/");
 n=strlen(candidate);
 for(;*base;base++)candidate[n++]=(*base>='A'&&*base<='Z')?*base+32:*base;
 candidate[n]=0;
 if(local_path(candidate,actual,write?1:0)||strlen(actual)>=60)return -1;
 strcpy(out,actual);return 0;
}

/* There is no implicit Windows installation in a mapped DOS drive. Require
 * an explicitly configured absolute DOS path, and verify its real directory
 * under the existing drive mapping without changing the logical cwd. */
u32 k_GetWindowsDirectory(u16 ss,u16 ap)
{
 char native[PATHLEN],dos[PATHLEN];const char *configured=getenv("W16WINDIR");
 u16 size=AW(0),off=AW(2),seg=AW(4),n,i;
 if(!configured||(configured[0]!='C'&&configured[0]!='c')||configured[1]!=':'||
    (configured[2]!='\\'&&configured[2]!='/')||files_directory(configured,native,0))return 0;
 strcpy(dos,"C:\\");
 if(strcmp(native,"."))strcat(dos,native);
 for(i=3;dos[i];i++)if(dos[i]=='/')dos[i]='\\';
 n=strlen(dos);
 if(size<=n)return n+1;
 if(!far_range(seg,off,n+1))return 0;
 fcopy_out(seg,off,dos,n+1);return n;
}

/* Only mapped regular Win16 executables, with current-directory then explicit
 * configured Windows-directory lookup. No native PATH or shell execution. */
int files_executable(const char *input,char *out)
{
 char name[PATHLEN],path[PATHLEN];const char *p,*base=input,*windir;unsigned n;
 if(strlen(input)>=sizeof(name)){errno=ENAMETOOLONG;return -1;}
 for(p=input;*p;p++)if(*p=='/'||*p=='\\'||*p==':')base=p+1;
 strcpy(name,input);
 if(!strchr(base,'.')){if(strlen(name)+5>sizeof(name)){errno=ENAMETOOLONG;return -1;}strcat(name,".exe");}
 if(!local_path(name,out,0))return 0;
 if(errno!=ENOENT||base!=input)return -1;
 windir=getenv("W16WINDIR");
 if(!windir||strlen(windir)<3||(windir[0]!='C'&&windir[0]!='c')||windir[1]!=':'||
    (windir[2]!='\\'&&windir[2]!='/')||files_directory(windir,path,0))return -1;
 n=strlen(windir);
 if(n+strlen(name)+2>sizeof(path)){errno=ENAMETOOLONG;return -1;}
 strcpy(path,windir);path[n++]='\\';strcpy(path+n,name);
 return local_path(path,out,0);
}

#if W16_SELFLOAD
#include <dirent.h>
#include "filelist.h"
/* DOS find first/next. The directory and pattern stay here; the caller's DTA
 * carries the search number and the position to resume from. */
#define NFIND 3
static struct {char dir[PATHLEN],pattern[14];u16 serial;} finds[NFIND];
static u16 dta_seg,dta_off,find_serial;
void files_set_dta(u16 seg,u16 off){dta_seg=seg;dta_off=off;}
u16 files_find(int first,u16 seg,u16 off,u16 attr)
{
    char name[PATHLEN],path[PATHLEN],*leaf;
    DIR *d;struct dirent *e;struct stat st;struct tm *tm;
    u16 k,n,serial,pos,want,err=18;
    if(!dta_seg||!far_range(dta_seg,dta_off,43))return file_error(5,1);
    if(first) {
        if(read_name(seg,off,name))return file_errno(2);
        if(attr&8)return file_error(18,2);              /* no volume label */
        for(leaf=name+strlen(name);leaf>name&&leaf[-1]!='\\'&&leaf[-1]!='/'&&leaf[-1]!=':';leaf--)
            ;
        if(strlen(leaf)>=sizeof(finds[0].pattern))return file_error(18,2);
        serial=++find_serial;k=serial%NFIND;pos=0;want=attr;
        strcpy(finds[k].pattern,leaf);
        strcpy(leaf,"X");                               /* any name: only its directory is wanted */
        if(local_path(name,path,1))return file_error(3,2);
        leaf=strrchr(path,'/');
        if(leaf)*leaf=0;else strcpy(path,".");
        strcpy(finds[k].dir,path[0]?path:"/");
        finds[k].serial=serial;
    } else {
        serial=rd16(dta_seg,dta_off+1);k=serial%NFIND;
        pos=rd16(dta_seg,dta_off+3);want=rd8(dta_seg,dta_off+5);
        if(!serial||finds[k].serial!=serial)return file_error(18,2);
    }
    d=opendir(finds[k].dir);
    if(!d)return file_error(3,2);
    for(n=0;(e=readdir(d))!=0;n++) {
        int isdir;
        if(n<pos||strlen(e->d_name)>12||!filelist_matches(finds[k].pattern,e->d_name))continue;
        if(strlen(finds[k].dir)+strlen(e->d_name)+2>sizeof(path))continue;
        strcpy(path,finds[k].dir);strcat(path,"/");strcat(path,e->d_name);
        if(stat(path,&st))continue;
        isdir=S_ISDIR(st.st_mode);
        if((isdir&&!(want&0x10))||(!isdir&&!S_ISREG(st.st_mode))||(e->d_name[0]=='.'&&!isdir&&!(want&2)))continue;
        wr8(dta_seg,dta_off,3);wr16(dta_seg,dta_off+1,serial);wr16(dta_seg,dta_off+3,n+1);
        wr8(dta_seg,dta_off+5,(u8)want);wr8(dta_seg,dta_off+21,isdir?0x10:0x20);
        tm=localtime(&st.st_mtime);
        wr16(dta_seg,dta_off+22,(tm->tm_hour<<11)|(tm->tm_min<<5)|(tm->tm_sec/2));
        wr16(dta_seg,dta_off+24,((tm->tm_year-80)<<9)|((tm->tm_mon+1)<<5)|tm->tm_mday);
        wr16(dta_seg,dta_off+26,(u16)st.st_size);wr16(dta_seg,dta_off+28,(u16)((u32)st.st_size>>16));
        for(k=0;e->d_name[k];k++)wr8(dta_seg,dta_off+30+k,e->d_name[k]>='a'&&e->d_name[k]<='z'?e->d_name[k]-32:e->d_name[k]);
        wr8(dta_seg,dta_off+30+k,0);
        err=0;
        break;
    }
    closedir(d);
    return err?file_error(err,2):0;
}
#endif
