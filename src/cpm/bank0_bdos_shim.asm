; Bank-0 CP/M 2.2 entry. Bank 1 owns the BDOS disk state.
; The bank-0 shim keeps console calls local. Disk calls enter gateway
; service 6 with the request in registers; only FCBs and search results are
; copied through the mirrored bank transfer API. Data records move directly
; between the disk and the caller's DMA inside the bank-1 BIOS.
; It occupies the old EE00h..FB3Fh BDOS slot; FB80h..FBFFh stays reserved
; for the BIOS directory buffer.
; CCP's stack starts at ED3Eh, just above executable CCP bytes. Use a private
; bank-0 stack for every shim call before any PUSH or nested bank transfer.
EXTENT_PAGES: equ 0fb48h    ; mirrored helper in bank_trampoline.asm
CCP_LINE: equ 0e607h        ; count byte of the CCP's input line, then its text
CCP_LINE_MAXIMUM: equ 127
; Last CCP command in bank 1: count byte and text. A warm boot reloads bank 0
; but not this. The firmware clears it at power-on.
LAST_COMMAND: equ 0eb80h
        org 0ee00h
        db 0,22,0,0,0,0     ; CCP validates this BDOS signature after DIR
bdos_entry:
        ld (caller_sp),sp
        ld sp,0f800h
        ld a,c
        cp 13
        jp c,console_dispatch
        push ix
        push iy
        ld (function_number),a
        ld (original_arg),de
        cp 26
        jr z,set_dma
        call forward_request
        jp c,forward_error
        ld a,(function_number)
        cp 13
        jr nz,forward_result_ready
        ld hl,0080h
        ld (base_dma),hl
forward_result_ready:
        cp 27
        jp z,return_alloc_vector
        cp 31
        jp z,return_disk_params
        call fcb_copy_back_if_needed
        jp c,forward_error
        call search_copy_back_if_needed
        jp c,forward_error
        ld hl,(result)
        ld a,l
        ld b,h
        pop iy
        pop ix
        ld sp,(caller_sp)
        or a
        ret
forward_error:
        ld hl,0ffffh
        ld a,0ffh
        pop iy
        pop ix
        ld sp,(caller_sp)
        or a
        ret
set_dma:
        ld (base_dma),de
        xor a
        ld h,a
        ld l,a
        pop iy
        pop ix
        ld sp,(caller_sp)
        ret

; Carry indicates a failed bank transfer. The gateway carries the request in
; registers: C=function, HL=argument, IY=DMA, and B nonzero when IY is the
; caller's own DMA for a data record. HL returns the BDOS result (A=L, B=H).
forward_request:
        call fcb_copy_in_if_needed
        ret c
        ld iy,0e400h
        ld b,0
        call is_record_function
        jr nc,forward_call
        ld iy,(base_dma)
        inc b
forward_call:
        ld a,(function_number)
        ld c,a
        ld e,6
        call 0ff10h
        ld (result),hl
        or a
        ret

; The FCB lives in the caller's bank. Stage its 36 bytes in a 48-byte bank-0
; buffer, then copy that complete buffer to the stable bank-1 FCB. The 12
; spare bytes only round the transfer up to whole bursts; nothing reads them.
; HL returns the argument for bank 1: that FCB, or the caller's DE unchanged.
fcb_copy_in_if_needed:
        ld hl,(original_arg)
        call is_fcb_function
        sbc a,a
        ld (fcb_forwarded),a
        ret z
        ld a,h
        or a
        jr z,fcb_stage
        cp 0feh
        jr c,fcb_send
fcb_stage:
        ld de,fcb_buffer
        ld bc,36
        ldir
        ld hl,fcb_buffer
fcb_send:
        ld de,0e480h
        ld bc,48
        call 0ff03h
        ret c
        ld hl,0e480h
        or a
        ret
fcb_copy_back_if_needed:
        ld a,(fcb_forwarded)
        or a
        ret z
        ld hl,fcb_buffer
        ld de,0e480h
        ld bc,48
        call 0ff00h
        ret c
        ld hl,fcb_buffer
        ld de,(original_arg)
        ld bc,36
        ldir
        or a
        ret

; Function numbers with DE pointing to a 36-byte FCB. Search-next uses
; the previous stable bank-1 FCB and does not take a new pointer.
is_fcb_function:
        ld a,(function_number)
        cp 15
        jr c,function_differs
        cp 18
        jr c,function_matches
        cp 19
        jr z,function_matches
        cp 20
        jr c,function_differs
        cp 24
        jr c,function_matches
        cp 30
        jr z,function_matches
        cp 33
        jr c,function_differs
        cp 37
        jr c,function_matches
        cp 40
        jr z,function_matches
