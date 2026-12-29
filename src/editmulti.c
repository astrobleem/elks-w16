/* Win16 multiline EDIT with optional visual word wrap. The buffer is a genuine application-local
 * handle, not a host pointer or a DOS/global allocation. Win3 transfers
 * ownership of the new handle on EM_SETHANDLE, leaving the former one to
 * the caller. Hard CR/LF belongs to the buffer; soft wraps do not. */
#include <stdlib.h>
#include <string.h>
#include "wapi.h"
#if W16_NATIVE_OVL == 4 && !defined(W16_HOST)
#define editmulti_init w16_edit_editmulti_init
#define editmulti_free w16_edit_editmulti_free
#define editmulti_paint w16_edit_editmulti_paint
#define editmulti_click w16_edit_editmulti_click
#define editmulti_message w16_edit_editmulti_message
#endif

#define EDIT_MAX 0x7ffeu
#define EM(n) (0x0400+(n))
#define EN_CHANGE 0x0300
#define ES_READONLY 0x0800ul
#define UNDO_TYPING 1
#define UNDO_BACKSPACE 2

struct multi_edit {
    struct multi_edit *next;
    struct ne_module *m;
    u16 handle, buf, len, anchor, caret, top, left, limit, wrap_width;
    char *undo_text;
    u16 undo_start,undo_inserted,undo_removed;
    u8 modified,undo_valid,undo_group,handle_exposed,edge;
};
static struct multi_edit *edits;

