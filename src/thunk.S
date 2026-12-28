#include "api-slots.h"
#include "int21.h"
// thunk.S - real-mode glue between Win16 code and the ELKS loader (8086 instructions only).
//
// Two stacks are in use: the program's stack (SS = its automatic data segment, as on
// Windows) and the loader's own stack in its ELKS data segment. Every transition saves
// the other side's SS:SP so calls can nest:
//   app -> API stub -> api_common -> C handler -> w16_call16 -> app window procedure -> API ...
// Default private-code tasks keep loader DS in w16_ldr_ds. Explicit pristine-fork
// tasks resolve it from the registered guest SS; no per-task callback target
// or entry-mode scratch is kept in shared code.
//
// w16 is built in the medium memory model: C functions are far (called with lcall, return with
// lret) and may live in a second code segment, while this file stays in the near text segment.
// So every entry point below returns with lret, its arguments start at 6(%bp), and calls into
// C are far calls.

	.arch	i8086, nojumps
	.code16

	.data
	.global w16_app_ss, w16_app_sp, w16_ldr_sp
	.global w16_ret_bx, w16_ret_cx, w16_ret_es
w16_app_ss:	.word 0		// program stack while it is suspended in an API or interrupt
w16_app_sp:	.word 0
w16_ldr_sp:	.word 0		// where the loader stack continues when the program calls in
w16_ret_bx:	.word 0		// extra return registers (InitTask)
w16_ret_cx:	.word 0
w16_ret_es:	.word 0
w16_exit_sp:	.word 0		// loader SP to unwind to when the program terminates
init_call: .word 0              // per-native-task DLL versus EXE entry

	.text
	.global w16_ldr_ds
w16_ldr_ds:	.word 0
shared_context: .word 0

// int w16_thunk_init(void): record the loader DS in the code segment.
// Returns -1 if another w16 process sharing this text segment already did.
	.global w16_thunk_init
w16_thunk_init:
    cmpw $0,%cs:shared_context
    jne 2f
	mov	%cs:w16_ldr_ds, %ax
	or	%ax, %ax
	jz	1f
	mov	%ds, %dx
	cmp	%ax, %dx
	je	2f
	mov	$-1, %ax
	lret
1:	mov	%ds, %cs:w16_ldr_ds
2:	xor	%ax, %ax
	lret

	.global w16_thunk_done
w16_thunk_done:
    cmpw $0,%cs:shared_context
    jne 1f
	movw	$0, %cs:w16_ldr_ds
1:	lret

// Opt in BEFORE forking a pristine runtime, never from a running guest.
// The default single-task/shared-CS rejection above remains unchanged.
.global w16_thunk_share
w16_thunk_share:
 cmpw $0,%cs:w16_ldr_ds
 jne 1f
 movw $1,%cs:shared_context
 xor %ax,%ax
 lret
1: mov $-1,%ax
 lret

// Near internal helper. Return this guest stack's loader DS in SI, preserving
// every other register. No shared callback target or task DS scratch word.
// IF=0 protects lookup against unregister/close; there are no C/kernel calls.
.Lcontext_ds:
 cmpw $0,%cs:shared_context
 jne .Lcontext_shared
 mov %cs:w16_ldr_ds,%si
 ret
.Lcontext_shared:
 push %ax
 push %bx
 push %cx
 push %di
 push %es
 pushf
 cli
 mov %ss,%bx
 xor %ax,%ax
 mov %ax,%es
 mov %es:0x84,%di
 mov %es:0x86,%ax
 mov %ax,%es
 cmpw $W16_INT21_MAGIC0,%es:2(%di)
 jne .Lcontext_missing
 cmpw $W16_INT21_MAGIC1,%es:4(%di)
 jne .Lcontext_missing
 cmpw $W16_INT21_VERSION,%es:6(%di)
 jne .Lcontext_missing
 mov %es:8(%di),%ax
 mov %ax,%es
 mov $2,%di
 mov $W16_INT21_TASKS,%cx
