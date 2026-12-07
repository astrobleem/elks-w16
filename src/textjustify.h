#ifndef W16_TEXTJUSTIFY_H
#define W16_TEXTJUSTIFY_H
/* Win16 GDI distributes space adjustments with a centered integer carry.
 * GetTextExtent uses a copy; consecutive draws advance the carry. */
struct text_justify { i16 extra,rem;u16 error,count; };
int text_justify_set(struct text_justify *,i16,i16);
int text_justify_step(struct text_justify *);
long text_justify_delta(const struct text_justify *,const char *,int);
#endif
