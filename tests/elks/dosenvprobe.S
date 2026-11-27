.code16
.text
        pushw %es
        .byte 0x9a,0xff,0xff,0,0
        popw %es
        testw %ax,%ax
        jnz bad
        testw %dx,%dx
        jz bad
        cmpw %dx,%es:0x2c
        jne bad
        movw %dx,%es
        cmpw $0x3157,%es:0
        jne bad
        cmpw $0x3d36,%es:2
        jne bad
        cmpw $0x4c45,%es:4
        jne bad
        cmpw $0x534b,%es:6
        jne bad
        cmpw $0,%es:8
        jne bad
        cmpw $1,%es:10
        jne bad
        cmpw $0x3a43,%es:12
        jne bad
        cmpw $0x455c,%es:14
        jne bad
        movw $0x4c00,%ax
        int $0x21
bad:    movw $0x4c2a,%ax
        int $0x21
