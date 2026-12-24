/* Standard US ANSI main keyboard, no invented Alt-numeric sequence. */
#include "w16.h"
u16 keyscan_us(u8 c)
{
    static const char unshift[]="`-=[]\\;',./";
    static const char shifted[]="~_+{}|:\"<>?";
    static const char digits[]=")!@#$%^&*(";
    static const u8 keys[]={0xc0,0xbd,0xbb,0xdb,0xdd,0xdc,0xba,0xde,0xbc,0xbe,0xbf};
    u16 i;
    if(c>='a'&&c<='z')return c-'a'+'A';
    if(c>='A'&&c<='Z')return 0x100u|c;
    if(c>='0'&&c<='9')return c;
    if(c==8||c==9||c==13||c==27||c==32)return c;
    for(i=0;i<10;i++)if(c==(u8)digits[i])return 0x100u|('0'+i);
    for(i=0;i<sizeof(keys);i++){
        if(c==(u8)unshift[i])return keys[i];
        if(c==(u8)shifted[i])return 0x100u|keys[i];
    }
    if(c>=1&&c<=26)return 0x200u|('A'+c-1);
    if(c==0)return 0x220u;
    if(c==28)return 0x2dcu;
    if(c==29)return 0x2ddu;
    if(c==30)return 0x336u;
    if(c==31)return 0x3bdu;
    if(c==127)return 0x208u;
    return 0xffffu;
}
u32 k_VkKeyScan(u16 ss,u16 ap){return keyscan_us((u8)AW(0));}