.Lcontext_scan:
 cmp %bx,%es:(%di)
 je .Lcontext_found
 add $8,%di
 loop .Lcontext_scan
.Lcontext_missing:
 xor %si,%si
 jmp .Lcontext_done
.Lcontext_found:
 mov %es:6(%di),%si
.Lcontext_done:
 popf
 pop %es
 pop %di
 pop %cx
 pop %bx
 pop %ax
 ret

// Unsupported/unregistered SS in the opt-in shared mode: report without
// guessing another task's DS, and keep code resident. No guest privilege or
// kernel change; the ordinary ELKS write reads this task's code segment.
.Lbad_context:
 push %cs
 pop %ds
 mov $4,%ax
 mov $2,%bx
 mov $.Lcontext_error,%cx
 mov $.Lcontext_error_end-.Lcontext_error,%dx
 int $0x80
 sti
1: hlt
 jmp 1b
.Lcontext_error:
 .ascii "w16: unregistered guest stack\n"
.Lcontext_error_end:

	.global w16_get_cs
w16_get_cs:
	mov	%cs, %ax
	lret

	.global w16_get_ds
w16_get_ds:
	mov	%ds, %ax
	lret

// void w16_farcpy(u16 dseg, u16 doff, u16 sseg, u16 soff, u16 n)
	.global w16_farcpy
w16_farcpy:
	push	%bp
	mov	%sp, %bp
	push	%si
	push	%di
	push	%es
	push	%ds
	mov	6(%bp), %es
	mov	8(%bp), %di
	mov	12(%bp), %si
	mov	14(%bp), %cx
	mov	10(%bp), %ds
	cld
	rep movsb
	pop	%ds
	pop	%es
	pop	%di
	pop	%si
	pop	%bp
	lret

// void w16_farset(u16 seg, u16 off, u16 val, u16 n)
	.global w16_farset
w16_farset:
	push	%bp
	mov	%sp, %bp
	push	%di
	push	%es
	mov	6(%bp), %es
	mov	8(%bp), %di
	mov	10(%bp), %ax
	mov	12(%bp), %cx
	cld
	rep stosb
	pop	%es
	pop	%di
	pop	%bp
	lret

// void w16_setvect(u16 vec, u16 off, u16 seg)
	.global w16_setvect
w16_setvect:
	push	%bp
	mov	%sp, %bp
	push	%es
	push	%bx
	xor	%ax, %ax
	mov	%ax, %es
	mov	6(%bp), %bx
	shl	%bx
	shl	%bx
	mov	8(%bp), %ax
	mov	10(%bp), %dx
	pushf
	cli
	mov	%ax, %es:(%bx)
	mov	%dx, %es:2(%bx)
	popf
	pop	%bx
	pop	%es
	pop	%bp
	lret

// u32 w16_getvect(u16 vec)
	.global w16_getvect
w16_getvect:
	push	%bp
	mov	%sp, %bp
	push	%es
	push	%bx
	xor	%ax, %ax
	mov	%ax, %es
	mov	6(%bp), %bx
	shl	%bx
	shl	%bx
	mov	%es:(%bx), %ax
	mov	%es:2(%bx), %dx
	pop	%bx
	pop	%es
	pop	%bp
	lret

// Pre-286 CPUs keep FLAGS[15:12] set. Only later CPUs can execute SMSW.
    .global w16_is_pm
w16_is_pm:
    pushf
    pop %dx
    mov %dx,%ax
    and $0x0fff,%ax
    push %ax
    popf
    pushf
    pop %ax
    push %dx
    popf
    and $0xf000,%ax
    cmp $0xf000,%ax
    je 1f
    .byte 0x0f,0x01,0xe0       // smsw ax (guarded on 8088)
    and $1,%ax
    lret
1:  xor %ax,%ax
    lret

// int w16_cpu_is_nec(void): AAD with base 16 gives 0x11 on Intel 8086/8088; the NEC V20/V30 always
// uses base 10 and gives 0x0B. Safe on both (no invalid opcodes).
	.global w16_cpu_is_nec
