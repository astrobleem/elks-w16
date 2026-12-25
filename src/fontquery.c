/* Query the actually available System face and measured native character widths. */
#include "wapi.h"
#if W16_NATIVE_OVL >= 2 && !defined(W16_HOST)
#define g_GetTextFace w16_overlay_g_GetTextFace
#define g_GetCharWidth w16_overlay_g_GetCharWidth
#endif
static int span(u16 s,u16 o,u16 n)
{return (s||o)&&(u32)o+n<=65536UL&&((u32)s<<4)+o+n<=0x100000UL;}
u16 gdi_char_width(u8 c)
{
    char ch=(char)c;GR_SIZE w,h,b;gdi_text_size(&ch,1,&w,&h,&b);return w;
}
u32 g_GetTextFace(u16 ss,u16 ap)
{
    static const char face[]="System";u16 o=AW(0),s=AW(2),n; i16 count=(i16)AW(4);
    if(ap>0xfff8u||(!dc_get(AW(6))&&!bitmap_rop2(AW(6),0)))return 0;
    if(!s&&!o)return sizeof(face);
    if(count<=0)return 0;
    n=(u16)count<sizeof(face)?(u16)count:sizeof(face);
    if(!span(s,o,n))return 0;
    if(n>1)fcopy_out(s,o,face,n-1);
    wr8(s,o+n-1,0);return n;
}
u32 g_GetCharWidth(u16 ss,u16 ap)
{
    u16 o=AW(0),s=AW(2),last=AW(4),first=AW(6),i,h=AW(8);
    if(ap>0xfff6u||(!dc_get(h)&&!bitmap_rop2(h,0))||first>last||last>255||!span(s,o,(last-first+1u)*2u))return 0;
    for(i=first;i<=last;i++)wr16(s,o+(i-first)*2u,gdi_char_width((u8)i));
    return 1;
}
