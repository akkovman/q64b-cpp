.data
.store a 10
.store b 20

.text
twice:
    ALU R0, R0, R0, +
    RET
main:
    MOVI R1, b          ; heap address of b = 1
    READ R2, R1         ; 20
    MOVI R3, -7
    MOVI R4, 3
    MOD R5, R3, R4      ; -1
    MOVI R0, 21
    MOVI R6, twice
    CALL R6             ; R0 = 42
    MOVI R7, end
    JMP R7
    MOVI R8, 111        ; skipped
end:
    HLT
