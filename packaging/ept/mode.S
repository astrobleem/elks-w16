/* The FLAGS check follows the 8088/80186/V20 family split used by ELKS
 * setup's cputype.S. On these CPUs the high nibble remains all ones.
 * Only the 286+ path executes SMSW, which reads PE in either CPU mode.
 */
	.code16
	.text
	.global protected_mode
protected_mode:
	pushf
	pushf
	popw	%ax
	andw	$0x0fff, %ax
	pushw	%ax
	popf
	pushf
	popw	%ax
	popf
	andw	$0xf000, %ax
	cmpw	$0xf000, %ax
	je	1f
	.byte	0x0f, 0x01, 0xe0	/* smsw %ax */
	andw	$1, %ax
	ret
1:	xorw	%ax, %ax
	ret
