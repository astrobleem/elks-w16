/* Host-only Nano-X interface for the raw keyboard test. No numeric wire ABI:
 * non-ASCII key tokens are distinct, and function keys remain consecutive. */
typedef unsigned short MWKEY, MWKEYMOD, MWSCANCODE;
enum {
    MWKEY_LEFT=256, MWKEY_RIGHT, MWKEY_UP, MWKEY_DOWN, MWKEY_HOME, MWKEY_END,
    MWKEY_PAGEUP, MWKEY_PAGEDOWN, MWKEY_INSERT, MWKEY_DELETE,
    MWKEY_KP_ENTER, MWKEY_KP5, MWKEY_PRINT,
    MWKEY_LSHIFT, MWKEY_RSHIFT, MWKEY_LCTRL, MWKEY_RCTRL, MWKEY_LALT, MWKEY_RALT,
    MWKEY_CAPSLOCK, MWKEY_NUMLOCK, MWKEY_SCROLLOCK,
    MWKEY_F1, MWKEY_F4=MWKEY_F1+3, MWKEY_F11=MWKEY_F1+10, MWKEY_F12
};
enum {
    MWKMOD_LSHIFT=1<<0, MWKMOD_RSHIFT=1<<1, MWKMOD_LCTRL=1<<2, MWKMOD_RCTRL=1<<3,
    MWKMOD_LALT=1<<4, MWKMOD_RALT=1<<5, MWKMOD_CAPS=1<<6, MWKMOD_NUM=1<<7,
    MWKMOD_SCR=1<<8, MWKMOD_SHIFT=MWKMOD_LSHIFT|MWKMOD_RSHIFT,
    MWKMOD_CTRL=MWKMOD_LCTRL|MWKMOD_RCTRL, MWKMOD_ALT=MWKMOD_LALT|MWKMOD_RALT
};
typedef struct kbddevice {
    int (*Open)(struct kbddevice *);
    void (*Close)(void);
    void (*GetModifierInfo)(MWKEYMOD *, MWKEYMOD *);
    int (*Read)(MWKEY *, MWKEYMOD *, MWSCANCODE *);
    int (*Poll)(void);
} KBDDEVICE;
#define DRIVER_FAIL (-1)
#define DRIVER_OKFILEDESC(fd) (fd)
#define KBD_FAIL (-1)
#define KBD_KEYPRESS 1
#define KBD_KEYRELEASE 2
#define EPRINTF GdError