w16_cpu_is_nec:
	mov	$0x0101, %ax
	.byte	0xD5, 0x10		// aad 16
	cmp	$0x0B, %al
	mov	$0, %ax
	jne	1f
	inc	%ax
1:	lret

// void w16_outb(u16 port, u16 val)
	.global w16_outb
w16_outb:
	push	%bp
	mov	%sp, %bp
	mov	6(%bp), %dx
	mov	8(%bp), %ax
	outb	%al, %dx
	pop	%bp
	lret

// ---------------------------------------------------------------- API entry
// One 8-byte stub per api_table entry: AX = index, then the common path.
	.balign	8, 0x90
	.global w16_stubs
w16_stubs:
	.set	w16_i, 0
	.rept	W16_API_SLOTS
	.balign	8, 0x90
	mov	$w16_i, %ax
	jmp	api_common
	.set	w16_i, w16_i + 1
	.endr

// Program stack on entry: IP CS args...   (far call from the program)
api_common:
	push	%bp
	push	%ds
	push	%si
	push	%di
	mov	%sp, %bp		// program frame: DI SI DS BP IP CS args
	mov	%ss, %bx
	call .Lcontext_ds
	or %si,%si
	jnz 9f
	jmp .Lbad_context
9:
	mov	%si, %ds
	mov	w16_app_ss, %cx		// enclosing program frame (nesting)
	mov	w16_app_sp, %dx
	mov	%bx, w16_app_ss
	mov	%bp, w16_app_sp
	cli
	mov	%si, %ss
	mov	w16_ldr_sp, %sp
	sti
	push	%cx
	push	%dx
	mov	%si, %es
	cld
	push	%ax
	lcall	$"w16_api_dispatch!"@SEG, $w16_api_dispatch	// DX:AX result; may move the frame up to pop arguments
	add	$2, %sp
	mov	w16_app_ss, %bx
	mov	w16_app_sp, %bp
	pop	%cx
	mov	%cx, w16_app_sp
	pop	%cx
	mov	%cx, w16_app_ss
	mov	w16_ret_cx, %cx
	mov	w16_ret_es, %di
	mov	w16_ret_bx, %si
	cli
	mov	%bx, %ss
	mov	%bp, %sp
	sti
	mov	%di, %es
	mov	%si, %bx
	pop	%di
	pop	%si
	pop	%ds
	pop	%bp
	lret

// ---------------------------------------------------------------- DOS services
// INT 21h while the program runs. Program stack: IP CS FLAGS.
	.global w16_int21
w16_int21:
	push	%bp
	push	%ds
	push	%es
	push	%di
	push	%si
	push	%dx
	push	%cx
	push	%bx
	push	%ax			// frame: AX BX CX DX SI DI ES DS BP IP CS FLAGS
	mov	%sp, %bp
	mov	%ss, %bx
	call .Lcontext_ds
	or %si,%si
	jnz 9f
	jmp .Lbad_context
9:
	mov	%si, %ds
	mov	w16_app_ss, %cx
	mov	w16_app_sp, %dx
	mov	%bx, w16_app_ss
	mov	%bp, w16_app_sp
	mov	%si, %ss
	mov	w16_ldr_sp, %sp
	sti
	push	%cx
	push	%dx
	mov	%si, %es
	cld
	lcall	$"w16_int21_dispatch!"@SEG, $w16_int21_dispatch	// edits the register frame in place
	pop	%dx
	pop	%cx
	mov	w16_app_ss, %bx
	mov	w16_app_sp, %bp
	mov	%dx, w16_app_sp
	mov	%cx, w16_app_ss
	cli
	mov	%bx, %ss
	mov	%bp, %sp
	pop	%ax
	pop	%bx
	pop	%cx
	pop	%dx
	pop	%si
	pop	%di
	pop	%es
	pop	%ds
	pop	%bp
	iret

