/* SPDX-License-Identifier: MIT */
/* Tandy HX/EX/SX stock real-mode reservation verification.
 * Read-only standard stock ELKS meminfo interface; never treats a boot
 * option or an environment variable alone as evidence of available VRAM.
 */
#define __LIBC__
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <errno.h>
#include <stddef.h>
#include <linuxmt/types.h>
#include <linuxmt/mm.h>
#include <linuxmt/mem.h>
#include <linuxmt/segment.h>
#include <linuxmt/kdev_t.h>
extern int protected_mode(void);
extern int w16_video(void);

static unsigned short peekw(unsigned seg,unsigned off) {
 volatile unsigned char __far *p=(volatile unsigned char __far*)_MK_LP(seg,off);
 return p[0]|(p[1]<<8);
}
static unsigned char peekb(unsigned seg,unsigned off) {
 volatile unsigned char __far *p=(volatile unsigned char __far*)_MK_LP(seg,off);
 return *p;
}
int tandy_bios(void) {
 unsigned e,c;
 if(protected_mode()) return 0;
 /* Standard VGA/EGA tests must not identify an exclusive adapter first. */
 if(w16_video()>0 || peekw(0xc000,0)==0xaa55 ||
    peekw(0x40,0x13)!=624 || peekw(0x40,0x63)!=0x3d4 ||
    (peekb(0x40,0xb5)&0x10) || peekw(0,0x40)!=0xf065 ||
    peekw(0,0x42)!=0xf000 || peekw(0xf000,0xc000)!=0x4221 ||
    peekb(0xffff,0x0e)!=0xff) return 0;
 e=peekw(0xf000,0xf066);c=peekw(0xf000,0xf06e);
 if(!((e==0xe856 && c==0xe868)||(e==0x0e29 && c==0x0e41))) return 0;
 return peekw(0xf000,0xf072)==0xff2e && peekw(0xf000,0xf074)==0x77a5 &&
        peekw(0xf000,0xf076)==0x20f0 && peekw(0xf000,0xf13c)==0x06f6 &&
        peekw(0xf000,0xf13e)==0x00b5 && peekw(0xf000,0xf140)==0x7410 &&
        peekw(0xf000,0xf149)==0x0a3c;
}
static int boot_policy(void) {
 char buf[1025], *p,*q;
 int fd,n,seen=0,fork_reservation=0,i;
 struct stat st;
 fd=open("/bootopts",O_RDONLY); if(fd<0)return 0;
 if(fstat(fd,&st)<0||!S_ISREG(st.st_mode)||st.st_size>1023||st.st_size<3){close(fd);return 0;}
 n=read(fd,buf,sizeof(buf));close(fd);
 if(n!=st.st_size)return 0;
 for(i=0;i<n;i++)if(!buf[i])return 0;
 if(n<3||n>1023||buf[0]!='#'||buf[1]!='#')return 0;
 buf[n]=0;
 p=buf;
 while(*p) {
  while(*p==' '||*p=='\t'||*p=='\r'||*p=='\n')++p;
  if(!*p)break;
  if(*p=='#'){while(*p&&*p!='\n')++p;continue;}
  q=p;while(*q&&*q!=' '&&*q!='\t'&&*q!='\r'&&*q!='\n'&&*q!='#')++q;
  if(q==p)return 0;
  if(*q=='#')return 0; /* require whitespace before inline comment */
  if(*q)*q++=0;
  if(!strncmp(p,"mem=",4)){if(strcmp(p,"mem=608")||++seen!=1)return 0;}
  else if(!strncmp(p,"tandyvideo=",11)){if(strcmp(p,"tandyvideo=1")||++fork_reservation!=1)return 0;}
  else if(!strncmp(p,"umb=",4)||!strncmp(p,"hma=",4)||
          !strncmp(p,"romfs=",6)||!strncmp(p,"ramdisk=",8))return 0;
  else if(!strncmp(p,"xms=",4)&&strcmp(p,"xms=off"))return 0;
  else if(!strncmp(p,"dmesg=",6)&&strcmp(p,"dmesg=0"))return 0;
  else if(!strncmp(p,"root=rd",7)||!strncmp(p,"root=rom",8))return 0;
  p=q;
 }
 return seen==1||fork_reservation==1;
}
static int no_preloaded_ramdisk(void) {
 struct stat st;
 int fd;
 if(stat("/dev/rd0",&st)<0||!S_ISBLK(st.st_mode)||st.st_rdev!=MKDEV(1,0))return 0;
 fd=open("/dev/rd0",O_RDONLY);
 if(fd<0)return errno==ENXIO||errno==ENODEV;
 if(fstat(fd,&st)<0){close(fd);return 0;}
 close(fd);
 return S_ISBLK(st.st_mode)&&st.st_rdev==MKDEV(1,0)&&st.st_size==0;
}

/* Same RM layout and read-only calls used by stock meminfo. */
/* RM meminfo wire layout, independently of the host toolchain's
 * configured 286 PM kernel. The runtime rejects protected mode before
 * querying the stock diagnostic interface. */
