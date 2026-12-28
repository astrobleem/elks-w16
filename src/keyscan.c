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


/* KEYBOARD.4 ToAscii, standard US ANSI keyboard. The caller supplies its
 * own key state, so this is independent of the live GUI event queue.
 * No dead-key layout, AltGr or Alt-numeric input is invented. */
u32 k_ToAscii(u16 ss,u16 ap)
{
    static const char shifted_digits[]=")!@#$%^&*(";
    static const u8 oem_keys[]={0xc0,0xbd,0xbb,0xdb,0xdd,0xdc,0xba,0xde,0xbc,0xbe,0xbf};
    static const char normal[]="`-=[]\\;',./",shifted[]="~_+{}|:\"<>?";
    u16 vk,scan,ks,ko,cs,co,i,ch=0;
    int shift,ctrl,alt,caps;
    if(ap>0xfff2u)return 0;
    co=AW(2);cs=AW(4);ko=AW(6);ks=AW(8);scan=AW(10);vk=AW(12);
    if(scan&0x8000u||vk>255||!(ks||ko)||!(cs||co)||
       (u32)ko+256>0x10000UL||((u32)ks<<4)+ko+256>0x100000UL||
       (u32)co+4>0x10000UL||((u32)cs<<4)+co+4>0x100000UL)return 0;
    shift=!!(rd8(ks,ko+0x10)&0x80);ctrl=!!(rd8(ks,ko+0x11)&0x80);
    alt=!!(rd8(ks,ko+0x12)&0x80);caps=!!(rd8(ks,ko+0x14)&1);
    if((ctrl&&alt)||(alt&&vk>=0x60&&vk<=0x69))return 0;
    if(vk>='A'&&vk<='Z')ch=ctrl?vk-'A'+1:((shift^caps)?vk:vk+32);
    else if(ctrl) {
        switch(vk){
        case 3:ch=3;break;case 8:ch=127;break;case 13:ch=10;break;case 0x1b:ch=27;break;case 0x20:ch=0;break;
        case 0xdb:ch=27;break;case 0xdc:ch=28;break;case 0xdd:ch=29;break;
        case '6':if(!shift)return 0;ch=30;break;
        case 0xbd:if(!shift)return 0;ch=31;break;
        case '2':if(!shift)return 0;ch=0;break;
        default:return 0;
        }
    } else if(vk>='0'&&vk<='9')ch=shift?(u8)shifted_digits[vk-'0']:vk;
    else if(vk>=0x60&&vk<=0x69)ch='0'+vk-0x60;
    else if(vk>=0x6a&&vk<=0x6f&&vk!=0x6c)ch=(u8)"*+,-./"[vk-0x6a];
    else if(vk==3||vk==8||vk==9||vk==13||vk==27||vk==32)ch=vk;
    else {
        for(i=0;i<sizeof(oem_keys)&&oem_keys[i]!=vk;i++);
        if(i==sizeof(oem_keys))return 0;
        ch=(u8)(shift?shifted[i]:normal[i]);
    }
    wr16(cs,co,ch);
    return 1;
}
