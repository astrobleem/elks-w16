/* Compact graphical Run/Explorer for the ELKS CGA console.
 * No concurrent W16 task: close the owned Nano-X session before exec.
 * SPDX-License-Identifier: MIT
 */
#include <nano-X.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/mount.h>
#include <linuxmt/limits.h>
#include <ctype.h>

#define PATHMAX 124
#define ROWS 6
#define ROWH 15
#define LISTY 53
#define H 190
static char cwd[PATHMAX], input[PATHMAX], status[64];
static struct entry { char name[PATHMAX]; char device[24]; int dir; } items[ROWS];
static int count, page, more, selected, editing, width, drives;
static GR_WINDOW_ID win;
static GR_GC_ID gc;
static const GR_COLOR black=GR_RGB(0,0,0), white=GR_RGB(255,255,255);
static GR_COLOR chrome, active;

static int isexe(const char *s)
{
    int n=strlen(s);
    return n>4 && s[n-4]=='.' && tolower((unsigned char)s[n-3])=='e'
        && tolower((unsigned char)s[n-2])=='x' && tolower((unsigned char)s[n-1])=='e';
}
static int printable(const char *s)
{
    for (; *s; ++s) if ((unsigned char)*s<32 || (unsigned char)*s>126) return 0;
    return 1;
}
static void refresh(void)
{
    DIR *d;
    struct dirent *e;
    struct stat st;
    int skip=page*ROWS;
    count=more=0; selected=0; input[0]=status[0]=0;
    if (!getcwd(cwd,sizeof(cwd))) strcpy(cwd,"(path too long)");
    if(drives) {
        struct statfs fs;
        int i;
        strcpy(cwd,"Mounted drives");
        for(i=0;i<NR_SUPER;i++) {
            const char *name;
            if(ustatfs(i,&fs,UF_NOFREESPACE)<0) continue;
            if(skip){--skip;continue;}
            if(count==ROWS){more=1;break;}
            name=devname(fs.f_dev,S_IFBLK);
            if(!name)name="device";
            strncpy(items[count].device,name,sizeof(items[count].device)-1);
            items[count].device[sizeof(items[count].device)-1]=0;
            if(memchr(fs.f_mntonname,0,sizeof(fs.f_mntonname)) && fs.f_mntonname[0]=='/'
               && printable(fs.f_mntonname)) {
                strcpy(items[count].name,fs.f_mntonname);
                items[count].dir=stat(fs.f_mntonname,&st)==0&&S_ISDIR(st.st_mode)&&st.st_dev==fs.f_dev?1:2;
            } else { strcpy(items[count].name,"(mount path unavailable)");items[count].dir=2; }
            ++count;
        }
        if(count) strcpy(input,items[0].name);
        return;
    }
    d=opendir(".");
    if (!d) { strcpy(status,"Cannot read this folder"); return; }
    while ((e=readdir(d))!=NULL) {
        if (!strcmp(e->d_name,".") || !strcmp(e->d_name,"..")
            || !printable(e->d_name) || strlen(e->d_name)>=PATHMAX
            || stat(e->d_name,&st)<0) continue;
        if (!S_ISDIR(st.st_mode) && !(S_ISREG(st.st_mode)&&isexe(e->d_name))) continue;
        if (skip) { --skip; continue; }
        if (count==ROWS) { more=1; break; }
        strcpy(items[count].name,e->d_name);
        items[count].device[0]=0;
        items[count++].dir=S_ISDIR(st.st_mode);
    }
    closedir(d);
    if (!count && page) { --page; refresh(); return; }
    if (count) strcpy(input,items[0].name);
}
static void fg(GR_COLOR c) { GrSetGCForeground(gc,c); }
static void box(int x,int y,int w,int h,GR_COLOR c)
{ fg(c); GrFillRect(win,gc,x,y,w,h); }
static void border(int x,int y,int w,int h)
{ fg(black); GrRect(win,gc,x,y,w,h); }
static void label(int x,int y,const char *s,GR_COLOR c)
{
    GR_SIZE w,h,b; int n=strlen(s);
    fg(c);
    while(n>0) {
        GrGetGCTextSize(gc,(void*)s,n,GR_TFASCII,&w,&h,&b);
        if(w<=width-x-7) break;
        --n;
    }
    if(n) GrText(win,gc,x,y,(void*)s,n,GR_TFASCII|GR_TFTOP);
}
static void button(int x,int y,int w,const char *s)
{ border(x,y,w,18); label(x+5,y+2,s,black); }
static void draw(void)
{
    int i;
    char row[PATHMAX+32];
    box(0,0,width,H,chrome); border(0,0,width,H);
    box(1,1,width-2,16,active); label(6,2,"Run Windows program",white);
    label(6,20,cwd,black);
    box(5,35,width-10,17,white);
    border(5,35,width-10,17);
    label(9,37,input,black);
    if(editing) {
        GR_SIZE w,h,b;
        GrGetGCTextSize(gc,input,strlen(input),GR_TFASCII,&w,&h,&b);
        if(w<width-18) { fg(black); GrLine(win,gc,10+w,38,10+w,48); }
    }
    box(5,LISTY,width-10,ROWS*ROWH+2,white);
    border(5,LISTY,width-10,ROWS*ROWH+2);
    for(i=0;i<count;i++) {
        int y=LISTY+1+i*ROWH;
        int hilite=!editing&&i==selected;
        if(hilite) box(6,y,width-12,ROWH,active);
        if(drives) sprintf(row,"[HD] %s %s",items[i].device,items[i].name);
        else sprintf(row,"%s%s",items[i].dir?"[DIR] ":"      ",items[i].name);
        label(9,y+1,row,hilite?white:black);
    }
    if (!count) label(9,LISTY+3,drives?"No mounted drives reported":"No folders or EXE files",black);
    label(6,145,status[0]?status:"F2: drives  Tab: path  Enter: open  Esc: cancel",black);
    button(5,166,35,"Up");
    button(43,166,55,"Drives");
    if(page) button(101,166,39,"Prev");
    if(more) button(143,166,39,"Next");
    button(width-121,166,56,!editing&&count&&items[selected].dir?"Open":"Run");
    button(width-61,166,56,"Cancel");
    GrFlush();
}
static void choose(int i)
{
    if(i<0||i>=count) return;
    selected=i; editing=0; strcpy(input,items[i].name); status[0]=0;
}
static void parent(void)
{
    if(drives){drives=0;page=0;editing=0;refresh();return;}
    if(chdir("..")<0) strcpy(status,"Cannot open parent folder");
    else { page=0; editing=0; refresh(); }
}
static int activate(void)
{
    struct stat st;
    if(!input[0]) return 0;
    if(drives && !editing && (selected>=count||items[selected].dir!=1)){
        strcpy(status,"Mount path not accessible");return 0;
    }
    if(stat(input,&st)<0) { strcpy(status,"File or folder not found"); return 0; }
    if(S_ISDIR(st.st_mode)) {
        if(chdir(input)<0) strcpy(status,"Cannot open this folder");
        else { drives=0;page=0; editing=0; refresh(); }
        return 0;
    }
    if(!S_ISREG(st.st_mode)||!isexe(input)) {
        strcpy(status,"Select a Windows .EXE"); return 0;
    }
    return 1;
}
extern int protected_mode(void);
extern int w16_video(void);
extern int tandy_bios(void);