#if W16_SELFLOAD
// Reached from the entry stub of an absent code segment. Program stack: IP (near,
// within the stub segment), then the caller's untouched frame. The segment is loaded
// and the same stub, by then a far jump, runs again with every register and FLAGS kept.
	.global w16_segfault
w16_segfault:
	pushf				// becomes CS below
	push	%ax			// becomes IP
	push	%bp
	push	%ds
	push	%es
	push	%di
	push	%si
	push	%dx
	push	%cx
	push	%bx
	push	%ax			// AX BX CX DX SI DI ES DS BP [AX] FLAGS IP
	mov	%sp, %bp
	mov	%ss, %bx
	call .Lcontext_ds
	or %si,%si
	jnz 9f
	jmp .Lbad_context
9:
	mov	%si, %ds
	mov	w16_app_ss, %cx
	mov	w16_app_sp, %dx
	mov	%bx, w16_app_ss
	mov	%bp, w16_app_sp
	cli
	mov	%si, %ss
	mov	w16_ldr_sp, %sp
	sti
	push	%cx
	push	%dx
	mov	%si, %es
	cld
	lcall	$"w16_segfault_dispatch!"@SEG, $w16_segfault_dispatch
	pop	%dx
	pop	%cx
	mov	w16_app_ss, %bx
	mov	w16_app_sp, %bp
	mov	%dx, w16_app_sp
	mov	%cx, w16_app_ss
	cli
	mov	%bx, %ss
	mov	%bp, %sp
	pop	%ax
	pop	%bx
	pop	%cx
	pop	%dx
	pop	%si
	pop	%di
	pop	%es
	pop	%ds
	pop	%bp
	iret
#endif

// KERNEL.DOS3Call: a far call with DOS register arguments; returns flags like INT 21h.
	.global w16_dos3call
w16_dos3call:
	pushf
	push	%cs
	call	w16_int21		// emulate INT: FLAGS CS IP
	lret

// No Win16 debugger is attached. OutputDebugString is void and preserves
// every register and FLAGS; even the generic dispatcher would clobber them.
// The retail/no-debugger path consumes its far-string argument without reading.
    .global w16_debugstring
w16_debugstring:
    lret $4

// KERNEL.157 selector 5, the real-mode no-EMS path. BX is the selector,
// not a page count; CX/DX remain the caller's values. The tagged-BP epilogue
// matches the reference's arithmetic flags, including clear carry.
    .global w16_getcurpid, w16_getcurpid_index
w16_getcurpid_index:
    .word 0                         // api_target installs the fallback dispatcher index
w16_getcurpid:
    inc %bp
    push %bp
    mov %sp, %bp
    cmpw $5, 8(%bp)
    jne 1f
    mov $5, %bx
    xor %ax, %ax
    pop %bp
    dec %bp
    lret $4
1:
    pop %bp
    dec %bp
    mov %cs:w16_getcurpid_index, %ax
    jmp api_common                  // unsupported selectors terminate explicitly

// ---------------------------------------------------------------- calls into the program
// u32 w16_call16(u16 off, u16 seg, u16 ds, u16 nwords, const u16 *words)
// Pushes words[0..n-1] on the program stack (Pascal order), sets AX = DS = ds, far-calls.
	.global w16_call16
w16_call16:
	push	%bp
	mov	%sp, %bp
	push	%si
	push	%di
	push	%es
	push	w16_ldr_sp
	mov	%sp, w16_ldr_sp
	mov	12(%bp), %cx
	mov	14(%bp), %si
	mov	w16_app_ss, %es
	mov	w16_app_sp, %di
	jcxz	2f
1:	sub	$2, %di
	lodsw
	mov	%ax, %es:(%di)
	loop	1b
2:  // Build the far target and return on the guest stack, not in shared CS.
 sub $8,%di
 mov 6(%bp),%ax
 mov %ax,%es:(%di)
 mov 8(%bp),%ax
 mov %ax,%es:2(%di)
 mov $.Lcallback_return,%ax
 mov %ax,%es:4(%di)
 mov %cs,%ax
 mov %ax,%es:6(%di)
 mov 10(%bp),%ax
	mov	%es, %bx
	cli
	mov	%bx, %ss
	mov	%di, %sp
	sti
	mov	%ax, %ds
	mov	%ax, %es
 lret