static int cap(struct multi_edit *e)
{
    u16 n=local_size_for(e->m,e->handle);
    e->buf=n?local_data_for(e->m,e->handle):0;
    return e->buf && n>=e->len+1u;
}
static u8 byte(struct multi_edit *e,u16 at)
{ return rd8(e->m->dgroup,e->buf+at); }
static int span(u16 s,u16 o,u16 n)
{
    return (s||o) && (u32)o+n<=0x10000ul && ((u32)s<<4)+o+n<=0x100000ul;
}
static u16 bounded_len(u16 s,u16 o,u16 max)
{
    u32 available;
    u16 i;
    if(!(s||o) || ((u32)s<<4)+o>=0x100000ul)return 0xffff;
    available=0x10000ul-o;
    if(available>0x100000ul-((u32)s<<4)-o)available=0x100000ul-((u32)s<<4)-o;
    if(available<max)max=(u16)available;
    for(i=0;i<max;i++)if(!rd8(s,o+i))return i;
    return 0xffff;
}
static u16 lo(struct multi_edit *e){return e->anchor<e->caret?e->anchor:e->caret;}
static u16 hi(struct multi_edit *e){return e->anchor>e->caret?e->anchor:e->caret;}
static u16 earlier(u16 a,u16 b){return a<b?a:b;}
static int hard_break(struct multi_edit *e,u16 p)
{ return p<e->len && (byte(e,p)==13 || byte(e,p)==10); }
static int whitespace(u8 c){return c==' ' || c==9;}
static u16 glyph_width(u8 c)
{
    GR_SIZE x,y,b;char ch=c==9?' ':(char)c;
    gdi_text_size(&ch,1,&x,&y,&b);return x>0?(u16)x:0;
}
static u16 eol(struct multi_edit *e,u16 p)
{
    u16 start=p,last=p,used=0;
    while(p<e->len && !hard_break(e,p)){
        u8 c=byte(e,p);
        if(e->wrap_width){
            u16 width=glyph_width(c);
            if(width>e->wrap_width-used){
                if(whitespace(c)){
                    do{++p;}while(p<e->len&&whitespace(byte(e,p)));
                    return p;
                }
                return p==start?p+1:last>start?last:p;
            }
            used+=width;
        }
        ++p;if(whitespace(c))last=p;
    }
    return p;
}
static u16 nextline(struct multi_edit *e,u16 p)
{
    p=eol(e,p);
    if(hard_break(e,p)){u8 c=byte(e,p++);if(c==13&&p<e->len&&byte(e,p)==10)++p;}
    return p;
}
static u16 hard_bol(struct multi_edit *e,u16 p)
{
    while(p){
        u8 c=byte(e,p-1);
        if(c==10 || (c==13 && (p>=e->len || byte(e,p)!=10)))break;
        --p;
    }
    return p;
}
static u16 bol(struct multi_edit *e,u16 point)
{
    u16 p=hard_bol(e,point);
    if(e->wrap_width)while(p<point){u16 q=eol(e,p);
        if(q<=p||q>point||q==e->len||hard_break(e,q))break;
        p=q;
    }
    return p;
}
static int softpoint(struct multi_edit *e,u16 p)
{ return e->wrap_width && p && p<e->len && !hard_break(e,p-1) && bol(e,p)==p; }
static u16 caret_bol(struct multi_edit *e)
{ return e->edge&&softpoint(e,e->caret)?bol(e,e->caret-1):bol(e,e->caret); }
static u16 prevline(struct multi_edit *e,u16 p)
{
    p=bol(e,p);
    if(p && !hard_break(e,p-1))return bol(e,p-1);
    if(p && byte(e,p-1)==10)--p;
    if(p && byte(e,p-1)==13)--p;
    return bol(e,p);
}
static u16 desired_wrap(struct wnd *w)
{ return (w->style&4u)&&!(w->style&0x80u)?(w->w>4?w->w-4:1):0; }
static int reflow(struct wnd *w,struct multi_edit *e)
{
    u16 width=desired_wrap(w);
    if(width==e->wrap_width)return 0;
    e->wrap_width=width;e->edge=0;e->top=bol(e,e->top);e->left=0;return 1;
}
static u16 visual_pixel(struct multi_edit *e,u16 p,u16 stop)
{
    u32 width=0;
    while(p<stop){width+=glyph_width(byte(e,p++));if(width>0x7fffu)return 0x7fff;}
    return (u16)width;
}
static u16 visual_at(struct multi_edit *e,u16 p,u16 end,u16 x)
{
    while(p<end){u16 n=glyph_width(byte(e,p));
        if(x<(n+1u)/2)return p;
        if(x<n)return p+1;
        x-=n;++p;
    }
    return end;
}
static u16 line_number(struct multi_edit *e,u16 point)
{
    u16 n=0,p=0,end=bol(e,point);
    while(p<end){p=nextline(e,p);++n;}
    return n;
}
static u16 line_start(struct multi_edit *e,u16 n)
{
    u16 p=0;
    while(n--){
        if(eol(e,p)==e->len)return 0xffff;
        p=nextline(e,p);
    }
    return p;
}
static void far_move(u16 ds,u16 dst,u16 ss,u16 src,u16 n)
{
    u8 buf[64];u16 k;
    if(ds==ss && dst>src && dst-src<n){
        while(n){k=n>sizeof(buf)?sizeof(buf):n;n-=k;
            fcopy_in(buf,ss,src+n,k);fcopy_out(ds,dst+n,buf,k);}
    }else{
        while(n){k=n>sizeof(buf)?sizeof(buf):n;
            fcopy_in(buf,ss,src,k);fcopy_out(ds,dst,buf,k);
            dst+=k;src+=k;n-=k;}
    }
}
static int reserve(struct multi_edit *e,u16 need)
{
    u16 h,n=local_size_for(e->m,e->handle);
    u32 want;
    if(n>=need)return 1;
    if(!n)return 0;
    want=(u32)n+64;
    if(want<need)want=need;
    if(want>EDIT_MAX+1u)want=EDIT_MAX+1u;
    h=local_resize_for(e->m,e->handle,(u16)want,0);
    if(!h)h=local_resize_for(e->m,e->handle,need,0);
    if(h){e->buf=local_data_for(e->m,h);return e->buf!=0;}
    if(e->handle_exposed)return 0;
    h=local_alloc_for(e->m,(u16)want,0);
    if(!h)h=local_alloc_for(e->m,need,0);
    if(!h)return 0;
    far_move(e->m->dgroup,h,e->m->dgroup,e->buf,e->len+1u);
    local_free_for(e->m,e->handle);
    e->handle=e->buf=h;
    return 1;
}
static int splice(struct multi_edit *e,u16 start,u16 stop,u16 s,u16 off,
                  const char *direct,u16 n)
{
    u16 dg=e->m->dgroup,temp=0,newlen;
    u32 total=(u32)e->len-(stop-start)+n;
    if(!cap(e) || total>EDIT_MAX || (total>e->limit && total>=e->len))return 0;
    newlen=(u16)total;
    /* A guest may send an overlapping string inside its own edit allocation. */
    if(n && !direct && s==dg && (u32)off+n>e->buf &&
       off<(u32)e->buf+local_size_for(e->m,e->handle)){
        temp=local_alloc_for(e->m,n,0);
        if(!temp)return 0;
        far_move(dg,temp,s,off,n);off=temp;
    }
    if(!reserve(e,newlen+1u)){if(temp)local_free_for(e->m,temp);return 0;}
    far_move(dg,e->buf+start+n,dg,e->buf+stop,e->len-stop+1u);
    if(n){if(direct)fcopy_out(dg,e->buf+start,direct,n);
          else far_move(dg,e->buf+start,s,off,n);}
    if(temp)local_free_for(e->m,temp);
    e->len=newlen;e->anchor=e->caret=start+n;e->edge=0;
    if(e->top>start)e->top=bol(e,start);
    return 1;
}
static void clear_undo(struct multi_edit *e)
{
    free(e->undo_text);e->undo_text=0;
    e->undo_valid=e->undo_group=0;
}
/* Record the inverse of one splice. Ordinary edits must still work if
 * memory is too tight for Undo. Only adjacent typing/deletes coalesce. */
