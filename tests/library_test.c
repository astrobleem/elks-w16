#include <assert.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include "w16.h"
#include "launch.h"
/* Standalone loader check: inject session counts without a native launcher. */
static u16 session_task_count=1;
u16 launch_tasks(void){return session_task_count;}
extern int host_live,host_fail_after;
u32 k_GetModuleHandle(u16,u16),k_GetNumTasks(u16,u16),k_GetCurrentTask(u16,u16),k_GetDriveType(u16,u16);
u32 k_LoadLibrary(u16,u16),k_FreeLibrary(u16,u16),k_GetProcAddress(u16,u16);
#if W16_COMPACT_EXPORTS
static unsigned fail_size,failed;
void *__real_malloc(size_t n);
void *__wrap_malloc(size_t n)
{if(fail_size&&n==fail_size){failed++;return 0;}return __real_malloc(n);}
#endif
static void extra_entries(char **argv)
{
    struct ne_module m;u16 s,o;int i;
    for(i=0;i<4;i++){
        assert(!ne_open_library(&m,argv[i]));
        assert(!ne_check_imports(&m));
        if(!i){
            assert(!ne_export(&m,"draw",0,&s,&o)&&s==1&&o==0);
            assert(!ne_export(&m,"DRAWALIAS",0,&s,&o));
            assert(!ne_export(&m,"X",0,&s,&o));
            assert(!ne_export(&m,0,1,&s,&o));
            assert(ne_export(&m,0,2,&s,&o));
            assert(!ne_export(&m,0,3,&s,&o));
            assert(ne_export(&m,0,4,&s,&o));
            assert(ne_export(&m,0,5,&s,&o));
            assert(ne_export(&m,0,6,&s,&o));
            assert(ne_export(&m,0,7,&s,&o));
            assert(!ne_export(&m,0,8,&s,&o));
        }
        assert(!ne_load(&m));
#if W16_COMPACT_EXPORTS
        assert(m.compact_export_count==(i==0?5:i==3?1:0));
        if(i==3)assert(!m.enttab);
        assert(ne_load(&m)==W16_EUNSUPP);
#endif
        assert((i!=3)==!ne_export(&m,0,1,&s,&o));
        if(!i){
            assert(!ne_export(&m,"draw",0,&s,&o)&&s==1&&o==0);
            assert(!ne_export(&m,"DrawAlias",0,&s,&o));
            assert(!ne_export(&m,"X",0,&s,&o));
            assert(ne_export(&m,0,2,&s,&o));
            assert(!ne_export(&m,0,3,&s,&o));
            assert(ne_export(&m,0,4,&s,&o));
            assert(ne_export(&m,0,5,&s,&o));
            assert(ne_export(&m,0,6,&s,&o));
            assert(ne_export(&m,0,7,&s,&o));
            assert(!ne_export(&m,0,8,&s,&o));
            assert(ne_export(&m,0,9,&s,&o));
            assert(rd8(m.seg[0].sel,0)==0xb8&&rd16(m.seg[0].sel,1)==m.dgroup);
        }
        ne_free(&m);assert(!host_live);
    }
#if W16_COMPACT_EXPORTS
    assert(!ne_open_library(&m,argv[0]));
    assert(!ne_check_imports(&m));
    fail_size=20;assert(!ne_load(&m));fail_size=0;
    assert(failed==1&&!m.compact_export_count&&m.enttab);
    assert(!ne_export(&m,0,3,&s,&o)&&s==1&&o==0);
    ne_free(&m);assert(!host_live);
#endif
}
int main(int argc,char **argv)
{
    struct ne_module app,dll;
    u16 s,o;
    int e;
    assert(argc==8);
    e=ne_open(&dll,argv[1]); assert(e==W16_EUNSUPP); ne_free(&dll);
    assert(!ne_open_library(&dll,argv[1]));
    assert(dll.library && !dll.loaded && dll.init_sp==0);
    assert(!ne_export(&dll,"draw",0,&s,&o) && s==1 && o==0);
    assert(!ne_export(&dll,"X",0,&s,&o)); /* resident export */
    assert(!ne_export(&dll,"DRAWALIAS",0,&s,&o));
    assert(ne_export(&dll,0,0,&s,&o));
    assert(ne_export(&dll,"DLLNAME",0,&s,&o));
    assert(ne_export(&dll,"missing",0,&s,&o));
    assert(ne_export(&dll,0,2,&s,&o)); /* out of code bounds */
    assert(ne_export(&dll,0,3,&s,&o)); /* not exported */
    assert(ne_export(&dll,0,4,&s,&o)); /* missing */
    assert(!ne_reserve_library_heap(&dll,8192));
    assert(dll.heap==32 && dll.dgroup_size==8208);
    assert(ne_reserve_library_heap(&dll,31)==W16_EUNSUPP);
    assert(ne_reserve_library_heap(&dll,65535)==W16_EUNSUPP);
    assert(!ne_check_imports(&dll));
    assert(!ne_open(&app,argv[2]));
    assert(app.heap==32 && app.heap_start==80 && app.init_sp==80 && app.dgroup_size==112);
    assert(ne_reserve_program_heap(&dll,8192)==W16_EUNSUPP);
    assert(ne_reserve_program_heap(&app,31)==W16_EUNSUPP);
    assert(ne_reserve_program_heap(&app,65535)==W16_EUNSUPP);
    assert(!ne_reserve_program_heap(&app,8191));
    assert(app.heap==32 && app.init_sp==80 && app.dgroup_size==8272);
    assert(ne_bind_library(&app,0,&dll)==W16_EIMPORT);
    assert(!ne_load(&dll));
#if W16_COMPACT_EXPORTS
    assert(dll.compact_export_count==3);
#endif
    assert(ne_reserve_library_heap(&dll,8192)==W16_EUNSUPP);
    assert(rd8(dll.seg[0].sel,0)==0xb8);
    assert(rd16(dll.seg[0].sel,1)==dll.dgroup);
    assert(!ne_bind_library(&app,0,&dll));
    assert(ne_bind_library(&app,1,&dll)==W16_EIMPORT);
    /* Reserve two initialized resident bytes for translation. The disk still
     * places its relocation count, not code, immediately after byte 15. */
    assert(app.seg[0].file_size==16 && app.seg[0].size==16);
    app.seg[0].size=18;
    app.seg[0].minalloc=18;
    assert(!ne_check_imports(&app));
    assert(!ne_load(&app));
    assert(ne_reserve_program_heap(&app,8192)==W16_EUNSUPP);
    assert(!rd8(app.dgroup,8271));
    assert(rd16(app.seg[0].sel,4)==0);
    assert(rd16(app.seg[0].sel,6)==dll.seg[0].sel);
    assert(rd16(app.seg[0].sel,10)==0);
    assert(rd16(app.seg[0].sel,12)==dll.seg[0].sel);
    assert(!rd16(app.seg[0].sel,16));
    {u16 args;assert(!seg_alloc(16,&args));w16_mod=&app;
     wr32(args,0,0);assert(k_GetModuleHandle(args,0)==app.dgroup&&k_GetNumTasks(0,0)==1);
     session_task_count=3;assert(k_GetNumTasks(0,0)==3);
     {u32 id=(u32)getpid();u16 task=task_current_handle();assert(task==(id<0xffffUL?(u16)id:0)&&k_GetCurrentTask(0,0)==task);
      app.library=1;assert(!task_current_handle());app.library=0;assert(task_current_handle()==task);}
     app.loaded=0;assert(!k_GetModuleHandle(args,0)&&!k_GetNumTasks(0,0)&&!k_GetCurrentTask(0,0));app.loaded=1;session_task_count=1;
     fcopy_out(args,32,"dllname.exe",12);wr16(args,0,32);wr16(args,2,args);
     assert(k_GetModuleHandle(args,0)==app.dgroup);
     fcopy_out(args,32,"test.DLL",9);assert(k_GetModuleHandle(args,0)==dll.dgroup);
     dll.loaded=0;assert(!k_GetModuleHandle(args,0));dll.loaded=1;
     fcopy_out(args,32,"USER",5);assert(!k_GetModuleHandle(args,0)); /* no fabricated provider heap */
     fcopy_out(args,32,"missing",8);assert(!k_GetModuleHandle(args,0));
     fcopy_out(args,32,"C:\\test.dll",12);assert(!k_GetModuleHandle(args,0));
     fcopy_out(args,32,"test.bad",9);assert(!k_GetModuleHandle(args,0));
     assert(!k_GetModuleHandle(args,0xffff));
     wr16(args,0,2);assert(k_GetDriveType(args,0)==3);
     wr16(args,0,0);assert(!k_GetDriveType(args,0));wr16(args,0,3);assert(!k_GetDriveType(args,0));
     wr16(args,0,0xffff);assert(!k_GetDriveType(args,0)&&!k_GetDriveType(args,0xffff));
     app.dependencies[0]=0;w16_aux=&dll;
     wr16(args,0,32);wr16(args,2,args);fcopy_out(args,32,"DLLNAME.DLL",12);
     assert(k_LoadLibrary(args,0)==2&&!dll.dynamic_refs);
     dll.initialized=1;
     assert(k_LoadLibrary(args,0)==dll.dgroup&&dll.dynamic_refs==1);
     assert(k_LoadLibrary(args,0)==dll.dgroup&&dll.dynamic_refs==2);
     fcopy_out(args,32,"X:\\DLLNAME.DLL",15);assert(k_LoadLibrary(args,0)==2&&dll.dynamic_refs==2);
     wr16(args,4,dll.dgroup);wr16(args,2,0);wr16(args,0,1);
     assert(k_GetProcAddress(args,0)==((u32)dll.seg[0].sel<<16));
     wr16(args,0,3);assert(!k_GetProcAddress(args,0));
     wr16(args,0,32);wr16(args,2,args);fcopy_out(args,32,"drawAlias",10);
     assert(k_GetProcAddress(args,0)==((u32)dll.seg[0].sel<<16));
     wr16(args,0,dll.dgroup);assert(!k_FreeLibrary(args,0)&&dll.dynamic_refs==1);
     assert(!k_FreeLibrary(args,0)&&!dll.dynamic_refs&&dll.loaded);
     assert(!k_FreeLibrary(args,0)&&!dll.dynamic_refs&&dll.loaded);
     {
      u16 kb;
      u32 named,ordinal;
      wr16(args,0,32);wr16(args,2,args);fcopy_out(args,32,"keyboard",9);
      kb=(u16)k_GetModuleHandle(args,0);
      assert(kb && kb!=app.dgroup && kb!=dll.dgroup);
      assert(k_LoadLibrary(args,0)==2);
      fcopy_out(args,32,"MapVirtualKey",14);wr16(args,4,kb);
      named=k_GetProcAddress(args,0);
      wr16(args,0,131);wr16(args,2,0);ordinal=k_GetProcAddress(args,0);
      assert(named&&named==ordinal);
      wr16(args,0,999);assert(!k_GetProcAddress(args,0));
     }
     w16_aux=0;app.dependencies[0]=&dll;
     w16_mod=0;assert(!k_GetModuleHandle(args,0)&&!k_GetNumTasks(0,0)&&!task_current_handle());seg_free(args);
    }
    assert(ne_bind_library(&app,0,&dll)==W16_EIMPORT);
    ne_free(&app); ne_free(&dll); assert(host_live==0);

    assert(!ne_open_library(&dll,argv[1]));
    assert(!ne_check_imports(&dll));
    host_fail_after=1;
    assert(ne_load(&dll)==W16_ENOMEM);
    ne_free(&dll); assert(host_live==0); host_fail_after=-1;
    assert(!ne_open_library(&dll,argv[3]));
    assert(ne_export(&dll,"draw",0,&s,&o)); /* truncated name entry */
    ne_free(&dll);
    extra_entries(argv+4);
    puts("DLL parsing, exports, prologue, named/ordinal relocations and cleanup passed");
    return 0;
}
