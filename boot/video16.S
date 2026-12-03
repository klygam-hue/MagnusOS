.intel_syntax noprefix
/* BIOS far call to 1000:0400 before entering protected mode. */
.section .video16,"ax"
.code16
.global bios_video16
bios_video16:
    pushad
    push ds
    push es
    push fs
    xor ax,ax
    mov ds,ax
    mov es,ax
    mov dword ptr [0x6000],0
    mov dword ptr [0x6200],0x32454256
    mov di,0x6200
    mov ax,0x4f00
    int 0x10
    push ax
    xor ax,ax
    mov ds,ax
    mov es,ax
    pop ax
    cmp ax,0x004f
    jne video_done
    mov byte ptr [0x60f6],3
video_scan:
    mov si,[0x620e]
    mov ax,[0x6210]
    mov fs,ax
    mov word ptr [0x60f0],256
video_next:
    dec word ptr [0x60f0]
    jz video_next_size
    mov cx,fs:[si]
    add si,2
    cmp cx,0xffff
    je video_next_size
    mov [0x60f2],cx
    push si
    push fs
    mov di,0x6100
    mov ax,0x4f01
    int 0x10
    pop fs
    pop si
    push ax
    xor ax,ax
    mov ds,ax
    mov es,ax
    pop ax
    cmp ax,0x004f
    jne video_next
    mov ax,[0x6100]
    and ax,0x91
    cmp ax,0x91
    jne video_next
    cmp byte ptr [0x6119],32
    jne video_next
    cmp byte ptr [0x6118],1
    jne video_next
    /* Try high-resolution modes first, followed by HD and fallback VBE modes. */
    cmp word ptr [0x6112],1920
    ja video_next
    cmp word ptr [0x6114],1080
    ja video_next
    cmp byte ptr [0x60f6],3
    jne video_hd
    cmp word ptr [0x6112],1672
    jb video_next
    cmp word ptr [0x6114],941
    jb video_next
    jmp video_format
video_hd:
    cmp byte ptr [0x60f6],2
    jne video_legacy
    cmp word ptr [0x6112],1280
    jb video_next
    cmp word ptr [0x6114],720
    jb video_next
    jmp video_format
video_legacy:
    cmp word ptr [0x6112],800
    je video_height_600
    cmp word ptr [0x6112],1024
    jne video_next
    cmp word ptr [0x6114],768
    jne video_next
    jmp video_format
video_height_600:
    cmp word ptr [0x6114],600
    jne video_next
video_format:
    cmp byte ptr [0x611b],6
    jne video_next
    cmp word ptr [0x6204],0x300
    jb video_banked_format
    cmp word ptr [0x6132],0
    je video_banked_format
    cmp word ptr [0x6136],0x1008
    jne video_next
    cmp word ptr [0x6138],0x0808
    jne video_next
    cmp word ptr [0x613a],0x0008
    jne video_next
    mov ax,[0x6132]
    jmp video_pitch
video_banked_format:
    cmp word ptr [0x611f],0x1008
    jne video_next
    cmp word ptr [0x6121],0x0808
    jne video_next
    cmp word ptr [0x6123],0x0008
    jne video_next
    mov ax,[0x6110]
video_pitch:
    movzx ebx,word ptr [0x6112]
    shl ebx,2
    cmp ax,bx
    jb video_next
    cmp ax,16384
    ja video_next
    test ax,3
    jnz video_next
    cmp dword ptr [0x6128],0x40000000
    jb video_next
    movzx eax,ax
    movzx ebx,word ptr [0x6114]
    imul ebx,eax
    add ebx,[0x6128]
    jc video_next
    mov [0x60f4],ax
    mov bx,[0x60f2]
    or bx,0x4000
    mov ax,0x4f02
    push si
    push fs
    int 0x10
    pop fs
    pop si
    xor bx,bx
    mov ds,bx
    mov es,bx
    cmp ax,0x004f
    jne video_next
    mov eax,[0x6128]
    mov [0x6004],eax
    movzx eax,word ptr [0x6112]
    mov [0x6008],eax
    movzx eax,word ptr [0x6114]
    mov [0x600c],eax
    movzx eax,word ptr [0x60f4]
    mov [0x6010],eax
    mov dword ptr [0x6014],32
    mov dword ptr [0x6000],0x4d464230
    jmp video_done
video_next_size:
    dec byte ptr [0x60f6]
    jnz video_scan
video_text:
    mov ax,3
    int 0x10
video_done:
    pop fs
    pop es
    pop ds
    popad
    retf
.section .note.GNU-stack,"",@progbits