struct rm_link { unsigned prev, next; };
struct rm_segment {
 struct rm_link all, free;
 unsigned base;
 unsigned char flags, ref_count;
 unsigned pid;
 unsigned long addr;
 unsigned size;
};
typedef char assert_rm_list[(sizeof(struct rm_link)==4)?1:-1];
typedef char assert_rm_seg[(sizeof(struct rm_segment)==20&&
    offsetof(struct rm_segment,size)==18&&offsetof(struct rm_segment,base)==8&&
    offsetof(struct rm_segment,addr)==14)?1:-1];
#ifndef CONFIG_286_PMODE
typedef char assert_elks_rm[(sizeof(segment_s)==sizeof(struct rm_segment)&&
    offsetof(segment_s,size)==offsetof(struct rm_segment,size)&&
    offsetof(segment_s,addr)==offsetof(struct rm_segment,addr))?1:-1];
#endif
struct extent { unsigned off,base,size,next,prev; unsigned char flags,ref; unsigned pid; };
static struct extent ext[128];
static int read_desc(int fd,unsigned ds,unsigned off,void *out,unsigned n) {
 if(!off||((unsigned long)off+n>65536UL)||
    ((unsigned long)ds*16+off+n>0x98000UL))return 0;
 return lseek(fd,_MK_LP(ds,off),SEEK_SET)!=-1 && read(fd,out,n)==(int)n;
}
static int one_map(int fd,unsigned ds,unsigned h,int compare,unsigned *count) {
 struct rm_link root;
 struct rm_segment s;
 unsigned off,prev,i,j;
 unsigned long top=0,free=0,used=0,end,other;
 struct mem_usage mu;
 if(!read_desc(fd,ds,h,&root,sizeof(root)))return 0;
 off=(unsigned)root.next;prev=h;i=0;
 while(off!=h) {
  if(i>=128||!read_desc(fd,ds,off,&s,sizeof(s))||(unsigned)s.all.prev!=prev||
     !s.size||s.addr!=0)return 0;
  end=(unsigned long)s.base+s.size;
  if(end>0x9800UL||s.base<0x50)return 0;
  if(s.flags==SEG_FLAG_FREE) {
   /* ELKS seg_free sets FREE and clears pid, but direct fmemfree
    * and exit cleanup can leave the former single reference count.
    * Keep the counter in both snapshots; reject owners or other counts. */
   if(s.pid||s.ref_count>1)return 0;
   free+=s.size;
  } else {
   unsigned type=s.flags&SEG_FLAG_TYPE;
   if((s.flags&~(SEG_FLAG_USED|SEG_FLAG_ALIGN1K|SEG_FLAG_TYPE))||
      !(s.flags&SEG_FLAG_USED)||!s.ref_count||type<1||type>7||
      type==SEG_FLAG_RAMDSK||(s.flags&SEG_FLAG_ALIGN1K && (s.base&63)))return 0;
   used+=s.size;
  }
  for(j=0;j<i;j++) {
   other=(unsigned long)ext[j].base+ext[j].size;
   if(ext[j].off==off||(s.base<other && ext[j].base<end))return 0;
  }
  if(top<end)top=end;
  if(compare) {
   if(i>=*count||ext[i].off!=off||ext[i].base!=s.base||ext[i].size!=s.size||
      ext[i].next!=(unsigned)s.all.next||ext[i].prev!=(unsigned)s.all.prev||
      ext[i].flags!=s.flags||ext[i].ref!=s.ref_count||ext[i].pid!=s.pid)return 0;
  } else {
   ext[i].off=off;ext[i].base=s.base;ext[i].size=s.size;
   ext[i].next=(unsigned)s.all.next;ext[i].prev=(unsigned)s.all.prev;
   ext[i].flags=s.flags;ext[i].ref=s.ref_count;ext[i].pid=s.pid;
  }
  prev=off;off=(unsigned)s.all.next;++i;
 }
 if(i==0||prev!=(unsigned)root.prev||top!=0x9800UL||
    ioctl(fd,MEM_GETUSAGE,&mu)<0||mu.xms_free||mu.xms_used||
    mu.main_free!=((free+31)>>6)||mu.main_used!=((used+31)>>6))return 0;
 if(compare && *count!=i)return 0;
 *count=i;return 1;
}
/* Retain fail-closed semantics. No mode switch is issued here. */
int tandy_stock_reserved(void) {
 int fd,ok=0; unsigned count=0;
 unsigned ds=0,h=0,d=0xffff,ds2=0,h2=0,d2=0xffff;
 struct stat st;
 if(!tandy_bios()||!boot_policy()||!no_preloaded_ramdisk())return 0;
 fd=open("/dev/kmem",O_RDONLY|O_ALT);
 if(fd<0)return 0;
 if(fstat(fd,&st)<0||!S_ISCHR(st.st_mode)||st.st_rdev!=MKDEV(1,2))goto done;
 if(ioctl(fd,MEM_GETDS,&ds)<0||!ds||ioctl(fd,MEM_GETSEGALL,&h)<0||
    ioctl(fd,MEM_GETDMSG,&d)<0||d)goto done;
 if(!one_map(fd,ds,h,0,&count)||!one_map(fd,ds,h,1,&count))goto done;
 if(ioctl(fd,MEM_GETDS,&ds2)<0||ioctl(fd,MEM_GETSEGALL,&h2)<0||
    ioctl(fd,MEM_GETDMSG,&d2)<0||ds!=ds2||h!=h2||d2)goto done;
 ok=1;
done: close(fd);return ok;
}
