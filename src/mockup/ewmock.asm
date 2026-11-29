; EmberWriter - look-only mockup v0.1
; Idea & design: Maurice Hissink. Code: Ember (Claude).
; 8086 / DOS 2.x+ / text mode. Build: nasm -f bin ewmock.asm -o EWMOCK.COM
; Keys: L light/dark, F frame, S text size (80/40 col), Esc quit.

        cpu 8086
        org 100h

%include "words.inc"

start:
        mov ah, 0Fh             ; get current video mode
        int 10h
        mov [origmode], al
        cmp al, 7
        jne .notmono
        mov byte [mono], 1
        mov word [vseg], 0B000h
.notmono:
        call setmode
        call splash
        call waitkey

mainloop:
        call draw
        call waitkey
        cmp al, 1Bh
        je quit
        or al, 20h              ; lowercase
        cmp al, 'l'
        jne .k1
        xor byte [theme], 1
        jmp mainloop
.k1:    cmp al, 'f'
        jne .k2
        xor byte [frame], 1
        jmp mainloop
.k2:    cmp al, 's'
        jne mainloop
        cmp byte [mono], 1
        je mainloop
        xor byte [big], 1
        call setmode
        jmp mainloop

quit:
        mov ah, 0
        mov al, [origmode]
        int 10h
        mov ax, 4C00h
        int 21h

; ---------------------------------------------------------------
waitkey:
        mov ah, 0
        int 16h
        ret

setmode:
        mov byte [cols], 80
        mov byte [width], 62
        cmp byte [mono], 1
        je .done
        mov al, 3
        cmp byte [big], 1
        jne .set
        mov al, 1
        mov byte [cols], 40
        mov byte [width], 36
.set:   mov ah, 0
        int 10h
        mov ax, 1003h           ; bright backgrounds instead of blink (EGA/VGA)
        mov bl, 0
        int 10h
.done:  mov al, [cols]
        sub al, [width]
        shr al, 1
        mov [margin], al
        ret

; load the six attributes for current mono/theme into attrs[]
loadattrs:
        mov al, [mono]
        shl al, 1
        add al, [theme]
        mov bl, 6
        mul bl
        mov si, attrtab
        add si, ax
        mov di, attrs
        push ds
        pop es
        mov cx, 6
        rep movsb
        mov es, [vseg]
        ret

cursor_off:
        mov ah, 01h
        mov cx, 2000h
        int 10h
        ret

cursor_on:
        mov ah, 01h
        mov cx, 0607h
        cmp byte [mono], 1
        jne .c
        mov cx, 0B0Ch
.c:     int 10h
        ret

; putat: dh=row dl=col al=char ah=attr
putat:
        push ax
        push bx
        push di
        mov bx, ax
        mov al, dh
        mul byte [cols]
        add al, dl
        adc ah, 0
        shl ax, 1
        mov di, ax
        mov [es:di], bx
        pop di
        pop bx
        pop ax
        ret

; fillrow: dh=row, al=char, ah=attr
fillrow:
        push dx
        mov dl, 0
.l:     call putat
        inc dl
        cmp dl, [cols]
        jb .l
        pop dx
        ret

; printstr: si=string(0), dh=row, dl=col, ah=attr
printstr:
        push dx
.l:     mov al, [si]
        inc si
        or al, al
        jz .e
        call putat
        inc dl
        jmp .l
.e:     pop dx
        ret

; strlen of si -> cx
strlen:
        push si
        xor cx, cx
.l:     cmp byte [si], 0
        je .e
        inc si
        inc cx
        jmp .l
.e:     pop si
        ret

; centerstr: si=string, dh=row, ah=attr
centerstr:
        call strlen
        mov dl, [cols]
        sub dl, cl
        shr dl, 1
        jmp printstr

; ---------------------------------------------------------------
splash:
        mov es, [vseg]
        call loadattrs
        call cursor_off
        mov ah, [aPage]
        mov al, ' '
        mov dh, 0
.cl:    call fillrow
        inc dh
        cmp dh, 25
        jb .cl
        mov ah, [aGlow]
        mov si, s_glow
        mov dh, 8
        call centerstr
        mov ah, [aBold]
        mov si, s_title
        mov dh, 10
        call centerstr
        mov ah, [aPage]
        mov si, s_sub
        mov dh, 12
        call centerstr
        mov ah, [aGlow]
        mov si, s_glow
        mov dh, 14
        call centerstr
        mov ah, [aPage]
        mov si, s_ver
        mov dh, 20
        call centerstr
        mov si, s_key
        mov dh, 22
        call centerstr
        ret

; ---------------------------------------------------------------
draw:
        mov es, [vseg]
        call loadattrs
        call cursor_off
        ; page + margins, rows 1..23
        mov dh, 1
.row:   mov dl, 0
.col:   mov al, ' '
        mov ah, [aMargin]
        cmp dl, [margin]
        jb .put
        mov bl, [cols]
        sub bl, [margin]
        cmp dl, bl
        jae .put
        mov ah, [aPage]
.put:   call putat
        inc dl
        cmp dl, [cols]
        jb .col
        inc dh
        cmp dh, 24
        jb .row

        ; bars
        mov al, ' '
        cmp byte [frame], 1
        jne .nf
        mov al, 0CDh            ; double horizontal line
