.data
.store two 2
.store big 1000000
.store a 0.52359877559829887308     ; pi/6
.store b -10
.store c 0.25
.store d 0.78539816339744830962     ; pi/4

.text
main:
    READ R0, two
    CALL sqrt
    MOV R1, R0      ; 1.41421356...
    READ R0, big
    CALL sqrt
    MOV R2, R0      ; 1000
    READ R0, c
    CALL sqrt
    MOV R3, R0      ; 0.5
    READ R0, a
    CALL sin
    MOV R4, R0      ; 0.5
    READ R0, a
    CALL cos
    MOV R5, R0      ; 0.86602540...
    READ R0, d
    CALL tan
    MOV R6, R0      ; 1
    READ R0, b
    CALL sin
    MOV R7, R0      ; 0.54402111...
    READ R0, b
    CALL abs
    MOV R8, R0      ; 10
    HLT
