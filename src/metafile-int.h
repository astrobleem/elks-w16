/* Native bounded memory WMF helpers (ordinary GDI subset). */
#ifndef W16_METAFILE_INT
#define W16_METAFILE_INT
#include "wapi.h"
#define NM 12
#define PEN 1
#define BRUSH 2
#define EOFREC 0x0000
#define SETBKCOLOR 0x0201
#define SETBKMODE 0x0102
#define SETROP2 0x0104
#define SETTEXTCOLOR 0x0209
#define MOVETO 0x0214
#define LINETO 0x0213
#define RECTANGLE 0x041b
#define ELLIPSE 0x0418
#define CREATEPEN 0x02fa
#define CREATEBRUSH 0x02fc
#define SELECTOBJ 0x012d
#define DELETEOBJ 0x01f0
struct mf_stream {u16 s,lim,n,maxrec,creates;};
int mf_open(u16 h,struct mf_stream *);
u16 mf_select(u16 a,u16 dc,u16 h);
u16 mf_create_object(u16 a,u16 s,u16 p,u16 fn);
int mf_draw(u16 a,u16 s,u16 p,u16 dc,u16 fn,u16 words);
#endif
