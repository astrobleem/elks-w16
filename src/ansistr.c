/* Single-byte Western ANSI strings, as used by the English Win3.0 guest.
 * Never advance into the next 64 KB offset range or wrap the physical address. */
#include <string.h>
#include "w16.h"
#if W16_NATIVE_OVL == 4 && !defined(W16_HOST)
#define u_IsTwoByteCharPrefix w16_doc_u_IsTwoByteCharPrefix
#define u_AnsiNext w16_doc_u_AnsiNext
#define u_AnsiPrev w16_doc_u_AnsiPrev
#define u_IsCharAlpha w16_doc_u_IsCharAlpha
#define u_IsCharAlphaNumeric w16_doc_u_IsCharAlphaNumeric
#define u_AnsiLower w16_doc_u_AnsiLower
#define u_AnsiUpper w16_doc_u_AnsiUpper
#define u_AnsiUpperBuff w16_doc_u_AnsiUpperBuff
#define u_AnsiLowerBuff w16_doc_u_AnsiLowerBuff
#define k_AnsiToOem w16_doc_k_AnsiToOem
#define k_OemToAnsi w16_doc_k_OemToAnsi
#endif
static int readable(u16 s,u16 o)
{ return (s || o) && ((u32)s<<4)+o<=0xfffffUL; }
static u8 lower(u8 c)
{
    if((c>='A'&&c<='Z') || (c>=0xc0&&c<=0xde&&c!=0xd7)) return c+32;
    if(c==0x8a || c==0x8c || c==0x8e) return c+16;
    return c==0x9f?0xff:c;
}
static u32 compare(u16 ss,u16 ap,int fold)
{
    u16 a,as,b,bs;u8 x,y;
    if(ap>0xfff8u) return 0;
    a=AW(4);as=AW(6);b=AW(0);bs=AW(2);
    while(readable(as,a) && readable(bs,b)){
        x=rd8(as,a);y=rd8(bs,b);if(fold){x=lower(x);y=lower(y);}
        if(x!=y) return x<y?0xffffu:1;
        if(!x || a==0xffffu || b==0xffffu) break;
        a++;b++;
    }
    return 0;
}
u32 u_lstrcmpi(u16 ss,u16 ap){return compare(ss,ap,1);}
u32 u_lstrcmp(u16 ss,u16 ap){return compare(ss,ap,0);}
/* The runtime exposes a fixed Western single-byte ANSI code page, so no
 * octet can start a double-byte character. This is not a DBCS locale. */
u32 u_IsTwoByteCharPrefix(u16 ss,u16 ap)
{
    (void)ss; (void)ap;
    return 0;
}

u32 u_AnsiNext(u16 ss,u16 ap)
{
    u16 s,o;
    if(ap>0xfffcu) return 0;
    s=AW(2);o=AW(0);
    if(readable(s,o) && o<0xffffu && readable(s,o+1) && rd8(s,o)) ++o;
    return ((u32)s<<16)|o;
}
u32 u_AnsiPrev(u16 ss,u16 ap)
{
    u16 s,o,base,bs;
    if(ap>0xfff8u) return 0;
    s=AW(2);o=AW(0);base=AW(4);bs=AW(6);
    if(readable(s,o) && readable(bs,base) && o && ((u32)s<<4)+o>((u32)bs<<4)+base) --o;
    return ((u32)s<<16)|o;
}

/* Win3.0's built-in English ANSI rules precede the later CP1252 case
 * additions: the alphabet is ASCII plus Latin-1, excluding multiply/divide. */