function_differs:
        or a
        ret
function_matches:
        scf
        ret

; Sequential and random reads and writes: the bank-1 BIOS moves the 128-byte
; record directly to or from the caller's DMA.
is_record_function:
        ld a,(function_number)
        cp 20
        jr z,function_matches
        cp 21
        jr z,function_matches
        cp 33
        jr z,function_matches
        cp 34
        jr z,function_matches
        cp 40
        jr z,function_matches
        or a
        ret

; Search first/next leave the matching record in the bank-1 directory buffer.
; Copy it straight to the caller's DMA when the gateway can reach it.
search_copy_back_if_needed:
        ld a,(function_number)
        cp 17
        jr z,copy_search_out
        cp 18
        jr nz,no_search_out
copy_search_out:
        ld de,0fb80h
        ld bc,128
        ld hl,(base_dma)
        ld a,h
        or a
        jr z,search_stage
        cp 0feh
        jp c,0ff00h
search_stage:
        ld hl,dma_buffer
        call 0ff00h
        ret c
        ld hl,dma_buffer
        ld de,(base_dma)
        ld bc,128
        ldir
no_search_out:
        or a
        ret

; BDOS functions 27 and 31 return pointers into bank-1 resident data.
; Mirror their public byte ranges into stable bank-0 storage.
return_alloc_vector:
        ld hl,alloc_vector_mirror
        ld de,(result)
        ld bc,32
        call 0ff00h
        jp c,forward_error
        ld hl,alloc_vector_mirror
        ld b,h
        ld a,l
        pop iy
        pop ix
        ld sp,(caller_sp)
        ret
return_disk_params:
        ld hl,disk_params_mirror
        ld de,(result)
        ld bc,16
        call 0ff00h
        jp c,forward_error
        ld hl,disk_params_mirror
        ld b,h
        ld a,l
        pop iy
        pop ix
        ld sp,(caller_sp)
        ret

; Functions 0-12: A=function, DE=argument. These stay in bank 0, never touch
; IX or IY, and rely on BIOS console calls preserving BC, DE and HL. Output
; and polling are tested first.
console_dispatch:
        cp 2
        jr z,console_write
        cp 6
        jr z,console_direct
        cp 9
        jr z,print_string
        cp 11
        jr z,console_poll
        cp 1
        jr z,console_read
        cp 10
        jr z,read_line
        or a
        jp z,0000h
        cp 3
        jr z,reader_input
        cp 7
        jr z,read_io_byte
        cp 8
        jr z,write_io_byte
        cp 12
        ld a,022h
        jr z,console_return
        xor a
        jr console_return
console_direct:
        ld a,e
        inc a
        jr nz,console_write
        call 0fc06h
        or a
        jr z,console_return
        call 0fc09h
        jr console_return
console_poll:
        call 0fc06h
        jr console_return
print_next:
        ld c,a
        call 0fc0ch
        inc hl
        ld a,(hl)
        cp '$'
        jr nz,print_next
        xor a
        jr console_return
print_string:
        ld h,d
        ld l,e
        ld a,(hl)
        cp '$'
        jr nz,print_next
        xor a
        jr console_return
console_read:
        call 0fc09h
        ld c,a
        call 0fc0ch
        ld a,c
        jr console_return
console_write:
        ld c,e
        call 0fc0ch
        ld a,e
console_return:
        ld l,a
        ld h,0
        ld b,h
        ld sp,(caller_sp)
        or a
        ret
reader_input:
        call 0fc15h
        jr console_return
read_io_byte:
        ld a,(0003h)
        jr console_return
write_io_byte:
        ld a,e
        ld (0003h),a
        xor a
        jr console_return
; Arrow keys arrive as control bytes, and a game can leave some queued when it
; exits. Drop every control byte except Tab, ^L and ^Z, which ED and PIP use;
; the CCP rejects a command that contains an invisible one. On the CCP's line,
; Up (05h) and ^R recall the last command.
; HL=next free byte, B=maximum, C=count, DE=address of the count byte.
read_line:
        ex de,hl
        ld b,(hl)
        inc hl
        ld d,h
        ld e,l
        inc hl
        ld c,0
