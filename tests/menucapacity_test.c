#include "w16.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned char data[2049];
static struct menu_tmpl menu;
static unsigned put(unsigned p,unsigned v) { data[p++]=v;data[p++]=v>>8;return p; }
static unsigned fixture(unsigned count) {
    unsigned p=4,i;memset(data,0,sizeof(data));
    for(i=0;i<count;i++) {
        p=put(p,i+1==count?MF_END:0);p=put(p,100+i);
        memcpy(data+p,"Example",8);p+=8;
    } return p;
}
/* Independent old 8-bit menu item fixture: top-level popup, command,
 * separator, nested popup, command; ordinary WORD command ids. */
static unsigned legacy(void) {
    unsigned p=0;
    memset(data,0,sizeof(data));
    data[p++]=MF_POPUP|MF_END;memcpy(data+p,"&Tools",7);p+=7;
    data[p++]=0;p=put(p,0x1234);memcpy(data+p,"&Open",6);p+=6;
    data[p++]=0;p=put(p,0);data[p++]=0;
    data[p++]=MF_POPUP|MF_END;memcpy(data+p,"&View",6);p+=6;
    data[p++]=MF_END|MF_GRAYED;p=put(p,0x4567);memcpy(data+p,"&Zoom",6);p+=6;
    return p;
}
int main(int argc,char **argv) {
    unsigned n=fixture(104),i;u8 count;struct menu_item *exact;
    assert(!menu_parse_into(data,n,0,MENU_MAXITEMS,&count,0x0300)&&count==104);
    exact=malloc(count*sizeof(*exact));assert(exact);
    assert(!menu_parse_into(data,n,exact,count,&count,0x0300)&&count==104&&exact[103].id==203);
    assert(menu_parse_into(data,n,exact,103,&count,0x0300)<0);free(exact);
    assert(n>512 && !menu_parse(data,n,&menu,0x0300)&&menu.n==104);
    assert(menu.it[103].id==203);
    n=fixture(128);assert(!menu_parse(data,n,&menu,0x0300)&&menu.n==128);
    for(i=0;i<n;i++)assert(menu_parse(data,i,&menu,0x0300)<0);
    n=fixture(129);assert(menu_parse(data,n,&menu,0x0300)<0);
    /* An arbitrary header offset must not wrap to the first item. */
    n=fixture(1);data[2]=0xff;data[3]=0xff;assert(menu_parse(data,n,&menu,0x0300)<0);
    n=legacy();
    assert(!menu_parse_into(data,n,0,MENU_MAXITEMS,&count,0x0203)&&count==5);
    assert(!menu_parse(data,n,&menu,0x0203)&&menu.n==5);
    assert(menu.it[0].parent==0xff&&menu.it[0].flags==MF_POPUP&&!strcmp(menu.it[0].text,"&Tools"));
    assert(menu.it[1].parent==0&&menu.it[1].id==0x1234&&!strcmp(menu.it[1].text,"&Open"));
    assert(menu.it[2].parent==0&&menu.it[2].flags==MF_SEPARATOR);
    assert(menu.it[3].parent==0&&menu.it[3].flags==MF_POPUP);
    assert(menu.it[4].parent==3&&menu.it[4].id==0x4567&&menu.it[4].flags==MF_GRAYED);
    assert(!menu_parse(data,n,&menu,0x0100));
    assert(menu_parse(data,n,&menu,0x0300)<0);
    assert(menu_parse(data,n,&menu,0)<0);
    for(i=0;i<n;i++)assert(menu_parse(data,i,&menu,0x0203)<0);
    assert(menu_parse_into(data,n,0,4,&count,0x0203)<0);
    data[n]=0x55;data[n+1]=0xaa;assert(!menu_parse(data,n+2,&menu,0x0203)&&menu.n==5);
    if(argc==2) {
        FILE *f=fopen(argv[1],"rb");assert(f);n=fread(data,1,sizeof(data),f);fclose(f);
        assert(!menu_parse(data,n,&menu,0x0300));
        printf("Private menu parsed: %u items, %u bytes\n",menu.n,n);
    }
    puts("Modern and legacy menu capacity, termination, truncation and overflow checks passed");
    return 0;
}
