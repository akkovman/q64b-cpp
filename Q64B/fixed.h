#pragma once
#include <cstdint>
#include <string>
#include <stdexcept>

// hi = integer part, lo = fraction
struct Q {
    uint64_t lo = 0, hi = 0;
    bool neg() const { return hi >> 63; }
    bool zero() const { return !lo && !hi; }
};

inline Q qadd(Q a, Q b) { Q r{ a.lo + b.lo, a.hi + b.hi }; r.hi += r.lo < a.lo; return r; }
inline Q qnot(Q a) { return { ~a.lo, ~a.hi }; }
inline Q qneg(Q a) { return qadd({ ~a.lo, ~a.hi }, { 1, 0 }); }
inline Q qsub(Q a, Q b) { return qadd(a, qneg(b)); }
inline Q qabs(Q a) { return a.neg() ? qneg(a) : a; }
inline bool uge(Q a, Q b) { return a.hi != b.hi ? a.hi > b.hi : a.lo >= b.lo; }

inline Q qshl(Q a, uint64_t n) {
    if (n == 0) return a;
    if (n >= 128) return {};
    if (n >= 64) return { 0, a.lo << (n - 64) };
    return { a.lo << n, (a.hi << n) | (a.lo >> (64 - n)) };
}

inline Q qshr(Q a, uint64_t n) {
    if (n == 0) return a;
    if (n >= 128) return {};
    if (n >= 64) return { a.hi >> (n - 64), 0 };
    return { (a.lo >> n) | (a.hi << (64 - n)), a.hi >> n };
}

// applies sign to a magnitude and detects signed overflow
inline Q qsign(Q m, bool neg, bool& ovf) {
    if (m.neg() && !(neg && m.hi == (1ull << 63) && m.lo == 0)) ovf = true;
    return neg ? qneg(m) : m;
}

inline Q qmul(Q a, Q b, bool& ovf) {
    Q x = qabs(a), y = qabs(b);
    uint32_t u[4] = { (uint32_t)x.lo, (uint32_t)(x.lo >> 32), (uint32_t)x.hi, (uint32_t)(x.hi >> 32) };
    uint32_t v[4] = { (uint32_t)y.lo, (uint32_t)(y.lo >> 32), (uint32_t)y.hi, (uint32_t)(y.hi >> 32) };
    uint32_t p[8] = {};
    for (int i = 0; i < 4; i++) {
        uint64_t carry = 0;
        for (int j = 0; j < 4; j++) {
            uint64_t t = (uint64_t)u[i] * v[j] + p[i + j] + carry;
            p[i + j] = (uint32_t)t;
            carry = t >> 32;
        }
        p[i + 4] = (uint32_t)carry;
    }
    ovf = p[6] || p[7];
    Q m{ p[2] | (uint64_t)p[3] << 32, p[4] | (uint64_t)p[5] << 32 };
    return qsign(m, a.neg() != b.neg(), ovf);
}

// b must not be zero
inline Q qdiv(Q a, Q b, bool& ovf) {
    Q x = qabs(a), y = qabs(b), q, r;
    ovf = false;
    for (int i = 191; i >= 0; i--) {  // dividend = |a| << 64
        r = qshl(r, 1);
        if (i >= 64) r.lo |= qshr(x, i - 64).lo & 1;
        if (q.neg()) ovf = true;
        q = qshl(q, 1);
        if (uge(r, y)) { r = qsub(r, y); q.lo |= 1; }
    }
    return qsign(q, a.neg() != b.neg(), ovf);
}

// remainder, sign follows a; b must not be zero
inline Q qmod(Q a, Q b) {
    Q x = qabs(a), y = qabs(b), r;
    for (int i = 127; i >= 0; i--) {
        r = qshl(r, 1);
        r.lo |= qshr(x, i).lo & 1;
        if (uge(r, y)) r = qsub(r, y);
    }
    return a.neg() ? qneg(r) : r;
}

// "3.5", "-2", "0.001"
inline Q qparse(const std::string& s) {
    size_t i = (!s.empty() && (s[0] == '-' || s[0] == '+')) ? 1 : 0;
    size_t dot = s.find('.');
    size_t end = dot == std::string::npos ? s.size() : dot;
    auto digit = [&](char c) -> uint64_t {
        if (c < '0' || c > '9') throw std::runtime_error("bad number: " + s);
        return c - '0';
        };
    if (end == i) throw std::runtime_error("bad number: " + s);
    Q r;
    for (size_t k = i; k < end; k++) {
        uint64_t d = digit(s[k]);
        if (r.hi > (0x8000000000000000ull - d) / 10) throw std::runtime_error("number too big: " + s);
        r.hi = r.hi * 10 + d;
    }
    if (dot != std::string::npos) {
        uint64_t frac = 0;
        for (size_t k = s.size(); k-- > dot + 1;) {
            uint64_t rem = digit(s[k]), res = 0;
            for (int bit = 63; bit >= 0; bit--) {  // (digit:frac) / 10
                rem = rem * 2 + ((frac >> bit) & 1);
                if (rem >= 10) { rem -= 10; res |= 1ull << bit; }
            }
            frac = res;
        }
        r.lo = frac;
    }
    bool ovf = false;
    r = qsign(r, s[0] == '-', ovf);
    if (ovf) throw std::runtime_error("number too big: " + s);
    return r;
}

inline std::string qstr(Q a) {
    std::string s = a.neg() ? "-" : "";
    Q m = qabs(a);
    s += std::to_string(m.hi);
    uint64_t f = m.lo;
    if (f) s += '.';
    for (int n = 0; f && n < 19; n++) {  // f * 10, integer part is the next digit
        uint64_t l = (f & 0xFFFFFFFF) * 10, h = (f >> 32) * 10 + (l >> 32);
        s += char('0' + (h >> 32));
        f = (h << 32) | (l & 0xFFFFFFFF);
    }
    return s;
}