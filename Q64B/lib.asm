; Flash library. Argument in R0, result in R0
; R1..R15 are preserved, flags are not
; Names starting with _ are internal

.data
.store _zero 0
.store _one 1
.store _pi 3.14159265358979323846
.store _2pi 6.28318530717958647693
.store _hpi 1.57079632679489661923
.store _two 2
.store _half 0.5
.store _hundred 100
.store _ln2 0.69314718055994530942
.store _emax 44
.store _emin -45
.store _k63 63
.store _max 9223372036854775807

.text
square:                     ; x * x
    ALU R0, R0, R0, *
    RET

abs:                        ; |x|
    PUSH R1
    READ R1, _zero
    CMP R0, R1
    JGE _abs_end
    ALU R0, R1, R0, -
_abs_end:
    POP R1
    RET

sqrt:                       ; Newton method; x <= 0 gives 0
    PUSH R1
    PUSH R2
    PUSH R3
    READ R1, _zero
    CMP R0, R1
    JLE _sqrt_zero
    READ R1, _one           ; R1 = guess = max(x, 1), R3 = shift by 1
    MOV R3, R1
    CMP R0, R1
    JLE _sqrt_loop
    MOV R1, R0
_sqrt_loop:
    ALU R2, R0, R1, /       ; next = guess/2 + (x/guess)/2
    SRA R2, R2, R3
    PUSH R1
    SRA R1, R1, R3
    ALU R2, R2, R1, +
    POP R1
    CMP R2, R1
    JGE _sqrt_done          ; stopped decreasing
    MOV R1, R2
    JMP _sqrt_loop
_sqrt_done:
    MOV R0, R1
    JMP _sqrt_end
_sqrt_zero:
    READ R0, _zero
_sqrt_end:
    POP R3
    POP R2
    POP R1
    RET

sin:                        ; radians
    PUSH R1
    PUSH R2
    PUSH R3
    PUSH R4
    PUSH R5
    READ R1, _2pi           ; reduce to (-2pi, 2pi)
    MOD R0, R0, R1
    READ R2, _pi            ; then to [-pi, pi]
    CMP R0, R2
    JLE _sin_low
    ALU R0, R0, R1, -
_sin_low:
    READ R3, _zero
    ALU R3, R3, R2, -       ; -pi
    CMP R0, R3
    JGE _sin_fold
    ALU R0, R0, R1, +
_sin_fold:                  ; then to [-pi/2, pi/2]
    READ R1, _hpi
    CMP R0, R1
    JLE _sin_neg
    ALU R0, R2, R0, -       ; pi - x
_sin_neg:
    READ R2, _zero
    ALU R2, R2, R1, -       ; -pi/2
    CMP R0, R2
    JGE _sin_series
    ALU R0, R3, R0, -       ; -pi - x
_sin_series:                ; Taylor: term *= -x^2 / (k(k+1))
    ALU R1, R0, R0, *
    READ R2, _zero
    ALU R1, R2, R1, -       ; R1 = -x^2
    MOV R2, R0              ; R2 = term, R0 = sum
    READ R3, _one           ; R3 = 1
    ALU R4, R3, R3, +       ; R4 = k = 2
_sin_loop:
    ALU R2, R2, R1, *
    ALU R5, R4, R3, +       ; k + 1
    ALU R5, R4, R5, *
    ALU R2, R2, R5, /
    ALU R4, R4, R3, +
    ALU R4, R4, R3, +       ; k += 2
    ALU R0, R0, R2, +
    XOR R5, R5, R5          ; stop when the term is 0
    CMP R2, R5
    JNZ _sin_loop
    POP R5
    POP R4
    POP R3
    POP R2
    POP R1
    RET

cos:                        ; cos x = sin(x + pi/2)
    PUSH LR
    PUSH R1
    READ R1, _2pi
    MOD R0, R0, R1          ; avoid overflow on huge x
    READ R1, _hpi
    ALU R0, R0, R1, +
    CALL sin
    POP R1
    POP LR
    RET

tan:                        ; sin x / cos x; DZ is set if cos x = 0
    PUSH LR
    PUSH R1
    PUSH R2
    MOV R1, R0
    CALL cos
    MOV R2, R0
    MOV R0, R1
    CALL sin
    ALU R0, R0, R2, /
    POP R2
    POP R1
    POP LR
    RET

