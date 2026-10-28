; Exact factory 251209 front-end hook table and reset dispatcher.
;
; Fixed entry addresses after linking at 0x6f1f:
;   0x6f1f persistent reset dispatcher (factory RESET points here)
;   0x6f22 legacy-result marker (replaces MOV DPTR,#0x0b6f at 0xa8a0)
;   0x6f25 pre-attach selector (replaces MOV DPTR,#0x92c2 at 0xbde9)
;   0x6f28 detach epilogue (replaces MOV DPTR,#0xccf9 at 0xa8df)

    .module factory_front_entry
    .globl _factory_front_reset_entry_c
    .globl _factory_front_load_raw_c
    .area HOME (CODE)
    .area CSEG (CODE)

    ljmp reset_dispatch_impl
    ljmp legacy_result_marker_impl
    ljmp pre_attach_gate_impl
    ljmp detach_epilogue_impl

; Runs at the end of the factory PD/CC timer demux, after CC91 may have marked
; a legacy result. E302 mode 3 is factory's own CC-open predicate. Invalidate
; a stale epoch and its candidate, but preserve an exact same-power-cycle
; FAILBACK_LATCH so a detach cannot silently re-arm a failed RAW transition.
; The next factory instruction reloads A from CCF9, so A need not be preserved.
; Preserve PSW because the checked clear helper uses CJNE.
detach_epilogue_impl:
    push    PSW
    mov     dptr, #0xe302
    movx    a, @dptr
    anl     a, #0x30
    xrl     a, #0x30
    jnz     detach_restore_psw
    lcall   clear_unless_failback
detach_restore_psw:
    pop     PSW
detach_replay:
    mov     dptr, #0xccf9
    ret

; Every persistent CPU reset first reaches this dispatcher. PCON.MEMSEL is
; cleared before any MOVX so a reset that interrupted code_write cannot turn
; state/MMIO stores into accidental CODE stores.
reset_dispatch_impl:
    anl     0x87, #0xef
    mov     0xa8, #0x00
    mov     0x81, #0x7f
    mov     0x93, #0x00
    mov     0x96, #0x00

    ; Validate FFR1 + stage inverse + fixed tags.
    mov     dptr, #0x5ff0
    movx    a, @dptr
    cjne    a, #0x46, reset_state_invalid
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x46, reset_state_invalid
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x52, reset_state_invalid
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x31, reset_state_invalid
    inc     dptr
    movx    a, @dptr
    mov     r7, a
    inc     dptr
    movx    a, @dptr
    xrl     a, r7
    cjne    a, #0xff, reset_state_invalid
    inc     dptr
    movx    a, @dptr
    cjne    a, #0xa5, reset_state_invalid
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x5a, reset_state_invalid

    mov     a, r7
    cjne    a, #0x11, reset_not_request
    lcall   validate_candidate_cookie
    jnc     reset_factory_or_restore
    lcall   native_or_pd_pending
    jc      reset_factory_or_restore
    ljmp    reset_load_raw

reset_not_request:
    cjne    a, #0x25, reset_not_raw_ready
    lcall   validate_candidate_cookie
    jnc     reset_factory_or_restore
    mov     0xa8, #0x00
    mov     0xd0, #0x00
    mov     0x81, #0x7f
    mov     0x93, #0x00
    mov     0x96, #0x00
    ljmp    0x2400

reset_not_raw_ready:
    cjne    a, #0x22, reset_check_prepared
    sjmp    reset_restore
reset_check_prepared:
    cjne    a, #0x23, reset_check_copying
    sjmp    reset_restore
reset_check_copying:
    cjne    a, #0x24, reset_check_active
    sjmp    reset_restore
reset_check_active:
    cjne    a, #0x33, reset_check_to_factory
    sjmp    reset_halt
reset_check_to_factory:
    cjne    a, #0x44, reset_check_restoring
    sjmp    reset_restore
reset_check_restoring:
    cjne    a, #0x55, reset_factory_or_restore
    sjmp    reset_restore

reset_state_invalid:
reset_factory_or_restore:
    ; If common CODE is still exact factory, use its original reset entry.
    ; Otherwise state was torn while RAW/restore owned CODE: restore fail-closed.
    mov     dptr, #0x2400
    clr     a
    movc    a, @a+dptr
    cjne    a, #0x3a, reset_halt
    inc     dptr
    clr     a
    movc    a, @a+dptr
    cjne    a, #0xe5, reset_halt
    inc     dptr
    clr     a
    movc    a, @a+dptr
    cjne    a, #0x39, reset_halt
    mov     dptr, #0x4dbd
    clr     a
    movc    a, @a+dptr
    cjne    a, #0x78, reset_halt
    inc     dptr
    clr     a
    movc    a, @a+dptr
    cjne    a, #0xff, reset_halt
    inc     dptr
    clr     a
    movc    a, @a+dptr
    cjne    a, #0xe4, reset_halt
    mov     dptr, #0x5710
    clr     a
    movc    a, @a+dptr
    cjne    a, #0xce, reset_halt
    inc     dptr
    clr     a
    movc    a, @a+dptr
    cjne    a, #0xf3, reset_halt
    inc     dptr
    clr     a
    movc    a, @a+dptr
    cjne    a, #0xe0, reset_halt
    lcall   clear_unless_failback
    mov     0xd0, #0x00
    mov     0xa8, #0x00
    mov     0x81, #0x07
    ljmp    0x4dbd

reset_load_raw:
    mov     0xa8, #0x00
    mov     0xd0, #0x00
    mov     0x81, #0x7f
    mov     0x93, #0x00
    mov     0x96, #0x00
    ljmp    _factory_front_load_raw_c

reset_restore:
    mov     0xa8, #0x00
    mov     0xd0, #0x00
    mov     0x81, #0x7f
    mov     0x93, #0x00
    mov     0x96, #0x00
    ljmp    _factory_front_reset_entry_c

; RAW_ACTIVE or an unclassified non-factory CODE image may still own live
; endpoint/DMA/PCIe hardware. Do not let the loader steal Flash DMA. A full
; power cycle lets mask ROM reload the valid image0 factory wrapper.
reset_halt:
    anl     0x87, #0xef
    mov     0xa8, #0x00
    sjmp    reset_halt

; Carry=1 only for exact little-endian B0070003.
validate_candidate_cookie:
    mov     dptr, #0x5ffc
    movx    a, @dptr
    cjne    a, #0x03, candidate_invalid
    inc     dptr
    movx    a, @dptr
    jnz     candidate_invalid
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x07, candidate_invalid
    inc     dptr
    movx    a, @dptr
    cjne    a, #0xb0, candidate_invalid
    setb    c
    ret
candidate_invalid:
    clr     c
    ret

; Carry=1 when Native has already been accepted or any exact INT1 source that
; can carry late PD/CC work is pending. C80A.0 is the observed factory PCIe
; low-nibble error residue, not a late Native/PD decision; preserve C80A.1-.6
; as blockers. This is used both before REQUEST and again after CC31 by the
; persistent dispatcher.
native_or_pd_pending:
    mov     dptr, #0x0ae9
    movx    a, @dptr
    jnz     native_or_pd_is_pending
    mov     dptr, #0x0ae8
    movx    a, @dptr
    jnz     native_or_pd_is_pending
    mov     dptr, #0xcc33
    movx    a, @dptr
    anl     a, #0x04
    jnz     native_or_pd_is_pending
    mov     dptr, #0xc80a
    movx    a, @dptr
    anl     a, #0x7e
    jnz     native_or_pd_is_pending
    mov     dptr, #0xec06
    movx    a, @dptr
    anl     a, #0x01
    jnz     native_or_pd_is_pending
    mov     dptr, #0xc806
    movx    a, @dptr
    anl     a, #0x11
    jnz     native_or_pd_is_pending
    clr     c
    ret
native_or_pd_is_pending:
    setb    c
    ret

; Commit an 8-byte checked state. Input A=stage. Clobbers R6, DPTR and A.
commit_state:
    mov     r6, a
    mov     dptr, #0x5ff0
    clr     a
    movx    @dptr, a
    inc     dptr
    movx    @dptr, a
    inc     dptr
    movx    @dptr, a
    inc     dptr
    movx    @dptr, a
    inc     dptr
    mov     a, r6
    movx    @dptr, a
    cpl     a
    inc     dptr
    movx    @dptr, a
    inc     dptr
    mov     a, #0xa5
    movx    @dptr, a
    inc     dptr
    mov     a, #0x5a
    movx    @dptr, a
    mov     dptr, #0x5ff0
    mov     a, #0x46
    movx    @dptr, a
    inc     dptr
    movx    @dptr, a
    inc     dptr
    mov     a, #0x52
    movx    @dptr, a
    inc     dptr
    mov     a, #0x31
    movx    @dptr, a
    ret

clear_state_and_candidate:
    mov     dptr, #0x5ff0
    clr     a
    movx    @dptr, a
    inc     dptr
    movx    @dptr, a
    inc     dptr
    movx    @dptr, a
    inc     dptr
    movx    @dptr, a
    inc     dptr
    movx    @dptr, a
    inc     dptr
    movx    @dptr, a
    inc     dptr
    movx    @dptr, a
    inc     dptr
    movx    @dptr, a
clear_candidate_only:
    clr     a
    mov     dptr, #0x5ffc
    movx    @dptr, a
    inc     dptr
    movx    @dptr, a
    inc     dptr
    movx    @dptr, a
    inc     dptr
    movx    @dptr, a
    ret

; Preserve an exact FAILBACK_LATCH, otherwise invalidate any incomplete or
; stale request. Callers already preserve their visible register context.
clear_unless_failback:
    mov     dptr, #0x5ff0
    movx    a, @dptr
    cjne    a, #0x46, clear_state_and_candidate
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x46, clear_state_and_candidate
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x52, clear_state_and_candidate
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x31, clear_state_and_candidate
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x77, clear_state_and_candidate
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x88, clear_state_and_candidate
    inc     dptr
    movx    a, @dptr
    cjne    a, #0xa5, clear_state_and_candidate
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x5a, clear_state_and_candidate
    sjmp    clear_candidate_only

; Called after 0xcab8 returned. R7 is the exact legacy attach result, so a
; failed R7=4 cannot leave a stale marker. Reproduce MOV DPTR,#0x0b6f before
; returning to the original MOV A,R7 at 0xa8a3.
legacy_result_marker_impl:
    push    ACC
    mov     a, r6
    push    ACC
    push    PSW
    mov     a, r7
    cjne    a, #0x01, marker_clear

    ; A same-power-cycle failback latch is never overwritten.
    mov     dptr, #0x5ff0
    movx    a, @dptr
    cjne    a, #0x46, marker_commit
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x46, marker_commit
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x52, marker_commit
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x31, marker_commit
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x77, marker_commit
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x88, marker_commit
    inc     dptr
    movx    a, @dptr
    cjne    a, #0xa5, marker_commit
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x5a, marker_commit
    sjmp    marker_done

marker_commit:
    mov     a, #0x10       ; MARKED, not yet reset-authorized
    lcall   commit_state
    mov     dptr, #0x5ffc
    clr     a
    movx    @dptr, a
    inc     dptr
    movx    @dptr, a
    inc     dptr
    movx    @dptr, a
    inc     dptr
    movx    @dptr, a
    sjmp    marker_done

marker_clear:
    lcall   clear_unless_failback
marker_done:
    pop     PSW
    pop     ACC
    mov     r6, a
    pop     ACC
    mov     dptr, #0x0b6f
    ret

; Disable CPU interrupts before inspecting flags/pending state. Reject restores
; IE and the exact overwritten MOV DPTR,#0x92c2. Accept atomically upgrades
; MARKED->REQUEST, publishes the second cookie, and crosses CC31; the reset
; dispatcher is the only path into the loader.
pre_attach_gate_impl:
    push    0xa8
    mov     0xa8, #0x00
    push    0x87
    push    ACC
    mov     a, r6
    push    ACC
    push    PSW
    anl     0x87, #0xef

    mov     dptr, #0x5ff0
    movx    a, @dptr
    cjne    a, #0x46, pre_attach_reject
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x46, pre_attach_reject
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x52, pre_attach_reject
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x31, pre_attach_reject
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x10, pre_attach_reject
    inc     dptr
    movx    a, @dptr
    cjne    a, #0xef, pre_attach_reject
    inc     dptr
    movx    a, @dptr
    cjne    a, #0xa5, pre_attach_reject
    inc     dptr
    movx    a, @dptr
    cjne    a, #0x5a, pre_attach_reject

    lcall   native_or_pd_pending
    jc      pre_attach_reject
    mov     dptr, #0x0a2d
    movx    a, @dptr
    cjne    a, #0x04, pre_attach_reject
    mov     dptr, #0x0b6f
    movx    a, @dptr
    cjne    a, #0x01, pre_attach_reject
    mov     dptr, #0x5ffc
    mov     a, #0x03
    movx    @dptr, a
    inc     dptr
    mov     a, #0x00
    movx    @dptr, a
    inc     dptr
    mov     a, #0x07
    movx    @dptr, a
    inc     dptr
    mov     a, #0xb0
    movx    @dptr, a

    ; Close the flag/pending window once more immediately before CC31.
    lcall   native_or_pd_pending
    jc      pre_attach_rollback_request

    ; REQUEST is the final authorization commit and is written only after the
    ; second flag/pending check. A reset while the cookie is being staged still
    ; sees MARKED and cannot enter the loader.
    mov     a, #0x11
    lcall   commit_state
    mov     dptr, #0xc8d4
    clr     a
    movx    @dptr, a
    mov     dptr, #0xcc31
    mov     a, #0x01
    movx    @dptr, a
pre_attach_halt:
    sjmp    pre_attach_halt

pre_attach_rollback_request:
pre_attach_reject:
    lcall   clear_unless_failback
    pop     PSW
    pop     ACC
    mov     r6, a
    pop     ACC
    pop     0x87
    mov     dptr, #0x92c2
    pop     0xa8
    ret
