; Disposable airVM test only. Boot this CD with a fresh test disk.
; A marker in sector 1 is required before it can write a boot sector.
bits 16
org 0x7c00
start:
    xor ax, ax
    mov ss, ax
    mov sp, 0x7c00
    mov ds, ax
    mov es, ax
    cld
    mov si, disk_message
    cmp byte [installed], 1
    je print
    ; Repeatedly grow the SDL framebuffer like a graphical installer.
    ; Leave each mode active long enough for QEMU to redraw the screen.
    mov si, modes
next_mode:
    lodsw
    test ax, ax
    jz text_mode
    mov bx, ax
    mov ax, 0x4f02
    int 0x10
    cmp ax, 0x004f
    jne video_error
    mov ax, 0x8600
    mov cx, 3
    xor dx, dx
    int 0x15
    jmp next_mode
video_error:
    mov ax, 3
    int 0x10
    mov si, video_message
    jmp print
text_mode:
    mov ax, 3
    int 0x10
    mov dx, 0x80
    mov cx, 2
    mov bx, 0x600
    mov ax, 0x0201
    int 0x13
    mov si, error_message
    jc print
    mov si, marker
    mov di, 0x600
    mov cx, marker_end - marker
    repe cmpsb
    mov si, error_message
    jne print
    mov byte [installed], 1
    mov dx, 0x80
    mov cx, 1
    mov bx, 0x7c00
    mov ax, 0x0301
    int 0x13
    mov si, error_message
    jc print
    mov si, cd_message
print:
    lodsb
    test al, al
    jz halt
    out 0xe9, al
    mov ah, 0xe
    mov bx, 7
    int 0x10
    jmp print
halt:
    hlt
    jmp halt
modes: dw 0x101, 0x118, 0x103, 0x118, 0x101, 0x118, 0
video_message: db 'airVM: failed to switch VESA mode.',0
installed: db 0
marker: db 'airVM disposable installation test'
marker_end:
cd_message: db 'airVM: installed from CD. Eject and restart.',0
disk_message: db 'airVM: booted from the virtual hard disk.',0
error_message: db 'airVM: expected a marked test disk.',0
times 510-($-$$) db 0
dw 0xaa55
times 2048-($-$$) db 0