static int alpha30(u8 c)
{ return (c>='A'&&c<='Z') || (c>='a'&&c<='z') || (c>=0xc0&&c!=0xd7&&c!=0xf7); }
static u8 case30(u8 c,int upper)
{
 if(upper) {
  if((c>='a'&&c<='z') || (c>=0xe0&&c<=0xfe&&c!=0xf7))return c-32;
 } else if((c>='A'&&c<='Z') || (c>=0xc0&&c<=0xde&&c!=0xd7))return c+32;
 return c;
}
u32 u_IsCharAlpha(u16 ss,u16 ap)
{ return ap<=0xfffeu && alpha30((u8)AW(0)); }
u32 u_IsCharAlphaNumeric(u16 ss,u16 ap)
{
 u8 c;if(ap>0xfffeu)return 0;c=(u8)AW(0);
 return alpha30(c) || (c>='0'&&c<='9');
}
static u32 case_string30(u16 ss,u16 ap,int upper)
{
 u16 seg,off,end;u32 value;
 if(ap>0xfffcu)return 0;
 value=AL(0);off=(u16)value;seg=(u16)(value>>16);
 if(!seg)return (value&0xff00UL)|case30((u8)off,upper);
 end=off;
 for(;;) {
  if(!readable(seg,end))return 0;
  if(!rd8(seg,end))break;
  if(end==0xffffu)return 0;
  end++;
 }
 while(off!=end){wr8(seg,off,case30(rd8(seg,off),upper));off++;}
 return value;
}
u32 u_AnsiLower(u16 ss,u16 ap){return case_string30(ss,ap,0);}
u32 u_AnsiUpper(u16 ss,u16 ap){return case_string30(ss,ap,1);}
static u32 case_buffer30(u16 ss,u16 ap,int upper)
{
 u16 off,seg;u32 n,i;
 if(ap>0xfffau)return 0;
 n=AW(0);off=AW(2);seg=AW(4);
 /* The original 16-bit LOOP processes a whole segment when count is zero.
  * Preserve that case only when the full span does not wrap either address. */
 if(!n)n=65536UL;
 if(!readable(seg,off) || (u32)off+n>65536UL || ((u32)seg<<4)+off+n>0x100000UL)return 0;
 for(i=0;i<n;i++)wr8(seg,(u16)(off+i),case30(rd8(seg,(u16)(off+i)),upper));
 return (u16)n;
}
u32 u_AnsiUpperBuff(u16 ss,u16 ap){return case_buffer30(ss,ap,1);}
u32 u_AnsiLowerBuff(u16 ss,u16 ap){return case_buffer30(ss,ap,0);}

/* Fixed Western ANSI (1252) / US OEM (437), matching this runtime's
 * single-byte English task model. Unrepresentable characters become '?'.
 * Validate both far spans before writing; exact in-place conversion is safe. */
