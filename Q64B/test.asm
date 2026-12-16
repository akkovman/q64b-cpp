.data
.store x 3.5
.store one 1
.store n 5
.bss
.space result 1

.text
main:
    READ R0, x
    CALL square         ; R0 = 12.25
    LOAD result, R0
    READ R1, n
    READ R2, one
    XOR  R3, R3, R3     ; sum
loop:
    ALU R3, R3, R1, +
    ALU R1, R1, R2, -
    JNZ loop            ; R3 = 15
    PUSH R3
    POP R4
    READ R5, result
    ALU R6, R4, R2, -
    ALU R7, R2, R4, /   ; 1/15
    ALU R8, R6, R5, *   ; 14 * 12.25 = 171.5
    HLT
