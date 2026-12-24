#include <assert.h>
#include <stdio.h>
#include "w16.h"
#include "launch.h"
extern int host_live,host_fail_after;
u16 launch_tasks(void){return 1;}
u32 k_MakeProcInstance(u16,u16),k_FreeProcInstance(u16,u16),k_GetProcAddress(u16,u16);

static void loaded(struct ne_module *m,const char *path)
{
    assert(!ne_open(m,path));
    assert(!ne_check_imports(m));
    assert(!ne_load(m));
}
static void ptr(u16 seg,u16 off,u16 es,u16 eo)
{assert(rd16(seg,off)==eo&&rd16(seg,off+2)==es);}

static void real_fixture(const char *path)
{
    struct ne_module m;
    u16 s,o;
    int i;
    loaded(&m,path);
    assert(m.nseg==6&&m.total_bytes==6480&&host_live==7);
    assert(m.entrycount==3&&m.entryseg);
    assert(!ne_entry(&m,1,&s,&o)&&s==4&&o==0);
    assert(!ne_entry(&m,2,&s,&o)&&s==2&&o==0);
    assert(!ne_entry(&m,3,&s,&o)&&s==3&&o==0);
    ptr(m.dgroup,28,m.entryseg,0);ptr(m.dgroup,32,m.entryseg,5);
    ptr(m.dgroup,36,m.entryseg,10);ptr(m.seg[1].sel,29,m.entryseg,10);
    for(i=0;i<3;i++){
        u16 target=(u16)(i==0?4:i==1?2:3);
        assert(rd8(m.entryseg,i*5)==0xea);
        ptr(m.entryseg,i*5+1,m.seg[target-1].sel,0);
        assert(ne_stable_callback(&m,m.entryseg,i*5));
    }
#if W16_COMPACT_EXPORTS
    assert(!m.compact_export_count&&m.enttab);
#endif
    assert(ne_load(&m)==W16_EUNSUPP);
    ne_free(&m);assert(!host_live&&!m.entryseg&&!m.entrycount);
    for(i=0;i<7;i++){
        assert(!ne_open(&m,path)&&!ne_check_imports(&m));
        host_fail_after=i;
        assert(ne_load(&m)==W16_ENOMEM);
        ne_free(&m);assert(!host_live);
        host_fail_after=-1;
    }
}
static void paired_fixture(const char *path)
{
    struct ne_module m;
    u16 s,o,c,es,args;
    u32 thunk,got;
    loaded(&m,path);
    c=m.seg[0].sel;es=m.entryseg;
    assert(m.entrycount==3&&es&&host_live==5);
    ptr(c,0,es,0);assert(rd16(c,4)==es&&rd16(c,7)==5);
    ptr(c,10,c,32);ptr(c,14,c,1);ptr(c,18,m.dgroup,4);
    ptr(c,22,es,10);ptr(c,26,es,5);ptr(c,30,es,0);ptr(c,34,es,0);
    assert(rd16(c,38)==0);
    assert(!ne_export(&m,"MOV1",0,&s,&o)&&s==2&&o==2);
    assert(!ne_export_target(&m,"MOV1",0,&s,&o)&&s==es&&o==0);
    assert(!ne_export_target(&m,0,2,&s,&o)&&s==es&&o==0);
    assert(!ne_export_target(&m,"ALIAS",0,&s,&o)&&s==es&&o==10);
    assert(!ne_export_target(&m,"FIXED",0,&s,&o)&&s==c&&o==1);
    assert(ne_export_target(&m,"DPOINT",0,&s,&o));
    assert(ne_export_target(&m,"HOLE",0,&s,&o));
    assert(ne_export_target(&m,0,0,&s,&o)&&ne_export_target(&m,0,999,&s,&o));
    assert(ne_stable_callback(&m,es,0)&&ne_stable_callback(&m,es,5)&&ne_stable_callback(&m,es,10));
    assert(!ne_stable_callback(&m,es,1)&&!ne_stable_callback(&m,es,15)&&!ne_stable_callback(&m,es,0xffff));
    assert(!ne_stable_callback(&m,c,0));
    w16_mod=&m;
    assert(task_callback_instance(es,0)==m.dgroup&&task_callback_instance(c,1)==m.dgroup);
    assert(!task_callback_instance(es,1)&&!task_callback_instance(es,15));
    wr16(es,3,m.seg[2].sel); /* another owned code target is not the immutable entry */
    assert(!task_callback_instance(es,0));wr16(es,3,m.seg[1].sel);
    wr8(es,0,0x90);assert(!task_callback_instance(es,0));wr8(es,0,0xea);
    assert(!seg_alloc(3,&args));
    wr16(args,0,m.dgroup);wr16(args,2,5);wr16(args,4,es);
    thunk=k_MakeProcInstance(args,0);assert(thunk&&task_callback_instance((u16)(thunk>>16),(u16)thunk)==m.dgroup);
    wr16(args,0,(u16)thunk);wr16(args,2,(u16)(thunk>>16));
    k_FreeProcInstance(args,0);assert(!task_callback_instance((u16)(thunk>>16),(u16)thunk));
    wr16(args,0,2);wr16(args,2,0);wr16(args,4,m.dgroup);
    got=k_GetProcAddress(args,0);assert(got==((u32)es<<16));
    fcopy_out(args,16,"ALIAS",6);wr16(args,0,16);wr16(args,2,args);
    assert(k_GetProcAddress(args,0)==(((u32)es<<16)|10));
    seg_free(args);w16_mod=0;ne_free(&m);assert(!host_live);
}
int main(int argc,char **argv)
{
    struct ne_module m;
    int i,e;
    assert(argc>=4);
    real_fixture(argv[1]);paired_fixture(argv[2]);
    for(i=3;i<argc;i++){
        e=ne_open(&m,argv[i]);if(!e)e=ne_check_imports(&m);if(!e)e=ne_load(&m);
        assert(e==W16_ERELOC);
        ne_free(&m);assert(!host_live);
    }
    puts("movable entry, fixed/data, coherent split/far chain, exports, callback validation and failure cleanup passed");
    return 0;
}