int main(int argc,char **argv)
{
    GR_SCREEN_INFO si;
    GR_EVENT ev;
    int run=0;
    char target[PATHMAX+2];
    if(argc==2 && !strcmp(argv[1],"--video")) {
        int v;
        if(protected_mode()) { puts("unknown"); return 0; }
        if(tandy_bios()) { puts("TANDY"); return 0; }
        v=w16_video();
        puts(v==2?"VGA":v==1?"EGA":v==0?"CGA":"unknown");
        return 0;
    }
    /* Wrapper sets the matching server path or reuses the current session. */
    if(GrOpen()<0) { fputs("w16: could not open Run dialog\n",stderr); return 1; }
    GrGetScreenInfo(&si);
    width=si.cols>400?400:si.cols-4;
    chrome=si.ncolors>=4?GR_RGB(192,192,192):white;
    active=si.ncolors>=4?GR_RGB(0,0,170):black;
    if(width<300||si.rows<198) { GrClose(); fputs("w16: screen too small for Run dialog\n",stderr); return 1; }
    win=GrNewWindowEx(GR_WM_PROPS_NODECORATE|GR_WM_PROPS_NOMOVE,"Run Windows program",
        GR_ROOT_WINDOW_ID,(si.cols-width)/2,(si.rows-H)/2,width,H,chrome);
    gc=GrNewGC();
    GrSetGCUseBackground(gc,GR_FALSE);
    GrSelectEvents(win,GR_EVENT_MASK_EXPOSURE|GR_EVENT_MASK_KEY_DOWN|GR_EVENT_MASK_BUTTON_DOWN|GR_EVENT_MASK_CLOSE_REQ);
    refresh(); GrMapWindow(win); GrSetFocus(win); draw();
    for(;;) {
        unsigned key; int x,y,n;
        GrGetNextEvent(&ev);
        if(ev.type==GR_EVENT_TYPE_EXPOSURE) { draw(); continue; }
        if(ev.type==GR_EVENT_TYPE_CLOSE_REQ) break;
        if(ev.type==GR_EVENT_TYPE_KEY_DOWN) {
            key=ev.keystroke.ch;
            if(key==MWKEY_ESCAPE) break;
            if(key==MWKEY_ENTER) { if(activate()) { run=1; break; } }
            else if(key==MWKEY_F2) { drives=!drives;page=0;editing=0;refresh(); }
            else if(key==MWKEY_TAB) { editing=!editing; if(!editing&&count) choose(selected); }
            else if(key==21 && editing){ input[0]=0; status[0]=0; }
            else if(key==MWKEY_UP) { if(selected>0) choose(selected-1); else if(page){--page; refresh(); choose(count-1);} }
            else if(key==MWKEY_DOWN) { if(selected+1<count) choose(selected+1); else if(more){++page;refresh();} }
            else if(key==MWKEY_PAGEUP) { if(page){--page;refresh();} }
            else if(key==MWKEY_PAGEDOWN) { if(more){++page;refresh();} }
            else if(key==MWKEY_BACKSPACE) {
                if(!editing) parent();
                else if((n=strlen(input))>0) input[n-1]=0;
            } else if(key>=32&&key<=126) {
                if(!editing){editing=1;input[0]=0;}
                n=strlen(input);
                if(n<PATHMAX-1) {input[n]=key;input[n+1]=0;}
                status[0]=0;
            }
        } else if(ev.type==GR_EVENT_TYPE_BUTTON_DOWN) {
            x=ev.button.x;y=ev.button.y;
            if(y>=35&&y<52) editing=1;
            else if(y>LISTY&&y<LISTY+1+ROWS*ROWH) choose((y-LISTY-1)/ROWH);
            else if(y>=166&&y<184) {
                if(x>=width-61) break;
                else if(x>=width-121) { if(activate()){run=1;break;} }
                else if(x>=5&&x<40) parent();
                else if(x>=43&&x<98){drives=!drives;page=0;editing=0;refresh();}
                else if(x>=101&&x<140&&page){--page;refresh();}
                else if(x>=143&&x<182&&more){++page;refresh();}
            }
        } else continue;
        draw();
    }
    GrDestroyGC(gc);
    GrDestroyWindow(win);
    GrClose(); /* matched client waits for the owned server to restore console */
    if(!run) return 0;
    /* No shell expansion and no additional resident browser process. */
    if(input[0]=='/') strcpy(target,input);
    else {strcpy(target,"./");strcat(target,input);}
    execl("/lib/w16/w16","w16",target,(char*)0);
    perror("w16");
    return 1;
}