; ---------- finance ----------
round:                      ; to integer, half to even (banker's)
    PUSH R1
    PUSH R2
    PUSH R3
    INT R1, R0              ; floor
    ALU R2, R0, R1, -       ; fraction
    READ R3, _half
    CMP R2, R3
    JL _rnd_end
    JG _rnd_up
    READ R3, _one           ; exactly .5: go up only if floor is odd
    AND R2, R1, R3
    CMP R2, R3
    JNZ _rnd_end
_rnd_up:
    READ R3, _one
    ALU R1, R1, R3, +
_rnd_end:
    MOV R0, R1
    POP R3
    POP R2
    POP R1
    RET

ceil:                       ; round up
    PUSH R1
    PUSH R2
    INT R1, R0
    CMP R1, R0
    JZ _ceil_end
    READ R2, _one
    ALU R1, R1, R2, +
_ceil_end:
    MOV R0, R1
    POP R2
    POP R1
    RET

cents:                      ; rubles -> whole kopecks
    PUSH LR
    PUSH R1
    READ R1, _hundred
    ALU R0, R0, R1, *
    CALL round
    POP R1
    POP LR
    RET

ln:                         ; natural log; x <= 0 gives 0 and sets DZ
    PUSH R1
    PUSH R2
    PUSH R3
    PUSH R4
    PUSH R5
    PUSH R6
    READ R1, _zero
    CMP R0, R1
    JLE _ln_bad
    READ R2, _one           ; R2 = 1, R3 = k, x = m * 2^k
    READ R4, _two
    XOR R3, R3, R3
_ln_big:
    CMP R0, R4
    JL _ln_small
    SRA R0, R0, R2
    ALU R3, R3, R2, +
    JMP _ln_big
_ln_small:
    CMP R0, R2
    JGE _ln_series
    SLL R0, R0, R2
    ALU R3, R3, R2, -
    JMP _ln_small
_ln_series:                 ; ln m = 2(z + z^3/3 + ...), z = (m-1)/(m+1)
    ALU R5, R0, R2, -
    ALU R6, R0, R2, +
    ALU R5, R5, R6, /       ; R5 = z^n
    ALU R6, R5, R5, *       ; R6 = z^2
    MOV R0, R5              ; sum
    MOV R1, R2              ; n = 1
_ln_loop:
    ALU R5, R5, R6, *
    ALU R1, R1, R4, +
    ALU R2, R5, R1, /
    ALU R0, R0, R2, +
    XOR R2, R2, R2
    CMP R5, R2
    JNZ _ln_loop
    ALU R0, R0, R4, *
    READ R1, _ln2
    ALU R3, R3, R1, *
    ALU R0, R0, R3, +
    JMP _ln_end
_ln_bad:
    MOV R0, R1
    ALU R2, R0, R1, /       ; set DZ
_ln_end:
    POP R6
    POP R5
    POP R4
    POP R3
    POP R2
    POP R1
    RET

exp:                        ; e^x; too big gives max value and sets V
    PUSH R1
    PUSH R2
    PUSH R3
    PUSH R4
    PUSH R5
    READ R1, _emax
    CMP R0, R1
    JG _exp_ovf
    READ R1, _emin
    CMP R0, R1
    JL _exp_zero
    READ R1, _ln2           ; x = k*ln2 + r
    ALU R2, R0, R1, /
    READ R3, _half
    ALU R2, R2, R3, +
    INT R2, R2              ; R2 = k
    ALU R3, R2, R1, *
    ALU R1, R0, R3, -       ; R1 = r
    READ R0, _one           ; sum
    MOV R3, R0              ; term
    MOV R4, R0              ; n
    XOR R5, R5, R5
_exp_loop:
    ALU R3, R3, R1, *
    ALU R3, R3, R4, /
    ALU R0, R0, R3, +
    READ R5, _one
    ALU R4, R4, R5, +
    XOR R5, R5, R5
    CMP R3, R5
    JNZ _exp_loop
    CMP R2, R5              ; multiply by 2^k
    JL _exp_right
    READ R1, _k63
    CMP R2, R1
    JG _exp_ovf
    JL _exp_left
    READ R1, _one
    CMP R0, R1
    JGE _exp_ovf
_exp_left:
    SLL R0, R0, R2
    JMP _exp_end
_exp_right:
    ALU R2, R5, R2, -
    SRA R0, R0, R2
    JMP _exp_end
_exp_zero:
    XOR R0, R0, R0
    JMP _exp_end
_exp_ovf:
    READ R0, _max
    ALU R1, R0, R0, +       ; set V
_exp_end:
    POP R5
    POP R4
    POP R3
    POP R2
    POP R1
    RET

pow:                        ; R0 ^ R1
    PUSH LR
    PUSH R1
    PUSH R2
    PUSH R3
    PUSH R4
    INT R2, R1
    CMP R2, R1
    JNZ _pow_frac
    READ R3, _one           ; whole power: repeated squaring
    MOV R2, R0              ; base
    MOV R0, R3              ; result
    XOR R4, R4, R4
    CMP R1, R4
    JGE _pow_loop
    ALU R1, R4, R1, -
    CMP R2, R4
    JZ _pow_divzero
    ALU R2, R3, R2, /
_pow_loop:
    AND R4, R1, R3
    CMP R4, R3
    JNZ _pow_skip
    ALU R0, R0, R2, *
    JV _pow_end
_pow_skip:
    SRA R1, R1, R3
    XOR R4, R4, R4
    CMP R1, R4
    JZ _pow_end
    ALU R2, R2, R2, *
    JV _pow_end
    JMP _pow_loop
_pow_frac:                  ; e^(y * ln x), x > 0 only
    XOR R2, R2, R2
    CMP R0, R2
    JLE _pow_ln
    CALL ln
    ALU R0, R0, R1, *
    CALL exp
    JMP _pow_end
_pow_ln:
    CALL ln                 ; gives 0 and DZ
    JMP _pow_end
_pow_divzero:
    XOR R0, R0, R0
    ALU R2, R0, R4, /       ; set DZ
_pow_end:
    POP R4
    POP R3
    POP R2
    POP R1
    POP LR
    RET

pmt:                        ; annuity payment: R0 = sum, R1 = rate per period, R2 = periods
    PUSH LR
    PUSH R1
    PUSH R3
    PUSH R4
    XOR R3, R3, R3
    CMP R1, R3
    JNZ _pmt_rate
    ALU R0, R0, R2, /
    JMP _pmt_end
_pmt_rate:
    MOV R3, R0              ; sum
    MOV R4, R1              ; rate
    READ R0, _one
    ALU R0, R0, R4, +
    MOV R1, R2
    CALL pow                ; f = (1+r)^n
    READ R1, _one
    ALU R1, R0, R1, -       ; f - 1
    ALU R0, R0, R4, *
    ALU R0, R0, R1, /
    ALU R0, R0, R3, *
_pmt_end:
    POP R4
    POP R3
    POP R1
    POP LR
    RET