static int edit_splice(struct multi_edit *e,u16 a,u16 b,u16 seg,u16 off,
                       const char *direct,u16 n,u8 group)
{
    u16 remove=b-a, combined=remove;
    char *old=0;
    int typed=e->undo_valid&&group==UNDO_TYPING&&e->undo_group==group&&
              !remove&&a==e->undo_start+e->undo_inserted;
    int back=e->undo_valid&&group==UNDO_BACKSPACE&&e->undo_group==group&&
             !n&&!e->undo_inserted&&b==e->undo_start&&
             remove<=EDIT_MAX-e->undo_removed;
    if(back)combined+=e->undo_removed;
    if(!typed&&combined){
        old=malloc(combined);
        if(old){
            fcopy_in(old,e->m->dgroup,e->buf+a,remove);
            if(back&&e->undo_removed)memcpy(old+remove,e->undo_text,e->undo_removed);
        }
    }
    if(!splice(e,a,b,seg,off,direct,n)){free(old);return 0;}
    if(typed){e->undo_inserted+=n;return 1;}
    clear_undo(e);
    if(old||!combined){
        e->undo_text=old;e->undo_start=a;e->undo_removed=combined;
        e->undo_inserted=n;e->undo_valid=1;e->undo_group=group;
    }
    return 1;
}
static int apply_undo(struct multi_edit *e)
{
    char *redo=0;
    u16 a=e->undo_start,n=e->undo_inserted,len=e->undo_removed,limit=e->limit;
    if(!e->undo_valid||a>e->len||n>e->len-a)return 0;
    if(n){
        redo=malloc(n);
        if(!redo)return 0;
        fcopy_in(redo,e->m->dgroup,e->buf+a,n);
    }
    e->limit=EDIT_MAX;
    if(!splice(e,a,a+n,0,0,e->undo_text,len)){
        e->limit=limit;free(redo);return 0;
    }
    e->limit=limit;
    free(e->undo_text);e->undo_text=redo;
    e->undo_group=0;e->undo_inserted=len;e->undo_removed=n;
    e->anchor=a;e->caret=a+len;
    return 1;
}
static int fill_text(struct multi_edit *e,u16 s,u16 o)
{
    u16 n=(s||o)?bounded_len(s,o,EDIT_MAX+1u):0,limit=e->limit;
    int ok;
    if(n==0xffff)return 0;
    e->limit=EDIT_MAX;ok=splice(e,0,e->len,s,o,0,n);e->limit=limit;
    if(!ok)return 0;
    clear_undo(e);
    e->anchor=e->caret=e->top=e->left=0;e->modified=0;
    return 1;
}
int editmulti_init(struct wnd *w,u16 s,u16 o)
{
    struct multi_edit *e=calloc(1,sizeof(*e));
    if(!e)return 0;
    e->m=task_instance_module(w->hinst);
    if(!e->m){free(e);return 0;}
    e->limit=EDIT_MAX;e->wrap_width=desired_wrap(w);
    e->handle=local_alloc_for(e->m,32,0x40);
    if(!e->handle){free(e);return 0;}
    e->buf=e->handle;
    if((s||o)&&!fill_text(e,s,o)){local_free_for(e->m,e->handle);free(e);return 0;}
    e->next=edits;edits=e;w->multiedit=e;
    return 1;
}
void editmulti_free(struct wnd *w)
{
    struct multi_edit *e=w->multiedit,**p;
    if(!e)return;
    for(p=&edits;*p && *p!=e;p=&(*p)->next);
    if(*p)*p=e->next;
    clear_undo(e);
    local_free_for(e->m,e->handle);
    free(e);w->multiedit=0;
}
static int rows(struct wnd *w){int n=(w->h-4)/font_h;return n>0?n:1;}
static int columns(struct wnd *w){int n=(w->w-4)/6;return n>0?n:1;}
static void keep_visible(struct wnd *w,struct multi_edit *e)
{
    u16 start=caret_bol(e),p=e->top,col=e->caret-start;
    int n=rows(w);
    if(start<e->top)e->top=start;
    else {
        while(n>0 && p<start){p=nextline(e,p);--n;}
        if(!n){
            p=start;n=rows(w)-1;
            while(n-- && p)p=prevline(e,p);
            e->top=p;
        }
    }
    if(e->wrap_width){e->left=0;return;}
    if(col<e->left)e->left=col;
    else if(col-e->left>=(u16)columns(w))e->left=col-columns(w)+1;
}
static void draw_from(struct wnd *w,int focused,u16 first,int one)
{
    struct multi_edit *e=w->multiedit;
    GR_COLOR black=GR_RGB(0,0,0),white=GR_RGB(255,255,255),select=GR_RGB(0,0,170);
    GR_SIZE tw,th,tb;
    char part[64];
    unsigned row,y,n,x;
    u16 p,end,at,a,b,st,max,clip,cursor_row;
    int last=0,maxrows=rows(w);
    if(!w->visible||w->w<4||w->h<4)return;
    if(!cap(e)){gdi_fill(w->frame,white,0,0,w->w,w->h);return;}
    if(reflow(w,e)){keep_visible(w,e);first=0;one=0;}
    cursor_row=caret_bol(e);
    a=lo(e);b=hi(e);p=e->top;first=bol(e,first);
    gdi_usebg(0);
    for(row=0;(int)row<maxrows && !last;++row){
        y=2+row*font_h;
        end=eol(e,p);
        if(p>=first){
            gdi_fill(w->frame,white,1,y,w->w-2,font_h);
            at=end-p>e->left?p+e->left:end;x=2;
            max=end;clip=end;
            if(focused&&p==cursor_row&&e->caret>=at&&e->caret<=end)clip=e->caret;
            if(!e->wrap_width && at==clip && focused && p==cursor_row && e->caret==at){
                gdi_fg(black);GrLine(w->frame,gdi_gc,x,y,x,y+font_h-1);
            }
            while(at<max && x<(unsigned)w->w){
                st=max;
                if(at<a && a<st)st=a;
                else if(at<b && b<st)st=b;
                if(at<clip && clip<st)st=clip;
                n=st-at;if(n>sizeof(part))n=sizeof(part);
                fcopy_in(part,e->m->dgroup,e->buf+at,(u16)n);
                {unsigned j;for(j=0;j<n;j++)if(part[j]=='\t')part[j]=' ';}
                gdi_text_size(part,n,&tw,&th,&tb);
                if(at>=a && at<b){gdi_fill(w->frame,select,x,y,tw,font_h);gdi_fg(white);}
                else gdi_fg(black);
                GrText(w->frame,gdi_gc,x,y,part,n,GR_TFASCII|GR_TFTOP);
                at+=n;x+=tw;
                if(!e->wrap_width&&at==clip&&focused&&p==cursor_row&&e->caret==at&&x<(unsigned)w->w){
                    gdi_fg(black);GrLine(w->frame,gdi_gc,x,y,x,y+font_h-1);
                }
            }
            if(e->wrap_width&&focused&&p==cursor_row){
                unsigned cx=2u+visual_pixel(e,p,earlier(e->caret,end));
                if(cx>(unsigned)w->w-2u)cx=w->w-2;
                gdi_fg(black);GrLine(w->frame,gdi_gc,cx,y,cx,y+font_h-1);
            }
            if(one)return;
        }
        last=end==e->len;p=nextline(e,p);
    }
    if(last && first<=p && 2+row*font_h<(unsigned)w->h)
        gdi_fill(w->frame,white,1,2+row*font_h,w->w-2,w->h-2-row*font_h);
}
void editmulti_paint(struct wnd *w,int focused)
{
    gdi_fill(w->frame,GR_RGB(255,255,255),0,0,w->w,w->h);
    if(w->style&WS_BORDER){gdi_fg(GR_RGB(0,0,0));GrRect(w->frame,gdi_gc,0,0,w->w,w->h);}
    draw_from(w,focused,0,0);
}
static void repaint(struct wnd *w,struct multi_edit *e,u16 change,u16 top,u16 left,int one)
{
    if(e->wrap_width){change=hard_bol(e,change);one=0;}
    keep_visible(w,e);
    if(top!=e->top||left!=e->left){change=0;one=0;}
    draw_from(w,user_window_focused(w->hwnd),change,one);
}
void editmulti_click(struct wnd *w,int x,int y)
{
    struct multi_edit *e=w->multiedit;
    u16 p=e->top,end,change=lo(e);
    if(!cap(e))return;
    if(reflow(w,e)){keep_visible(w,e);p=e->top;}
    while(y>=font_h+2 && eol(e,p)<e->len){p=nextline(e,p);y-=font_h;}
    end=eol(e,p);e->edge=0;
    if(e->wrap_width){p=visual_at(e,p,end,x>2?x-2:0);e->edge=(p==end&&softpoint(e,p));}
    else p+=earlier(end-p,e->left+(x>2?(x-2)/6:0));
    e->undo_group=0;e->anchor=e->caret=p;
    repaint(w,e,earlier(change,p),e->top,e->left,0);
}
static void notify_change(struct wnd *w)
{
    struct wnd *owner=win_get(w->parent);
    if(owner)win_send(owner,WM_COMMAND,w->id,((u32)EN_CHANGE<<16)|w->hwnd);
}
u32 editmulti_message(struct wnd *w,u16 msg,u16 wp,u32 lp)
{
    struct multi_edit *e=w->multiedit,*q;
    u16 n=0,s=(u16)(lp>>16),o=(u16)lp,a,b,p,top=e->top,left=e->left,change=lo(e);
    char bytes[2];
    int one=0,clipboard_changed=0;u8 group=0;
    if(msg==EM(12)){
        /* The previous buffer becomes the caller's responsibility. */
        n=local_size_for(e->m,wp);
        if(!n || !(wp>=e->m->local_start))return 0;
        for(q=edits;q;q=q->next)if(q!=e && q->m==e->m && q->handle==wp)return 0;
        a=local_data_for(e->m,wp);if(!a)return 0;
        p=bounded_len(e->m->dgroup,a,n);
        if(p==0xffff||p>EDIT_MAX)return 0;
        if(wp!=e->handle&&!e->handle_exposed)local_free_for(e->m,e->handle);
        clear_undo(e);
        e->handle=wp;e->buf=a;e->handle_exposed=1;e->len=p;e->anchor=e->caret=e->top=e->left=e->modified=e->edge=0;
        editmulti_paint(w,user_window_focused(w->hwnd));return 1;
    }
    if(!cap(e))return 0;
    if(reflow(w,e))keep_visible(w,e);
    switch(msg){
    case 0x000c: /* WM_SETTEXT */
        if(!fill_text(e,s,o))return 0;
        editmulti_paint(w,user_window_focused(w->hwnd));return 1;
    case 0x000d: /* WM_GETTEXT */
        if(!wp)return 0;
        n=earlier(e->len,wp-1);
        if(!span(s,o,n+1))return 0;
        far_move(s,o,e->m->dgroup,e->buf,n);wr8(s,o+n,0);return n;
    case 0x000e: return e->len;
    case EM(0): return lo(e)|((u32)hi(e)<<16);
    case EM(1):
        e->undo_group=0;
        if(o==0xffff)o=s=e->caret;
        e->anchor=earlier(o,e->len);e->caret=earlier(s,e->len);e->edge=0;
        repaint(w,e,earlier(change,lo(e)),top,left,0);return 0;
    case EM(6): {
        long h=(long)e->left+(i16)s;
        int v=(i16)o;
        if(h<0)h=0;
        if(h>EDIT_MAX)h=EDIT_MAX;
        e->left=e->wrap_width?0:(u16)h;
        while(v>0 && eol(e,e->top)<e->len){e->top=nextline(e,e->top);--v;}
        while(v<0 && e->top){e->top=prevline(e,e->top);++v;}
        editmulti_paint(w,user_window_focused(w->hwnd));return 0;
    }
    case EM(8): return e->modified;
    case EM(9): e->modified=wp!=0;return 0;
    case EM(10): return line_number(e,e->len)+1u;
    case EM(11): return wp==0xffff?caret_bol(e):line_start(e,wp);
    case EM(13): e->handle_exposed=1;return e->handle;
    case EM(17):
        p=wp==0xffff?caret_bol(e):bol(e,earlier(wp,e->len));return eol(e,p)-p;
    case EM(18):
        n=(s||o)?bounded_len(s,o,e->limit+1u):0;
        if(n==0xffff||!splice(e,lo(e),hi(e),s,o,0,n))return 0;
        clear_undo(e);break;
    case EM(20):
        p=line_start(e,wp);
        if(p==0xffff||!span(s,o,2))return 0;
        n=earlier(rd16(s,o),eol(e,p)-p);
        if(!span(s,o,n))return 0;
        far_move(s,o,e->m->dgroup,e->buf+p,n);return n;
    case EM(21): e->limit=wp?earlier(wp,EDIT_MAX):EDIT_MAX;return 0;
    case EM(22): return e->undo_valid;
    case EM(29): clear_undo(e);return 0;
    case EM(23): /* EM_UNDO */
    case 0x0304: /* WM_UNDO */
        if(w->style&ES_READONLY)return 0;
        change=e->undo_start;if(!apply_undo(e))return 0;
        break;
    case EM(25): return line_number(e,wp==0xffff?(e->anchor==e->caret?caret_bol(e):lo(e)):earlier(wp,e->len));
    case EM(30): return line_number(e,e->top);
    case 0x0301: /* WM_COPY */
        a=lo(e);b=hi(e);
        if(b>a&&clipboard_copy_text(w->hwnd,e->m->dgroup,e->buf+a,b-a))clipboard_notify_text();
        return 0;
    case 0x0300: /* WM_CUT */
    case 0x0303: /* WM_CLEAR */
        a=lo(e);b=hi(e);
        if((w->style&ES_READONLY)||a==b)return 0;
        if(msg==0x0300){
            if(!clipboard_copy_text(w->hwnd,e->m->dgroup,e->buf+a,b-a))return 0;
            clipboard_changed=1;
        }
        if(!edit_splice(e,a,b,0,0,0,0,0)){
            if(clipboard_changed)clipboard_notify_text();
            return 0;
        }
        break;
    case 0x0302: { /* WM_PASTE */
        u16 h,cap_bytes;
        int ok;
        if(w->style&ES_READONLY)return 0;
        h=clipboard_lock_text(&s,&cap_bytes);
        if(!h)return 0;
        n=bounded_len(s,0,cap_bytes);
        ok=n!=0xffff && edit_splice(e,lo(e),hi(e),s,0,0,n,0);
        global_unlock(h);
        if(!ok)return 0;
        break;
    }
    case WM_KEYDOWN: {
        u8 edge=e->edge;
        p=e->caret;a=lo(e);b=hi(e);
        if(wp==0x24){p=caret_bol(e);edge=0;} /* Home */
        else if(wp==0x23){p=eol(e,caret_bol(e));edge=softpoint(e,p);} /* End */
        else if(wp==0x25 && p){
            if(!edge&&softpoint(e,p))edge=1;
            else {--p;if(p&&byte(e,p)==10&&byte(e,p-1)==13)--p;edge=0;}
        }else if(wp==0x27 && p<e->len){
            if(edge&&softpoint(e,p))edge=0;
            else {if(byte(e,p++)==13&&p<e->len&&byte(e,p)==10)++p;edge=softpoint(e,p);}
        }else if(wp==0x26||wp==0x28){
            u16 start=caret_bol(e),col=p-start,end=eol(e,start);
            if(e->wrap_width){
                col=visual_pixel(e,start,earlier(p,end));
                if((wp==0x26&&!start)||(wp==0x28&&end==e->len))return 0;
                start=wp==0x26?prevline(e,start):nextline(e,start);end=eol(e,start);
                p=visual_at(e,start,end,col);edge=(p==end&&softpoint(e,p));
            }else{
                start=wp==0x26?prevline(e,start):nextline(e,start);
                p=start+earlier(col,eol(e,start)-start);edge=0;
            }
        }else if(wp==0x2e && !(w->style&ES_READONLY)){ /* Delete */
            if(a==b && b<e->len){
                u8 c=byte(e,b++);
                one=c!=13&&c!=10;
                if(c==13&&b<e->len&&byte(e,b)==10)++b;
            }
            if(a==b||!edit_splice(e,a,b,0,0,0,0,0))return 0;
            break;
        }else return 0;
        e->undo_group=0;e->caret=p;e->edge=edge;if(!(user_key_mods()&MWKMOD_SHIFT))e->anchor=p;
        repaint(w,e,earlier(change,lo(e)),top,left,0);return 0;}
    case WM_CHAR:
        if(w->style&ES_READONLY)return 0;
        a=lo(e);b=hi(e);
        if(wp==8){
            if(a==b && a){
                u8 c=byte(e,--a);group=UNDO_BACKSPACE;
                one=c!=13&&c!=10;
                if(a&&c==10&&byte(e,a-1)==13)--a;
            }
            if(a==b)return 0;
            change=a;
        }else if(wp==13){bytes[0]=13;bytes[1]=10;n=2;}
        else if((wp>=32&&wp<=255)||wp==9){bytes[0]=(char)wp;n=1;one=a==b;if(one)group=UNDO_TYPING;}
        else return 0;
        if(!edit_splice(e,a,b,0,0,bytes,n,group))return 0;
        break;
    default: return 0;
    }
    e->modified=1;
    repaint(w,e,change,top,left,one);
    notify_change(w);
    if(clipboard_changed)clipboard_notify_text();
    return 1;
}