.Lcallback_return:
 call .Lcontext_ds
 or %si,%si
 jnz 9f
 jmp .Lbad_context
9: mov %si,%bx
	mov	%bx, %ds
	cli
	mov	%bx, %ss
	mov	w16_ldr_sp, %sp
	sti
	pop	w16_ldr_sp
	pop	%es
	pop	%di
	pop	%si
	pop	%bp
	lret

// u16 w16_start16(const u16 *regs)  regs: IP CS SS SP DS ES AX BX CX DX SI DI BP
// Starts the program like a Windows task; returns its exit code when w16_exit16 is called.
	.global w16_start16
w16_start16:
    movw $0, init_call
    jmp start_common

// Same register/stack setup, but LibMain returns by RETF with AX=success.
    .global w16_init16
w16_init16:
    movw $1, init_call
start_common:
	push	%bp
	mov	%sp, %bp
	push	%si
	push	%di
	push	%es
	push	w16_ldr_sp
	mov	%sp, w16_ldr_sp
	mov	%sp, w16_exit_sp
	mov	6(%bp), %si
	mov	4(%si), %es		// program SS
	mov	6(%si), %di		// program SP
	mov	%es, w16_app_ss
 mov %di,w16_app_sp
 // A DLL returns to this task's native unwind. An EXE has no return frame.
 cmpw $0,init_call
 je 1f
 sub $4,%di
 mov $init_invoke,%ax
 mov %ax,%es:(%di)
 mov %cs,%ax
 mov %ax,%es:2(%di)
1: sub $4,%di
 mov (%si),%ax
 mov %ax,%es:(%di)
 mov 2(%si),%ax
 mov %ax,%es:2(%di)
 // build the register image below the program SP: BP DI SI DX CX BX AX ES DS
	mov	8(%si), %ax		// DS
	sub	$2, %di
	mov	%ax, %es:(%di)
	mov	10(%si), %ax		// ES
	sub	$2, %di
	mov	%ax, %es:(%di)
	mov	12(%si), %ax		// AX
	sub	$2, %di
	mov	%ax, %es:(%di)
	mov	14(%si), %ax		// BX
	sub	$2, %di
	mov	%ax, %es:(%di)
	mov	16(%si), %ax		// CX
	sub	$2, %di
	mov	%ax, %es:(%di)
	mov	18(%si), %ax		// DX
	sub	$2, %di
	mov	%ax, %es:(%di)
	mov	20(%si), %ax		// SI
	sub	$2, %di
	mov	%ax, %es:(%di)
	mov	22(%si), %ax		// DI
	sub	$2, %di
	mov	%ax, %es:(%di)
	mov	24(%si), %ax		// BP
	sub	$2, %di
	mov	%ax, %es:(%di)
	mov	%es, %ax
	cli
	mov	%ax, %ss
	mov	%di, %sp
	sti
	pop	%bp
	pop	%di
	pop	%si
	pop	%dx
	pop	%cx
	pop	%bx
	pop	%ax
	pop	%es
	pop	%ds
    lret
init_invoke:
    call .Lcontext_ds
    or %si,%si
    jnz 9f
    jmp .Lbad_context
9:  mov %si,%bx
    mov %bx, %ds
    cli
    mov %bx, %ss
    mov w16_exit_sp, %sp
    sti
    pop w16_ldr_sp
    pop %es
    pop %di
    pop %si
    pop %bp
    lret

// void w16_exit16(u16 code): called on the loader stack; abandons every nested frame and
// returns from w16_start16 with the code.
	.global w16_exit16
w16_exit16:
	mov	%sp, %bx
	mov	4(%bx), %ax		// past the far return address
	cli
	mov	w16_exit_sp, %sp
	sti
	pop	w16_ldr_sp
	pop	%es
	pop	%di
	pop	%si
	pop	%bp
	lret