read_line_next:
        call 0fc09h
        cp 0dh
        jr z,read_line_done
        cp 08h
        jr z,read_line_backspace
        cp 07fh
        jr z,read_line_backspace
        cp 05h
        jr z,recall_command
        cp 12h
        jr z,recall_command
        cp ' '
        jr nc,read_line_text
        cp 09h
        jr z,read_line_text
        cp 0ch
        jr z,read_line_text
        cp 1ah
        jr nz,read_line_next
read_line_text:
        push af
        ld a,c
        cp b
        jr c,read_line_store
        pop af
        jr read_line_next
read_line_store:
        pop af
        ld (hl),a
        push bc
        ld c,(hl)
        call 0fc0ch
        pop bc
        inc hl
        inc c
        jr read_line_next
read_line_backspace:
        ld a,c
        or a
        jr z,read_line_next
        call erase_character
        jr read_line_next
read_line_done:
        ld a,c
        ld (de),a
        ; A one-character line is the answer to the CCP's "All (y/n)?".
        cp 2
        jr c,read_line_return
        call is_command_line
        jr nz,read_line_return
        ld h,d
        ld l,e
        ld de,LAST_COMMAND
        ld bc,128
        call 0ff03h
read_line_return:
        ld c,0dh
        call 0fc0ch
        xor a
        jp console_return

; Replace the typed text with the last command, ready to edit or run.
recall_command:
        call is_command_line
        jr nz,read_line_next
recall_erase:
        ld a,c
        or a
        jr z,recall_load
        call erase_character
        jr recall_erase
recall_load:
        ld h,d
        ld l,e
        push hl
        ld de,LAST_COMMAND
        ld bc,128
        call 0ff00h
        pop de
        ld h,d
        ld l,e
        ld b,(hl)
        inc hl
        ld c,0
recall_echo:
        ld a,c
        cp b
        jr z,recall_done
        push bc
        ld c,(hl)
        call 0fc0ch
        pop bc
        inc hl
        inc c
        jr recall_echo
recall_done:
        ld b,CCP_LINE_MAXIMUM
        jp read_line_next

; Z when DE and B describe the CCP's own input line. Preserves BC, DE and HL.
is_command_line:
        push hl
        ld hl,CCP_LINE
        or a
        sbc hl,de
        pop hl
        ret nz
        ld a,b
        cp CCP_LINE_MAXIMUM
        ret

erase_character:
        dec c
        dec hl
        push bc
        ld c,08h
        call 0fc0ch
        ld c,' '
        call 0fc0ch
        ld c,08h
        call 0fc0ch
        pop bc
        ret

function_number: db 0
fcb_forwarded: db 0
original_arg: dw 0
base_dma: dw 0080h
caller_sp: dw 0
result: dw 0
        defs 0f400h-$,0
dma_buffer: defs 128,0
fcb_buffer: defs 48,0
        defs 0f500h-$,0
alloc_vector_mirror: defs 32,0
disk_params_mirror: defs 16,0
        defs 0f600h-$,0
private_stack: defs 512,0
; Public ABI 1.0 byte transfers. Keep the 16-byte gateway as the bulk path;
; a stack-local tail buffer preserves neighbouring bytes at either boundary.
byte_read_entry:
        jp byte_read
byte_write_entry:
        jp byte_write
; Checked transfers: A=handle page, DE=bank-1 address inside that live
; allocation, HL=bank-0 buffer, BC=byte count. The extent is looked up in
; the allocator tables on every call; nothing is cached.
checked_read_entry:
        jp checked_read
checked_write_entry:
        jp checked_write
        db "BXT1"
checked_read:
        call checked_extent
        ret c
        jp byte_read
checked_write:
        call checked_extent
        ret c
        jp byte_write
; Carry clear with HL/DE/BC preserved when DE..DE+BC lies inside the live
; extent at page A; otherwise carry set with A=3 (handle) or 2 (range).
checked_extent:
        push hl
        ld l,a
        ld a,i
        di
        push af
        ld a,l
        sub 0c8h
        cp 22
        jr c,checked_pool       ; general pool C800h..DDFFh, index 8..29
        ld a,l
        cp 1
        jr z,checked_lookup     ; pinned library image, index 1
        cp 0c0h
        jr nz,checked_handle
        ld a,2                  ; pinned library stack, index 2
        jr checked_lookup
checked_pool:
        add a,8
