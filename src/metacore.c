/* Shared bounded parsing and drawing used by PlayMetaFile and enumeration. */
#include "metafile-int.h"
u32 g_CreatePen(u16,u16),g_CreateBrushIndirect(u16,u16),g_SelectObject(u16,u16),g_DeleteObject(u16,u16);
u32 g_SetBkColor(u16,u16),g_SetBkMode(u16,u16),g_SetROP2(u16,u16),g_SetTextColor(u16,u16);
u32 g_MoveTo(u16,u16),g_LineTo(u16,u16),g_Rectangle(u16,u16),g_Ellipse(u16,u16);
static u16 first_free(u8 *slots,u16 n){u16 i;for(i=0;i<n;i++)if(!slots[i])break;return i;}
static u16 stock_type(u16 k){if(!(k&0x8000u))return 0;k&=0x7fffu;return k<=5?BRUSH:k<=8?PEN:0;}
static int validate(u16 s,u16 lim,u16 n,u16 maxrec,u16 *creates)
{
    u8 slots[NM]={0};u16 p=18,fn,i,t,words,records=0,selpen=0xffff,selbrush=0xffff;
    *creates=0;
    while(p<lim){
        u32 size;if(++records>256||(u32)p+6>lim)return 0;
        size=rd32(s,p);fn=rd16(s,p+4);
        if(size<3||size>maxrec||size>(lim-p)/2u)return 0;
        words=(u16)size;
        if(fn==EOFREC)return words==3&&(u32)p+6==lim;
        switch(fn){
        case CREATEPEN:
            if(words!=8||(rd16(s,p+6)!=0&&rd16(s,p+6)!=5)||rd16(s,p+8)>1||rd16(s,p+10))return 0;
            t=PEN;goto add;
        case CREATEBRUSH:
            if(words!=7||rd16(s,p+6)>1||rd16(s,p+12))return 0;
            t=BRUSH;
        add:i=first_free(slots,n);if(i==n||++*creates>NM)return 0;slots[i]=t;break;
        case SELECTOBJ:
            if(words!=4)return 0;
            i=rd16(s,p+6);t=stock_type(i);
            if(!t){if(i>=n||!(t=slots[i]))return 0;}
            if(t==PEN)selpen=i;else selbrush=i;break;
        case DELETEOBJ:
            if(words!=4)return 0;
            i=rd16(s,p+6);
            if(i>=n||!slots[i]||i==selpen||i==selbrush)return 0;
            slots[i]=0;break;
        case SETBKCOLOR:case SETTEXTCOLOR:case MOVETO:case LINETO:if(words!=5)return 0;break;
        case SETBKMODE:if(words!=4||rd16(s,p+6)<1||rd16(s,p+6)>2)return 0;break;
        case SETROP2:if(words!=4||rd16(s,p+6)<1||rd16(s,p+6)>16)return 0;break;
        case RECTANGLE:case ELLIPSE:
            if(words!=7||(i16)rd16(s,p+6)<=(i16)rd16(s,p+10)||(i16)rd16(s,p+8)<=(i16)rd16(s,p+12))return 0;
            break;
        default:return 0;
        }
        p+=words*2u;
    }
    return 0;
}
u16 mf_select(u16 a,u16 dc,u16 h){wr16(a,0,h);wr16(a,2,dc);return g_SelectObject(a,0);}
u16 mf_create_object(u16 a,u16 s,u16 p,u16 fn)
{
    if(fn==CREATEPEN){wr16(a,6,rd16(s,p+6));wr16(a,4,rd16(s,p+8));wr32(a,0,rd32(s,p+12));return g_CreatePen(a,0);}
    wr16(a,0,16);wr16(a,2,a);wr16(a,16,rd16(s,p+6));wr32(a,18,rd32(s,p+8));wr16(a,22,0);
    return g_CreateBrushIndirect(a,0);
}

int mf_open(u16 h,struct mf_stream *m)
{
    u32 bytes,ptr,total,max;
    if(!(bytes=global_size(h))||bytes<24||bytes>0xfff0UL||
       !global_pointer(h,&ptr)||!ptr)return 0;
    m->s=(u16)(ptr>>16);
    if((u16)ptr||!m->s||rd16(m->s,0)!=1||rd16(m->s,2)!=9||
       (rd16(m->s,4)!=0x100&&rd16(m->s,4)!=0x300)||rd16(m->s,16))goto fail;
    total=rd32(m->s,6);m->n=rd16(m->s,10);max=rd32(m->s,12);
    if(total<12||total>bytes/2||m->n>NM||max<3||max>total)goto fail;
    m->lim=(u16)(total*2);m->maxrec=(u16)max;
    if(validate(m->s,m->lim,m->n,m->maxrec,&m->creates))return 1;
fail:
    global_unlock(h);return 0;
}
int mf_draw(u16 a,u16 s,u16 p,u16 dc,u16 fn,u16 words)
{
    u16 j;
    for(j=0;j<words-3;j++)wr16(a,j*2,rd16(s,p+6+j*2));
    wr16(a,j*2,dc);
    switch(fn){
    case SETBKCOLOR:g_SetBkColor(a,0);break;
    case SETTEXTCOLOR:g_SetTextColor(a,0);break;
    case SETBKMODE:g_SetBkMode(a,0);break;
    case SETROP2:g_SetROP2(a,0);break;
    case MOVETO:g_MoveTo(a,0);break;
    case LINETO:return !!g_LineTo(a,0);
    case RECTANGLE:return !!g_Rectangle(a,0);
    case ELLIPSE:return !!g_Ellipse(a,0);
    default:return 0;
    }
    return 1;
}