static const u8 W16_RO_FAR ansi_oem[256]={
 0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f,
 0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x19,0x1a,0x1b,0x1c,0x1d,0x1e,0x1f,
 0x20,0x21,0x22,0x23,0x24,0x25,0x26,0x27,0x28,0x29,0x2a,0x2b,0x2c,0x2d,0x2e,0x2f,
 0x30,0x31,0x32,0x33,0x34,0x35,0x36,0x37,0x38,0x39,0x3a,0x3b,0x3c,0x3d,0x3e,0x3f,
 0x40,0x41,0x42,0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4a,0x4b,0x4c,0x4d,0x4e,0x4f,
 0x50,0x51,0x52,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x5b,0x5c,0x5d,0x5e,0x5f,
 0x60,0x61,0x62,0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6a,0x6b,0x6c,0x6d,0x6e,0x6f,
 0x70,0x71,0x72,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x7b,0x7c,0x7d,0x7e,0x7f,
 0x3f,0x3f,0x3f,0x9f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,
 0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,
 0xff,0xad,0x9b,0x9c,0x3f,0x9d,0x3f,0x3f,0x3f,0x3f,0xa6,0xae,0xaa,0x3f,0x3f,0x3f,
 0xf8,0xf1,0xfd,0x3f,0x3f,0xe6,0x3f,0xfa,0x3f,0x3f,0xa7,0xaf,0xac,0xab,0x3f,0xa8,
 0x3f,0x3f,0x3f,0x3f,0x8e,0x8f,0x92,0x80,0x3f,0x90,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,
 0x3f,0xa5,0x3f,0x3f,0x3f,0x3f,0x99,0x3f,0x3f,0x3f,0x3f,0x3f,0x9a,0x3f,0x3f,0xe1,
 0x85,0xa0,0x83,0x3f,0x84,0x86,0x91,0x87,0x8a,0x82,0x88,0x89,0x8d,0xa1,0x8c,0x8b,
 0x3f,0xa4,0x95,0xa2,0x93,0x3f,0x94,0xf6,0x3f,0x97,0xa3,0x96,0x81,0x3f,0x3f,0x98,
};
static const u8 W16_RO_FAR oem_ansi[256]={
 0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f,
 0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x19,0x1a,0x1b,0x1c,0x1d,0x1e,0x1f,
 0x20,0x21,0x22,0x23,0x24,0x25,0x26,0x27,0x28,0x29,0x2a,0x2b,0x2c,0x2d,0x2e,0x2f,
 0x30,0x31,0x32,0x33,0x34,0x35,0x36,0x37,0x38,0x39,0x3a,0x3b,0x3c,0x3d,0x3e,0x3f,
 0x40,0x41,0x42,0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4a,0x4b,0x4c,0x4d,0x4e,0x4f,
 0x50,0x51,0x52,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x5b,0x5c,0x5d,0x5e,0x5f,
 0x60,0x61,0x62,0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6a,0x6b,0x6c,0x6d,0x6e,0x6f,
 0x70,0x71,0x72,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x7b,0x7c,0x7d,0x7e,0x7f,
 0xc7,0xfc,0xe9,0xe2,0xe4,0xe0,0xe5,0xe7,0xea,0xeb,0xe8,0xef,0xee,0xec,0xc4,0xc5,
 0xc9,0xe6,0xc6,0xf4,0xf6,0xf2,0xfb,0xf9,0xff,0xd6,0xdc,0xa2,0xa3,0xa5,0x3f,0x83,
 0xe1,0xed,0xf3,0xfa,0xf1,0xd1,0xaa,0xba,0xbf,0x3f,0xac,0xbd,0xbc,0xa1,0xab,0xbb,
 0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,
 0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,
 0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,
 0x3f,0xdf,0x3f,0x3f,0x3f,0x3f,0xb5,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,0x3f,
 0x3f,0xb1,0x3f,0x3f,0x3f,0x3f,0xf7,0x3f,0xb0,0x3f,0xb7,0x3f,0x3f,0xb2,0x3f,0xa0,
};
static u32 codepage_string(u16 ss,u16 ap,const u8 W16_RO_FAR *map)
{
 u16 a,b,as,bs,firsta,firstb;u8 c;
 if(ap>0xfff8u)return 0;
 a=firsta=AW(4);as=AW(6);b=firstb=AW(0);bs=AW(2);
 for(;;){
  if(!readable(as,a)||!readable(bs,b))return 0;
  c=rd8(as,a);if(!c)break;
  if(a==0xffffu||b==0xffffu)return 0;
  a++;b++;
 }
 /* A partial overlap could overwrite the unread terminator. Exact physical
  * aliases are safe; reject other overlapping spans before any write. */
 {u32 pa=((u32)as<<4)+firsta,pb=((u32)bs<<4)+firstb,n=(u32)a-firsta+1;
  if(pa!=pb&&pa<pb+n&&pb<pa+n)return 0;
 }
 a=firsta;b=firstb;
 for(;;){c=rd8(as,a);wr8(bs,b,map[c]);if(!c)break;a++;b++;}
 return 1;
}
u32 k_AnsiToOem(u16 ss,u16 ap){return codepage_string(ss,ap,ansi_oem);}
u32 k_OemToAnsi(u16 ss,u16 ap){return codepage_string(ss,ap,oem_ansi);}

