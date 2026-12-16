.text
main:
    MOVI R0, -10
    MOVI R1, 4
    ALU R2, R0, R1, /   ; -2.5
    INT R3, R2          ; -3
    MOVI R4, 1
    SRA R5, R0, R4      ; -5
    NOT R6, R6          ; all ones
    PUSH R0
    PUSH R1
    LDS R7, 1           ; -10
    STS 0, R2
    POP R8              ; -2.5
    POP R9
    MOVI R10, 0
    ALU R11, R1, R10, /
    JDZ ok
    HLT
ok:
    CMP R0, R1
    JLE done
    HLT
done:
    MOVI R12, 1         ; success
    HLT