.nf:    mov ah, [aBar]
        mov dh, 0
        call fillrow
        mov dh, 24
        call fillrow

        cmp byte [frame], 1
        jne .noframe
        mov ah, [aFrame]
        mov bl, [cols]
        dec bl
        mov dh, 1
.fv:    mov al, 0BAh            ; double vertical line
        mov dl, 0
        call putat
        mov dl, bl
        call putat
        inc dh
        cmp dh, 24
        jb .fv
        mov ah, [aBar]
        mov dh, 0
        mov dl, 0
        mov al, 0C9h
        call putat
        mov dl, bl
        mov al, 0BBh
        call putat
        mov dh, 24
        mov dl, 0
        mov al, 0C8h
        call putat
        mov dl, bl
        mov al, 0BCh
        call putat
.noframe:
        ; top bar text
        mov ah, [aBar]
        mov si, s_menu
        mov dh, 0
        mov dl, 2
        call printstr
        mov si, s_name
        call strlen
        mov dl, [cols]
        sub dl, cl
        sub dl, 2
        call printstr
        ; bottom bar text
        mov si, s_stat80
        cmp byte [cols], 80
        je .st
        mov si, s_stat40
.st:    mov dh, 24
        mov dl, 2
        call printstr

        call drawtext
        ; place cursor after the text
        mov ah, 02h
        mov bh, 0
        mov dh, [crow]
        mov dl, [ccol]
        add dl, [margin]
        int 10h
        call cursor_on
        ret

; ---------------------------------------------------------------
; drawtext: greedy word wrap of sample into the page column
drawtext:
        mov byte [crow], 2
        mov byte [ccol], 0
        mov byte [bold], 0
        mov byte [lbold], 0
        mov byte [stars], 0
        mov si, sample
.next:  mov al, [si]
        or al, al
        jz .done
        cmp al, 0Ah
        jne .notnl
        inc si
        call newline
        mov byte [lbold], 0
        jmp .next
.notnl: cmp al, ' '
        jne .word
        inc si
        cmp byte [ccol], 0
        je .next
        mov al, [ccol]
        cmp al, [width]
        jae .next
        mov al, ' '
        mov ah, [aPage]
        call putc
        jmp .next
.word:  ; measure word length -> cl
        push si
        xor cx, cx
.ml:    mov al, [si]
        cmp al, ' '
        je .me
        cmp al, 0Ah
        je .me
        or al, al
        jz .me
        inc cx
        inc si
        jmp .ml
.me:    pop si
        mov al, [ccol]
        add al, cl
        cmp al, [width]
        jbe .fits
        cmp byte [ccol], 0
        je .fits
        call newline
.fits:  ; print cx chars
.pc:    lodsb
        cmp al, '#'
        jne .nh
        cmp byte [ccol], 0
        jne .nh
        mov byte [lbold], 1
.nh:    cmp al, '*'
        jne .ns
        mov ah, [aBold]
        call putc
        inc byte [stars]
        cmp byte [stars], 2
        jne .lp
        mov byte [stars], 0
        xor byte [bold], 1
        jmp .lp
.ns:    mov ah, [aPage]
        mov bl, [bold]
        or bl, [lbold]
        jz .pl
        mov ah, [aBold]
.pl:    call putc
.lp:    loop .pc
        jmp .next
.done:  ret

newline:
        inc byte [crow]
        mov byte [ccol], 0
        ret

; putc: al char, ah attr at crow, margin+ccol
putc:
        push dx
        mov dh, [crow]
        mov dl, [margin]
        add dl, [ccol]
        call putat
        inc byte [ccol]
        pop dx
        ret

; ---------------------------------------------------------------
; data
vseg     dw 0B800h
origmode db 3
mono     db 0
theme    db 0            ; 0 = light, 1 = dark
frame    db 0
big      db 0
cols     db 80
width    db 62
margin   db 9
crow     db 0
ccol     db 0
bold     db 0
lbold    db 0
stars    db 0

; attrs: page, margin, bar, bold, frame, glow
attrs:
aPage    db 0
aMargin  db 0
aBar     db 0
aBold    db 0
aFrame   db 0
aGlow    db 0

attrtab:
        db 70h, 88h, 8Fh, 0F0h, 87h, 74h    ; colour, light
        db 07h, 88h, 70h, 0Fh,  87h, 0Ch    ; colour, dark
        db 70h, 00h, 07h, 0Fh,  07h, 70h    ; mono, light
        db 07h, 00h, 70h, 0Fh,  07h, 0Fh    ; mono, dark

s_menu   db " File  Edit  Settings ", 0
s_name   db " EmberWriter ", 0
s_stat80 db " EMBER.MD   ", NWORDS, " words   +", NWORDS, " today   saved ", 0
s_stat40 db " EMBER.MD  ", NWORDS, " words  saved ", 0
s_title  db "E m b e r W r i t e r", 0
s_sub    db "a small room for writing", 0
s_glow   db 0B0h, 0B1h, 0B2h, 0DBh, 0B2h, 0B1h, 0B0h, 0
s_ver    db "look-only mockup v0.1", 0
s_key    db "press any key", 0

%include "text.inc"
