/* Win16 dialog labels: hard line breaks, tab stops and bounded word wrap. */
#include "wapi.h"
#include <string.h>

static int label_spans(GR_WINDOW_ID wid,const char *s,int n,int tabs,int x,int y,int draw)
{
    int i=0,col=0;
    GR_SIZE width,height,base;
    while(i<n){
        int start=i;
        while(i<n&&s[i]!='\t')i++;
        if(i>start){
            gdi_text_size(s+start,i-start,&width,&height,&base);
            if(draw)GrText(wid,gdi_gc,x+col,y,s+start,i-start,GR_TFASCII|GR_TFTOP);
            col+=width;
        }
        if(i<n){col=(col/tabs+1)*tabs;i++;}
    }
    return col;
}

void gdi_static_text(struct wnd *w,const char *text,int n,int kind)
{
    int start=0,end,stop,i,fit,row=0,x,width,tabs;
    GR_SIZE tw,th,tb;
    gdi_text_size("        ",8,&tw,&th,&tb);
    tabs=tw>0?tw:1;
    while(start<n&&(!row||(row+1)*font_h<=w->h+font_h/2)){
        /* Resolve explicit line endings before performing any soft wraps. */
        for(end=start;end<n&&text[end]!='\r'&&text[end]!='\n';end++);
        if(end==start)row++;
        while(start<end&&(!row||(row+1)*font_h<=w->h+font_h/2)){
            stop=end;
            width=label_spans(w->frame,text+start,stop-start,tabs,0,0,0);
            if(kind<=2&&width>w->w){
                int first=end;
                fit=start;
                for(i=start+1;i<end;i++)if(text[i]==' '){
                    if(first==end)first=i;
                    if(label_spans(w->frame,text+start,i-start,tabs,0,0,0)>w->w)break;
                    fit=i;
                }
                stop=fit>start?fit:first;
                width=label_spans(w->frame,text+start,stop-start,tabs,0,0,0);
            }
            x=kind==1?(w->w-width)/2:kind==2?w->w-width:0;
            label_spans(w->frame,text+start,stop-start,tabs,x<0?0:x,row*font_h,1);
            row++;start=stop;
            while(start<end&&text[start]==' ')start++;
        }
        if(end<n&&text[end]=='\r'&&end+1<n&&text[end+1]=='\n')end++;
        start=end+1;
        if(kind>2)break;
    }
}

/* The Win16 list-box default tab grid is eight average character cells. */
void gdi_list_text(struct wnd *w,const char *text,int y)
{
    int n=strlen(text);
    if(w->style&0x80UL) {
        GR_SIZE width,height,base;
        gdi_text_size("00000000",8,&width,&height,&base);
        label_spans(w->frame,text,n,width>0?width:1,2,y,1);
    } else GrText(w->frame,gdi_gc,2,y,text,n,GR_TFASCII|GR_TFTOP);
}
