.data
.store v0_0 10
.store v1_0 1
.store v2_0 1.1
.store v2_1 10
.store v3_0 2
.store v3_1 0.5
.store v4_0 2
.store v4_1 -2
.store v5_0 100000
.store v5_1 0.01
.store v5_2 12
.store v6_0 2.5
.store v7_0 3.5
.store v8_0 -2.5
.store v9_0 -2.5
.store v10_0 10.125

.text
main:
    READ R0, v0_0
    CALL ln
    MOV R3, R0      ; ln(10)
    READ R0, v1_0
    CALL exp
    MOV R4, R0      ; exp(1)
    READ R0, v2_0
    READ R1, v2_1
    CALL pow
    MOV R5, R0      ; pow(1.1, 10)
    READ R0, v3_0
    READ R1, v3_1
    CALL pow
    MOV R6, R0      ; pow(2, 0.5)
    READ R0, v4_0
    READ R1, v4_1
    CALL pow
    MOV R7, R0      ; pow(2, -2)
    READ R0, v5_0
    READ R1, v5_1
    READ R2, v5_2
    CALL pmt
    MOV R8, R0      ; pmt(100000, 0.01, 12)
    READ R0, v6_0
    CALL round
    MOV R9, R0      ; round(2.5)
    READ R0, v7_0
    CALL round
    MOV R10, R0      ; round(3.5)
    READ R0, v8_0
    CALL round
    MOV R11, R0      ; round(-2.5)
    READ R0, v9_0
    CALL ceil
    MOV R12, R0      ; ceil(-2.5)
    READ R0, v10_0
    CALL cents
    MOV R13, R0      ; cents(10.125)
    HLT