/* wsprintf(lpOutput, lpFormat, ...) - cdecl, all string arguments are far pointers */
u32 u_wsprintf(u16 ss, u16 ap)
{
    u16 ooff = AW(0), oseg = AW(2), foff = AW(4), fseg = AW(6), va = ap + 8, n = 0;
    char c;
    for (;;) {
        char tmp[12], *p;
        int left = 0, zero = 0, width = 0, prec = -1, islong = 0, len, neg;
        u32 v;
        c = (char)rd8(fseg, foff++);
        if (!c)
            break;
        if (c != '%') {
            if (n < 1023) wr8(oseg, ooff + n++, c);
            continue;
        }
        c = (char)rd8(fseg, foff++);
        if (c == '-') { left = 1; c = (char)rd8(fseg, foff++); }
        if (c == '0') { zero = 1; c = (char)rd8(fseg, foff++); }
        while (c >= '0' && c <= '9') { width = width * 10 + c - '0'; c = (char)rd8(fseg, foff++); }
        if (c == '.') {
            prec = 0; c = (char)rd8(fseg, foff++);
            while (c >= '0' && c <= '9') {
                if (prec < 1023) { prec = prec * 10 + c - '0'; if (prec > 1023) prec = 1023; }
                c = (char)rd8(fseg, foff++);
            }
        }
        if (c == 'l' || c == 'L') { islong = 1; c = (char)rd8(fseg, foff++); }
        p = tmp + sizeof(tmp) - 1; *p = 0; neg = 0;
        switch (c) {
        case 'd': case 'i': case 'u': case 'x': case 'X':
            if (islong) { v = rd32(ss, va); va += 4; } else { v = rd16(ss, va); va += 2; if (c == 'd' || c == 'i') v = (u32)(i32)(i16)v; }
            if ((c == 'd' || c == 'i') && (i32)v < 0) { neg = 1; v = (u32)(-(i32)v); }
            if (!islong && (c == 'd' || c == 'i')) v &= 0xFFFFul;
            do {
                unsigned dgt = (unsigned)(v % ((c == 'x' || c == 'X') ? 16 : 10));
                *--p = dgt < 10 ? '0' + dgt : (c == 'x' ? 'a' : 'A') + dgt - 10;
                v /= (c == 'x' || c == 'X') ? 16 : 10;
            } while (v);
            if (prec >= 0) {
                int digits, zeros, pad;
                /* Win3.0 numeric precision zero means one digit, even for zero. */
                digits = strlen(p);
                zeros = prec > digits ? prec - digits : 0;
                pad = width - digits - zeros - neg;
                while (!left && pad-- > 0 && n < 1023) wr8(oseg,ooff+n++,' ');
                if (neg && n < 1023) wr8(oseg,ooff+n++,'-');
                while (zeros-- > 0 && n < 1023) wr8(oseg,ooff+n++,'0');
                while (*p && n < 1023) wr8(oseg,ooff+n++,*p++);
                while (left && pad-- > 0 && n < 1023) wr8(oseg,ooff+n++,' ');
                continue;
            }
            if (neg) *--p = '-';
            break;
        case 'c':
            *--p = (char)rd16(ss, va); va += 2;
            break;
        case 's': {
            u16 so = rd16(ss, va), sg = rd16(ss, va + 2), k;
            va += 4;
            len = 0;
            while (len < 512 && (prec < 0 || len < prec) && rd8(sg, so + len)) len++;
            for (k = 0; !left && (int)k + len < width; k++) if (n < 1023) wr8(oseg, ooff + n++, ' ');
            for (k = 0; k < len; k++) if (n < 1023) wr8(oseg, ooff + n++, rd8(sg, so + k));
            for (k = 0; left && (int)k + len < width; k++) if (n < 1023) wr8(oseg, ooff + n++, ' ');
            continue;
        }
        case '%':
            *--p = '%';
            break;
        default:
            wlog("w16: wsprintf: format %%%c not supported\n", c);
            *--p = '?';
            break;
        }
        len = strlen(p);
        while (!left && len < width) { if (n < 1023) wr8(oseg, ooff + n++, zero ? '0' : ' '); width--; }
        while (*p) if (n < 1023) wr8(oseg, ooff + n++, *p++); else p++;
        while (left && len < width) { if (n < 1023) wr8(oseg, ooff + n++, ' '); width--; }
    }
    wr8(oseg, ooff + n, 0);
    return n;
}
