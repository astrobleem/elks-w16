/* Bounded storage for real filesystem-backed Win16 file-dialog lists. */
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include "filelist.h"
static unsigned fold(unsigned c){return c>='a'&&c<='z'?c-32:c;}
int filelist_matches(const char *p,const char *s)
{
    const char *star=0,*retry=0;
    if(!strcmp(p,"*.*"))p="*";
    while(*s){
        if(*p=='?'||fold(*p)==fold(*s)){p++;s++;}
        else if(*p=='*'){star=++p;retry=s;}
        else if(star){p=star;s=++retry;}
        else return 0;
    }
    while(*p=='*')p++;
    return !*p;
}
void filelist_clear(struct filelist *l)
{
    unsigned i;for(i=0;i<l->count;i++)free(l->text[i]);
    memset(l,0,sizeof(*l));l->selected=-1;
}
int filelist_insert(struct filelist *l,u16 index,const char *text)
{
    unsigned n=strlen(text);char *p;
    if(index==0xffff)index=l->count;
    if(index>l->count)return -1;
    if(l->count>=FILELIST_MAX||n>=124)return -2;
    p=malloc(n+1);if(!p)return -2;memcpy(p,text,n+1);
    memmove(l->text+index+1,l->text+index,(l->count-index)*sizeof(l->text[0]));
    l->text[index]=p;l->count++;return index;
}
int filelist_add(struct filelist *l,const char *text,int sorted)
{
    u16 i=l->count;
    if(sorted)while(i&&strcmp(l->text[i-1],text)>0)i--;
    return filelist_insert(l,i,text);
}
int filelist_delete(struct filelist *l,u16 index)
{
    if(index>=l->count)return -1;
    free(l->text[index]);
    --l->count;
    memmove(l->text+index,l->text+index+1,(l->count-index)*sizeof(l->text[0]));
    l->text[l->count]=0;
    if(l->selected==(i16)index)l->selected=-1;
    else if(l->selected>(i16)index)l->selected--;
    if(l->top && (l->top>index || l->top>=l->count))l->top--;
    return l->count;
}
int filelist_scan(struct filelist *l,const char *directory,const char *pattern,u16 flags)
{
    DIR *d;struct dirent *e;struct stat st;char path[256],label[128];int result=0,isdir;
    d=opendir(directory);if(!d)return -1;
    while((e=readdir(d))!=0){
        if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;
        if(strlen(directory)+strlen(e->d_name)+2>sizeof(path)||strlen(e->d_name)+3>sizeof(label))continue;
        strcpy(path,directory);strcat(path,"/");strcat(path,e->d_name);
        if(lstat(path,&st)||S_ISLNK(st.st_mode))continue;
        isdir=S_ISDIR(st.st_mode);
        if(isdir){if(!(flags&0x10))continue;}
        else if(!S_ISREG(st.st_mode)||(flags&0x8000)||!filelist_matches(pattern,e->d_name))continue;
        if(e->d_name[0]=='.'&&!(flags&2))continue;
        if(isdir){strcpy(label,"[");strcat(label,e->d_name);strcat(label,"]");}
        else strcpy(label,e->d_name);
        if(filelist_add(l,label,1)<0){result=-2;break;}
    }
    closedir(d);return result;
}