checked_lookup:
        push hl
        call EXTENT_PAGES
        pop hl
        or a
        jr z,checked_handle
        add a,l
        ld h,a                  ; exclusive limit page
        ld a,d
        cp l
        jr c,checked_range
        ld a,e
        add a,c
        ld l,a
        ld a,d
        adc a,b
        jr c,checked_range
        cp h
        jr c,checked_valid
        jr nz,checked_range
        ld a,l
        or a
        jr nz,checked_range
checked_valid:
        xor a
        jr checked_finish
checked_handle:
        ld a,3
        jr checked_finish
checked_range:
        ld a,2
checked_finish:
        ld l,a
        pop af
        jp po,checked_interrupts_off
        ei
checked_interrupts_off:
        ld a,l
        pop hl
        or a
        ret z
        scf
        ret
byte_read:
        ld a,c
        and 15
        jp z,0ff00h
        xor a
        jr byte_transfer
byte_write:
        ld a,c
        and 15
        jp z,0ff03h
        ld a,1
byte_transfer:
        push ix
        push iy
        push af
        ld a,i
        di
        push af
        ld ix,0
        add ix,sp
        push hl
        push de
        push bc
        push bc
        ld hl,-16
        add hl,sp
        ld sp,hl
        ld a,b
        or c
        jp z,byte_success
        ld l,(ix-2)
        ld h,(ix-1)
        ld a,h
        or a
        jp z,byte_invalid
        add hl,bc
        jp c,byte_invalid
        inc h
        jr nz,byte_base_valid
        ld a,l
        or a
        jp nz,byte_invalid
byte_base_valid:
        ex de,hl
        add hl,bc
        jp c,byte_invalid
        inc h
        jr nz,byte_ranges_valid
        ld a,l
        or a
        jp nz,byte_invalid
byte_ranges_valid:
        ld a,c
        and 0f0h
        ld c,a
        or b
        jr z,byte_tail
        ld l,(ix-2)
        ld h,(ix-1)
        ld e,(ix-4)
        ld d,(ix-3)
        ld a,(ix+3)
        or a
        jr nz,byte_bulk_write
        call 0ff00h
        jr byte_bulk_done
byte_bulk_write:
        call 0ff03h
byte_bulk_done:
        jp c,byte_invalid
        ld e,(ix-6)
        ld d,(ix-5)
        ld a,e
        and 0f0h
        ld e,a
        ld l,(ix-2)
        ld h,(ix-1)
        add hl,de
        ld (ix-2),l
        ld (ix-1),h
        ld l,(ix-4)
        ld h,(ix-3)
        add hl,de
        ld (ix-4),l
        ld (ix-3),h
byte_tail:
        ld a,(ix-6)
        and 15
        jp z,byte_success
        ld (ix-7),a
        xor a
        ld (ix-8),a
        ld e,(ix-4)
        ld d,(ix-3)
        ld a,d
        cp 0feh
        jr nz,byte_tail_address
        ld a,e
        sub 0f0h
        jr c,byte_tail_address
        ld (ix-8),a
        ld e,0f0h
        ld (ix-4),e
byte_tail_address:
        push ix
        pop hl
        ld bc,-24
        add hl,bc
        push hl
        pop iy
        ld bc,16
        call 0ff00h
        jp c,byte_invalid
        push iy
        pop hl
        ld e,(ix-8)
        ld d,0
        add hl,de
        ld e,(ix-2)
        ld d,(ix-1)
        ld c,(ix-7)
        ld b,0
        ld a,(ix+3)
        or a
        jr nz,byte_tail_write
        ldir
        jr byte_success
byte_tail_write:
        ex de,hl
        ldir
        push iy
        pop hl
        ld e,(ix-4)
        ld d,(ix-3)
        ld bc,16
        call 0ff03h
        jr c,byte_invalid
byte_success:
        xor a
        jr byte_finish
byte_invalid:
        ld a,2
byte_finish:
        ld e,a
        ld sp,ix
        pop af
        pop bc
        pop iy
        pop ix
        jp po,byte_interrupts_off
        ld a,e
        or a
        jr z,byte_enable
        scf
byte_enable:
        ei
        ret
byte_interrupts_off:
        ld a,e
        or a
        ret z
        scf
        ret
        defs 0fa00h-$,0
; FF06h delegates here so the mirrored page can spend its budget on copying.
; INFO never switches banks.
bank_info:
        in a,(7)
        cp 0b4h
        jr nz,bank_unavailable
        ld hl,0100h
        ld de,0c800h
        ld bc,01600h
        xor a
        ret
bank_unavailable:
        ld hl,0
        ld a,1
        scf
        ret
        defs 0fb40h-$,0
